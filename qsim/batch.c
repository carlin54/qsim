// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim batch (STREAM mode) interface and pattern upload.
 *
 * Userspace streams whole blocks of DAC samples through the chain:
 *
 *   write batch_input   batch_buffer_size * 4 u16 (DAC codes, ch0..ch3)
 *   read  batch_output  batch_buffer_size * 12 u16 (DAC, loopback, ADC)
 *
 * Blocks are queued in a ring of batch_num_slots slots and read back in
 * FIFO order. A full ring makes writes fail with -EAGAIN; an empty one
 * makes reads fail with -EAGAIN.
 *
 * These are sysfs *binary* attributes. Regular sysfs attributes are
 * limited to one page (4 KiB) per read or write, but an output block is
 * 24 bytes per sample. The original driver memcpy'd whole blocks into the
 * one-page sysfs buffer, so block sizes of 171 to 512 samples overflowed
 * it (a heap overflow that can take the whole kernel down) and larger
 * blocks could not be written at all. Binary attributes are transferred
 * in page-sized chunks at increasing offsets, which the state machine
 * below tracks per slot, so any block size works.
 */

#include <linux/vmalloc.h>

#include "qsim.h"

static size_t qsim_batch_in_bytes(const struct qsim_state *st)
{
	return (size_t)st->batch_buffer_size * QSIM_BATCH_IN_BYTES;
}

static size_t qsim_batch_out_bytes(const struct qsim_state *st)
{
	return (size_t)st->batch_buffer_size * QSIM_BATCH_OUT_BYTES;
}

void qsim_batch_free_locked(struct qsim_state *st)
{
	unsigned int i;

	if (st->batch_slots) {
		for (i = 0; i < st->batch_num_slots; i++) {
			kvfree(st->batch_slots[i].input);
			kvfree(st->batch_slots[i].output);
		}
		kfree(st->batch_slots);
		st->batch_slots = NULL;
	}
	st->batch_ready_count = 0;
	st->batch_fill_slot = -1;
	st->batch_drain_slot = -1;
}

/* (Re)allocate the slot ring. Fails with -EBUSY while data is queued. */
int qsim_batch_alloc_locked(struct qsim_state *st, unsigned int size,
			    unsigned int slots)
{
	struct qsim_batch_slot *ring;
	unsigned int i;

	if (st->batch_ready_count || st->batch_fill_slot >= 0 ||
	    st->batch_drain_slot >= 0)
		return -EBUSY;

	ring = kcalloc(slots, sizeof(*ring), GFP_KERNEL);
	if (!ring)
		return -ENOMEM;

	for (i = 0; i < slots; i++) {
		ring[i].input = kvmalloc_array(size, QSIM_BATCH_IN_BYTES, GFP_KERNEL);
		ring[i].output = kvmalloc_array(size, QSIM_BATCH_OUT_BYTES, GFP_KERNEL);
		if (!ring[i].input || !ring[i].output)
			goto err_free;
	}

	qsim_batch_free_locked(st);
	st->batch_slots = ring;
	st->batch_buffer_size = size;
	st->batch_num_slots = slots;
	return 0;

err_free:
	for (i = 0; i < slots; i++) {
		kvfree(ring[i].input);
		kvfree(ring[i].output);
	}
	kfree(ring);
	return -ENOMEM;
}

/* Drop all queued blocks but keep the allocation. */
void qsim_batch_reset_locked(struct qsim_state *st)
{
	unsigned int i;

	if (st->batch_slots)
		for (i = 0; i < st->batch_num_slots; i++) {
			st->batch_slots[i].status = QSIM_SLOT_EMPTY;
			st->batch_slots[i].sequence = 0;
		}
	st->batch_ready_count = 0;
	st->batch_sequence = 0;
	st->batch_fill_slot = -1;
	st->batch_drain_slot = -1;
}

static int qsim_batch_find(struct qsim_state *st, enum qsim_slot_status status)
{
	u64 oldest = U64_MAX;
	int found = -1;
	unsigned int i;

	for (i = 0; i < st->batch_num_slots; i++) {
		if (st->batch_slots[i].status != status)
			continue;
		if (status == QSIM_SLOT_EMPTY)
			return i;
		if (st->batch_slots[i].sequence < oldest) {
			oldest = st->batch_slots[i].sequence;
			found = i;
		}
	}
	return found;
}

/* Run a complete input block through the chain. */
static void qsim_batch_process_locked(struct qsim_state *st,
				      struct qsim_batch_slot *slot)
{
	struct qsim_scan scan;
	unsigned int i;
	int ch;

	for (i = 0; i < st->batch_buffer_size; i++) {
		for (ch = 0; ch < QSIM_NUM_CHANNELS; ch++)
			qsim_apply_dac(st, ch, slot->input[i * QSIM_NUM_CHANNELS + ch]);

		qsim_clock_chain_locked(st, &scan);
		memcpy(&slot->output[i * QSIM_SCAN_WORDS], scan.data, sizeof(scan.data));

		/* Large blocks take a while under KASAN; stay preemptible. */
		if ((i & 4095) == 4095)
			cond_resched();
	}

	slot->status = QSIM_SLOT_READY;
	slot->sequence = st->batch_sequence++;
	st->batch_ready_count++;
}

static ssize_t batch_input_write(struct file *filp, struct kobject *kobj,
				 const struct bin_attribute *attr, char *buf,
				 loff_t off, size_t count)
{
	struct iio_dev *indio_dev = dev_to_iio_dev(kobj_to_dev(kobj));
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	struct qsim_batch_slot *slot;
	size_t total;
	ssize_t ret = count;
	int idx;

	mutex_lock(&st->lock);

	if (st->operating_mode != QSIM_OP_MODE_STREAM) {
		ret = -EBUSY;
		goto out;
	}

	if (!st->batch_slots) {
		ret = qsim_batch_alloc_locked(st, st->batch_buffer_size,
					      st->batch_num_slots);
		if (ret)
			goto out;
		ret = count;
	}

	total = qsim_batch_in_bytes(st);
	if (off < 0 || off + count > total) {
		ret = -EINVAL;
		goto out;
	}

	if (off == 0) {
		/* A new block. Discard any block a previous writer abandoned. */
		if (st->batch_fill_slot >= 0)
			st->batch_slots[st->batch_fill_slot].status = QSIM_SLOT_EMPTY;
		st->batch_fill_slot = -1;

		idx = qsim_batch_find(st, QSIM_SLOT_EMPTY);
		if (idx < 0) {
			ret = -EAGAIN;	/* every slot holds unread output */
			goto out;
		}
		st->batch_slots[idx].status = QSIM_SLOT_FILLING;
		st->batch_fill_slot = idx;
	} else if (st->batch_fill_slot < 0) {
		ret = -EINVAL;
		goto out;
	}

	slot = &st->batch_slots[st->batch_fill_slot];
	memcpy((u8 *)slot->input + off, buf, count);

	if (off + count == total) {
		qsim_batch_process_locked(st, slot);
		st->batch_fill_slot = -1;
	}
out:
	mutex_unlock(&st->lock);
	return ret;
}

static ssize_t batch_output_read(struct file *filp, struct kobject *kobj,
				 const struct bin_attribute *attr, char *buf,
				 loff_t off, size_t count)
{
	struct iio_dev *indio_dev = dev_to_iio_dev(kobj_to_dev(kobj));
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	struct qsim_batch_slot *slot;
	size_t total;
	ssize_t ret;
	int idx;

	mutex_lock(&st->lock);

	if (!st->batch_slots) {
		ret = -EAGAIN;
		goto out;
	}

	if (off == 0 && st->batch_drain_slot < 0) {
		idx = qsim_batch_find(st, QSIM_SLOT_READY);
		if (idx < 0) {
			ret = -EAGAIN;	/* nothing queued */
			goto out;
		}
		st->batch_slots[idx].status = QSIM_SLOT_DRAINING;
		st->batch_drain_slot = idx;
	} else if (st->batch_drain_slot < 0) {
		ret = 0;		/* EOF after a completed block */
		goto out;
	}

	total = qsim_batch_out_bytes(st);
	if (off >= total) {
		ret = 0;
		goto out;
	}

	slot = &st->batch_slots[st->batch_drain_slot];
	ret = min_t(size_t, count, total - off);
	memcpy(buf, (u8 *)slot->output + off, ret);

	/* Whole block delivered: the slot can be reused. */
	if (off + ret == total) {
		slot->status = QSIM_SLOT_EMPTY;
		st->batch_ready_count--;
		st->batch_drain_slot = -1;
	}
out:
	mutex_unlock(&st->lock);
	return ret;
}

/*
 * pattern_upload: pattern_length * 4 u16 values (ch0..ch3 per sample).
 * Staged until complete, then swapped in atomically.
 */
static ssize_t pattern_upload_write(struct file *filp, struct kobject *kobj,
				    const struct bin_attribute *attr, char *buf,
				    loff_t off, size_t count)
{
	struct iio_dev *indio_dev = dev_to_iio_dev(kobj_to_dev(kobj));
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	size_t total;
	ssize_t ret = count;

	mutex_lock(&st->lock);

	total = (size_t)st->pattern_length * QSIM_BATCH_IN_BYTES;
	if (!total || off < 0 || off + count > total) {
		ret = -EINVAL;
		goto out;
	}

	if (off == 0) {
		kvfree(st->pattern_staging);
		st->pattern_staging = kvmalloc(total, GFP_KERNEL);
	}
	if (!st->pattern_staging) {
		ret = off ? -EINVAL : -ENOMEM;
		goto out;
	}

	memcpy((u8 *)st->pattern_staging + off, buf, count);

	if (off + count == total) {
		kvfree(st->pattern_table);
		st->pattern_table = st->pattern_staging;
		st->pattern_staging = NULL;
		st->pattern_pos = 0;
	}
out:
	mutex_unlock(&st->lock);
	return ret;
}

static struct bin_attribute bin_attr_batch_input_buffer = {
	.attr = { .name = "batch_input_buffer", .mode = 0200 },
	.write = batch_input_write,
};

static struct bin_attribute bin_attr_batch_output_buffer = {
	.attr = { .name = "batch_output_buffer", .mode = 0400 },
	.read = batch_output_read,
};

static struct bin_attribute bin_attr_pattern_upload = {
	.attr = { .name = "pattern_upload", .mode = 0200 },
	.write = pattern_upload_write,
};

static struct bin_attribute *qsim_bin_attrs[] = {
	&bin_attr_batch_input_buffer,
	&bin_attr_batch_output_buffer,
	&bin_attr_pattern_upload,
};

/*
 * IIO builds its own attribute group from iio_info->attrs and ignores
 * bin_attrs there, so the binary files are added to the device directly.
 */
int qsim_create_bin_attrs(struct iio_dev *indio_dev)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(qsim_bin_attrs); i++) {
		ret = sysfs_create_bin_file(&indio_dev->dev.kobj, qsim_bin_attrs[i]);
		if (ret) {
			while (--i >= 0)
				sysfs_remove_bin_file(&indio_dev->dev.kobj,
						      qsim_bin_attrs[i]);
			return ret;
		}
	}
	return 0;
}

void qsim_remove_bin_attrs(struct iio_dev *indio_dev)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(qsim_bin_attrs); i++)
		sysfs_remove_bin_file(&indio_dev->dev.kobj, qsim_bin_attrs[i]);
}

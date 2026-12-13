// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim sysfs attributes (the knobs of the simulated signal chain).
 *
 * Most knobs are plain unsigned integers in struct qsim_state, so they are
 * described by a table of { field, range, policy } entries that share one
 * show/store pair, instead of ~40 near-identical hand-written functions.
 */

#include <linux/stddef.h>

#include "qsim.h"

/* ---------------------------------------------------------------------- */
/* Per-channel signal source (in_voltageN_adc_mode)                       */
/* ---------------------------------------------------------------------- */

static const char * const qsim_mode_items[QSIM_MODE_MAX] = {
	[QSIM_MODE_LOOPBACK]		= "loopback",
	[QSIM_MODE_RAMP]		= "ramp",
	[QSIM_MODE_SINE]		= "sine",
	[QSIM_MODE_QUANTUM]		= "quantum",
	[QSIM_MODE_PATTERN]		= "pattern",
	[QSIM_MODE_QUANTUM_RESP]	= "quantum_resp",
};

static int qsim_get_mode(struct iio_dev *indio_dev,
			 const struct iio_chan_spec *chan)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	int mode;

	mutex_lock(&st->lock);
	mode = st->mode[chan->channel];
	mutex_unlock(&st->lock);
	return mode;
}

static int qsim_set_mode(struct iio_dev *indio_dev,
			 const struct iio_chan_spec *chan, unsigned int mode)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);

	if (mode >= QSIM_MODE_MAX)
		return -EINVAL;

	mutex_lock(&st->lock);
	st->mode[chan->channel] = mode;
	mutex_unlock(&st->lock);
	return 0;
}

static const struct iio_enum qsim_mode_enum = {
	.items = qsim_mode_items,
	.num_items = QSIM_MODE_MAX,
	.get = qsim_get_mode,
	.set = qsim_set_mode,
};

const struct iio_chan_spec_ext_info qsim_adc_ext_info[] = {
	IIO_ENUM("mode", IIO_SEPARATE, &qsim_mode_enum),
	IIO_ENUM_AVAILABLE("mode", IIO_SEPARATE, &qsim_mode_enum),
	{ }
};

/* ---------------------------------------------------------------------- */
/* Table-driven unsigned integer knobs                                    */
/* ---------------------------------------------------------------------- */

enum qsim_range_policy {
	QSIM_CLAMP,	/* out-of-range values are clamped */
	QSIM_REJECT,	/* out-of-range values fail with -EINVAL */
};

struct qsim_uint_attr {
	struct device_attribute dev_attr;
	size_t offset;			/* of an unsigned int in qsim_state */
	unsigned int min, max;
	enum qsim_range_policy policy;
	unsigned int zero_means;	/* if non-zero, writing 0 stores this */
	void (*changed)(struct qsim_state *st);	/* called with lock held */
};

static unsigned int *qsim_uint_field(struct qsim_state *st,
				     const struct qsim_uint_attr *qa)
{
	return (unsigned int *)((u8 *)st + qa->offset);
}

static ssize_t qsim_uint_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	struct qsim_uint_attr *qa = container_of(attr, struct qsim_uint_attr, dev_attr);
	unsigned int v;

	mutex_lock(&st->lock);
	v = *qsim_uint_field(st, qa);
	mutex_unlock(&st->lock);
	return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_uint_store(struct device *dev, struct device_attribute *attr,
			       const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	struct qsim_uint_attr *qa = container_of(attr, struct qsim_uint_attr, dev_attr);
	unsigned int v;
	int ret;

	ret = kstrtouint(buf, 0, &v);
	if (ret)
		return ret;

	if (v == 0 && qa->zero_means)
		v = qa->zero_means;
	if (v < qa->min || v > qa->max) {
		if (qa->policy == QSIM_REJECT)
			return -EINVAL;
		v = clamp(v, qa->min, qa->max);
	}

	mutex_lock(&st->lock);
	*qsim_uint_field(st, qa) = v;
	if (qa->changed)
		qa->changed(st);
	mutex_unlock(&st->lock);
	return len;
}

#define QSIM_UINT_ATTR(_name, _field, _min, _max, _policy, _zero, _changed)	\
	static struct qsim_uint_attr qsim_attr_##_name = {			\
		.dev_attr = __ATTR(_name, 0644, qsim_uint_show, qsim_uint_store),\
		.offset = offsetof(struct qsim_state, _field) +			\
			  BUILD_BUG_ON_ZERO(sizeof_field(struct qsim_state, _field) != \
					    sizeof(unsigned int)),		\
		.min = (_min), .max = (_max), .policy = (_policy),		\
		.zero_means = (_zero), .changed = (_changed),			\
	}

static void qsim_resample_changed(struct qsim_state *st)
{
	qsim_update_resample_step(st);
}

static void qsim_resample_mode_changed(struct qsim_state *st)
{
	memset(st->resample_phase_fp, 0, sizeof(st->resample_phase_fp));
}

static void qsim_timestamp_mode_changed(struct qsim_state *st)
{
	if (st->timestamp_mode == QSIM_TS_MODE_VIRTUAL)
		st->virtual_timestamp_ns = 0;
}

static void qsim_pattern_length_changed(struct qsim_state *st)
{
	kvfree(st->pattern_table);
	kvfree(st->pattern_staging);
	st->pattern_table = NULL;
	st->pattern_staging = NULL;
	st->pattern_pos = 0;
}

static void qsim_capture_changed(struct qsim_state *st)
{
	st->capture_count = 0;
	st->capture_active = st->capture_samples > 0;
}

/* Analog channel. */
QSIM_UINT_ATTR(loopback_delay_samples, loopback_delay_samples,
	       0, QSIM_MAX_DELAY_SAMPLES - 1, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(loopback_gain_milli, loopback_gain_milli,
	       1, QSIM_GAIN_MILLI_MAX, QSIM_CLAMP, QSIM_GAIN_MILLI_DEFAULT, NULL);
QSIM_UINT_ATTR(loopback_noise_snr_db, loopback_noise_snr_db,
	       0, QSIM_SNR_DB_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(loopback_distortion_ppm, loopback_distortion_ppm,
	       0, QSIM_DISTORTION_PPM_MAX, QSIM_CLAMP, 0, NULL);

/* Clocks and synthetic sources. */
QSIM_UINT_ATTR(sample_rate_hz, sample_rate_hz,
	       1, UINT_MAX, QSIM_REJECT, 0, qsim_resample_changed);
QSIM_UINT_ATTR(adc_sample_rate_hz, adc_sample_rate_hz,
	       0, UINT_MAX, QSIM_REJECT, 0, qsim_resample_changed);
QSIM_UINT_ATTR(resample_mode, resample_mode,
	       0, QSIM_RESAMPLE_MAX - 1, QSIM_REJECT, 0, qsim_resample_mode_changed);
QSIM_UINT_ATTR(ramp_freq_hz, ramp_freq_hz, 0, UINT_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(sine_freq_hz, sine_freq_hz, 0, UINT_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(timestamp_mode, timestamp_mode,
	       0, QSIM_TS_MODE_REALTIME, QSIM_REJECT, 0, qsim_timestamp_mode_changed);
QSIM_UINT_ATTR(driver_mode, operating_mode,
	       0, QSIM_OP_MODE_MAX - 1, QSIM_REJECT, 0, NULL);

/* ADC front end. */
QSIM_UINT_ATTR(adc_gain_milli, adc_gain_milli,
	       1, QSIM_GAIN_MILLI_MAX, QSIM_CLAMP, QSIM_GAIN_MILLI_DEFAULT, NULL);
QSIM_UINT_ATTR(adc_noise_snr_db, adc_noise_snr_db,
	       0, QSIM_SNR_DB_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(adc_lsb_step, adc_lsb_step, 1, 1U << QSIM_RESOLUTION_BITS,
	       QSIM_CLAMP, 1, NULL);

/* PATTERN and QUANTUM_RESP sources. */
QSIM_UINT_ATTR(pattern_length, pattern_length,
	       0, QSIM_PATTERN_MAX, QSIM_REJECT, 0, qsim_pattern_length_changed);
QSIM_UINT_ATTR(pattern_repeat, pattern_repeat, 0, UINT_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(quantum_decay_time_ns, quantum_decay_time_ns,
	       0, UINT_MAX, QSIM_CLAMP, 0, NULL);
QSIM_UINT_ATTR(quantum_noise_level, quantum_noise_level,
	       0, QSIM_QNOISE_MAX, QSIM_CLAMP, 0, NULL);

/* Capture window for buffered acquisition (0 = unlimited). */
QSIM_UINT_ATTR(capture_samples, capture_samples,
	       0, UINT_MAX, QSIM_CLAMP, 0, qsim_capture_changed);

/* ---------------------------------------------------------------------- */
/* Read-only status                                                       */
/* ---------------------------------------------------------------------- */

#define QSIM_RO_ATTR(_name, _type, _fmt, _expr)				\
	static ssize_t _name##_show(struct device *dev,				\
				    struct device_attribute *attr, char *buf)	\
	{									\
		struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev)); \
		_type v;							\
										\
		mutex_lock(&st->lock);						\
		v = (_expr);							\
		mutex_unlock(&st->lock);					\
		return sysfs_emit(buf, _fmt "\n", v);				\
	}									\
	static DEVICE_ATTR_RO(_name)

QSIM_RO_ATTR(batch_ready_count, unsigned int, "%u", st->batch_ready_count);
QSIM_RO_ATTR(batch_sequence, u64, "%llu", st->batch_sequence);
QSIM_RO_ATTR(timestamp, u64, "%llu", st->last_timestamp_ns);
QSIM_RO_ATTR(buffer_overflow_count, u64, "%llu", st->buffer_overflow_count);
QSIM_RO_ATTR(ext_trigger_count, u64, "%llu", st->ext_trigger_count);
QSIM_RO_ATTR(capture_count, unsigned int, "%u", st->capture_count);
QSIM_RO_ATTR(capture_active, int, "%d", st->capture_active);
QSIM_RO_ATTR(sample_index, u32, "%u", st->sample_index);

/* ---------------------------------------------------------------------- */
/* Knobs with custom semantics                                            */
/* ---------------------------------------------------------------------- */

static ssize_t adc_offset_lsb_show(struct device *dev,
				   struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	int v;

	mutex_lock(&st->lock);
	v = st->adc_offset_lsb;
	mutex_unlock(&st->lock);
	return sysfs_emit(buf, "%d\n", v);
}

static ssize_t adc_offset_lsb_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	int v, ret;

	ret = kstrtoint(buf, 0, &v);
	if (ret)
		return ret;
	v = clamp(v, -(1 << QSIM_RESOLUTION_BITS), 1 << QSIM_RESOLUTION_BITS);

	mutex_lock(&st->lock);
	st->adc_offset_lsb = v;
	mutex_unlock(&st->lock);
	return len;
}
static DEVICE_ATTR_RW(adc_offset_lsb);

/* Batch geometry: changing it reallocates the slot ring. */
static ssize_t qsim_store_batch_geometry(struct device *dev, const char *buf,
					 size_t len, bool size)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	unsigned int v, max = size ? QSIM_BATCH_SIZE_MAX : QSIM_BATCH_SLOTS_MAX;
	int ret;

	ret = kstrtouint(buf, 0, &v);
	if (ret)
		return ret;
	if (!v || v > max)
		return -EINVAL;

	mutex_lock(&st->lock);
	ret = qsim_batch_alloc_locked(st, size ? v : st->batch_buffer_size,
				      size ? st->batch_num_slots : v);
	mutex_unlock(&st->lock);
	return ret ?: len;
}

static ssize_t batch_buffer_size_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%u\n", READ_ONCE(st->batch_buffer_size));
}

static ssize_t batch_buffer_size_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t len)
{
	return qsim_store_batch_geometry(dev, buf, len, true);
}
static DEVICE_ATTR_RW(batch_buffer_size);

static ssize_t batch_num_slots_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%u\n", READ_ONCE(st->batch_num_slots));
}

static ssize_t batch_num_slots_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t len)
{
	return qsim_store_batch_geometry(dev, buf, len, false);
}
static DEVICE_ATTR_RW(batch_num_slots);

/* clear_state: reset the signal chain and drop all queued batch blocks. */
static ssize_t clear_state_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	mutex_lock(&st->lock);
	st->sample_index = 0;
	st->virtual_timestamp_ns = 0;
	st->last_timestamp_ns = 0;
	memset(st->dac_raw, 0, sizeof(st->dac_raw));
	memset(st->loopback_raw, 0, sizeof(st->loopback_raw));
	memset(st->loopback_prev, 0, sizeof(st->loopback_prev));
	memset(st->adc_raw, 0, sizeof(st->adc_raw));
	memset(st->delay_buf, 0, sizeof(st->delay_buf));
	memset(st->delay_pos, 0, sizeof(st->delay_pos));
	memset(st->resample_phase_fp, 0, sizeof(st->resample_phase_fp));
	memset(st->quantum_state, 0, sizeof(st->quantum_state));
	st->pattern_pos = 0;
	qsim_batch_reset_locked(st);
	mutex_unlock(&st->lock);
	return len;
}
static DEVICE_ATTR_WO(clear_state);

static ssize_t trigger_process_scan_store(struct device *dev,
					  struct device_attribute *attr,
					  const char *buf, size_t len)
{
	int ret = qsim_trigger_scan(dev_to_iio_dev(dev));

	return ret ?: len;
}
static DEVICE_ATTR_WO(trigger_process_scan);

static ssize_t trigger_fire_store(struct device *dev,
				  struct device_attribute *attr,
				  const char *buf, size_t len)
{
	qsim_fire_trigger(dev_to_iio_dev(dev));
	return len;
}
static DEVICE_ATTR_WO(trigger_fire);

static ssize_t timer_period_ns_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	s64 ns;

	mutex_lock(&st->lock);
	ns = ktime_to_ns(st->timer_period);
	mutex_unlock(&st->lock);
	return sysfs_emit(buf, "%lld\n", ns);
}

static ssize_t timer_period_ns_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	u64 ns;
	int ret;

	ret = kstrtou64(buf, 0, &ns);
	if (ret)
		return ret;
	/* A floor on the period keeps a careless write from live-locking the CPU. */
	if (ns < QSIM_TIMER_PERIOD_MIN_NS || ns > QSIM_TIMER_PERIOD_MAX_NS)
		return -EINVAL;

	mutex_lock(&st->lock);
	st->timer_period = ns_to_ktime(ns);
	if (st->timer_running)
		hrtimer_start(&st->timer, st->timer_period, HRTIMER_MODE_REL);
	mutex_unlock(&st->lock);
	return len;
}
static DEVICE_ATTR_RW(timer_period_ns);

static ssize_t timer_enable_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%d\n", READ_ONCE(st->timer_running));
}

static ssize_t timer_enable_store(struct device *dev,
				  struct device_attribute *attr,
				  const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	bool enable;
	int ret;

	ret = kstrtobool(buf, &enable);
	if (ret)
		return ret;

	mutex_lock(&st->lock);
	if (enable && !st->timer_trigger) {
		ret = -ENODEV;		/* backend=0 has no triggers */
	} else if (enable && !st->timer_running) {
		WRITE_ONCE(st->timer_running, true);
		hrtimer_start(&st->timer, st->timer_period, HRTIMER_MODE_REL);
	} else if (!enable && st->timer_running) {
		WRITE_ONCE(st->timer_running, false);
		hrtimer_cancel(&st->timer);
	}
	mutex_unlock(&st->lock);
	return ret ?: len;
}
static DEVICE_ATTR_RW(timer_enable);

static ssize_t ext_trigger_enable_show(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%d\n", READ_ONCE(st->ext_trigger_enabled));
}

static ssize_t ext_trigger_enable_store(struct device *dev,
					struct device_attribute *attr,
					const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	bool enable;
	int ret;

	ret = kstrtobool(buf, &enable);
	if (ret)
		return ret;
	WRITE_ONCE(st->ext_trigger_enabled, enable);
	return len;
}
static DEVICE_ATTR_RW(ext_trigger_enable);

/* Simulate an edge on the external trigger input (ignored while disabled). */
static ssize_t ext_trigger_fire_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));
	bool fire;

	mutex_lock(&st->lock);
	fire = st->ext_trigger && st->ext_trigger_enabled;
	if (fire)
		st->ext_trigger_count++;
	mutex_unlock(&st->lock);

	if (fire)
		iio_trigger_poll_nested(st->ext_trigger);
	return len;
}
static DEVICE_ATTR_WO(ext_trigger_fire);

/* Arm a synchronised start: the next trigger restarts the capture window. */
static ssize_t sync_start_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t len)
{
	struct qsim_state *st = qsim_state_from_indio(dev_to_iio_dev(dev));

	mutex_lock(&st->lock);
	st->sync_start_pending = true;
	mutex_unlock(&st->lock);
	return len;
}
static DEVICE_ATTR_WO(sync_start);

#define QSIM_UATTR(_name) (&qsim_attr_##_name.dev_attr.attr)

static struct attribute *qsim_attrs[] = {
	QSIM_UATTR(loopback_delay_samples),
	QSIM_UATTR(loopback_gain_milli),
	QSIM_UATTR(loopback_noise_snr_db),
	QSIM_UATTR(loopback_distortion_ppm),
	QSIM_UATTR(sample_rate_hz),
	QSIM_UATTR(adc_sample_rate_hz),
	QSIM_UATTR(resample_mode),
	QSIM_UATTR(ramp_freq_hz),
	QSIM_UATTR(sine_freq_hz),
	QSIM_UATTR(timestamp_mode),
	QSIM_UATTR(driver_mode),
	QSIM_UATTR(adc_gain_milli),
	QSIM_UATTR(adc_noise_snr_db),
	QSIM_UATTR(adc_lsb_step),
	QSIM_UATTR(pattern_length),
	QSIM_UATTR(pattern_repeat),
	QSIM_UATTR(quantum_decay_time_ns),
	QSIM_UATTR(quantum_noise_level),
	QSIM_UATTR(capture_samples),
	&dev_attr_adc_offset_lsb.attr,
	&dev_attr_batch_buffer_size.attr,
	&dev_attr_batch_num_slots.attr,
	&dev_attr_batch_ready_count.attr,
	&dev_attr_batch_sequence.attr,
	&dev_attr_clear_state.attr,
	&dev_attr_trigger_process_scan.attr,
	&dev_attr_trigger_fire.attr,
	&dev_attr_timestamp.attr,
	&dev_attr_sample_index.attr,
	&dev_attr_timer_period_ns.attr,
	&dev_attr_timer_enable.attr,
	&dev_attr_ext_trigger_enable.attr,
	&dev_attr_ext_trigger_fire.attr,
	&dev_attr_ext_trigger_count.attr,
	&dev_attr_buffer_overflow_count.attr,
	&dev_attr_sync_start.attr,
	&dev_attr_capture_count.attr,
	&dev_attr_capture_active.attr,
	NULL,
};

const struct attribute_group qsim_attr_group = {
	.attrs = qsim_attrs,
};

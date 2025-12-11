// SPDX-License-Identifier: GPL-2.0-only

#include <linux/slab.h>
#include <linux/kernel.h>
#include "qsim.h"

static int qsim_process_batch_slot(struct qsim_state *st, unsigned int slot_idx)
{
    unsigned int i;
    int ch;
    u16 dac_values[QSIM_NUM_CHANNELS];
    u16 *input_buf;
    u16 *output_buf;

    pt_debug("start: slot=%u buffer_size=%u\n", slot_idx, st->batch_buffer_size);

    if (!st->batch_slots || slot_idx >= st->batch_num_slots) {
        pt_debug("end: invalid slot index\n");
        return -EINVAL;
    }

    input_buf = st->batch_slots[slot_idx].input_buffer;
    output_buf = st->batch_slots[slot_idx].output_buffer;

    if (!input_buf || !output_buf) {
        pt_debug("end: buffers not allocated\n");
        return -ENOMEM;
    }

    if (st->batch_buffer_size == 0) {
        pt_debug("end: invalid buffer size\n");
        return -EINVAL;
    }

    for (i = 0; i < st->batch_buffer_size; i++) {
        for (ch = 0; ch < QSIM_NUM_CHANNELS; ch++) {
            dac_values[ch] = input_buf[i * QSIM_NUM_CHANNELS + ch];
        }

        for (ch = 0; ch < QSIM_NUM_CHANNELS; ch++) {
            qsim_apply_dac(st, ch, dac_values[ch]);

            qsim_apply_loopback(st, ch, st->dac_raw[ch]);

            qsim_apply_adc(st, ch);

            output_buf[i * 12 + QSIM_SCAN_DAC0 + ch] = st->dac_raw[ch];
            output_buf[i * 12 + QSIM_SCAN_LOOPBACK0 + ch] = st->loopback_raw[ch];
            output_buf[i * 12 + QSIM_SCAN_ADC0 + ch] = st->adc_raw[ch];
        }

        st->sample_index++;
    }

    pt_debug("end: processed %u samples in slot %u\n", st->batch_buffer_size, slot_idx);
    return 0;
}


int qsim_find_empty_slot(struct qsim_state *st)
{
    unsigned int slot;
    unsigned int checked = 0;

    slot = st->batch_write_slot;
    while (checked < st->batch_num_slots) {
        if (st->batch_slots[slot].status == 0) {
            return (int)slot;
        }
        slot = (slot + 1) % st->batch_num_slots;
        checked++;
    }

    return -1;
}

int qsim_find_ready_slot(struct qsim_state *st)
{
    unsigned int slot;
    u64 oldest_seq = ~0ULL;  /* Maximum u64 value */
    int oldest_slot = -1;

    for (slot = 0; slot < st->batch_num_slots; slot++) {
        if (st->batch_slots[slot].status == 1) {  /* READY */
            if (st->batch_slots[slot].sequence < oldest_seq) {
                oldest_seq = st->batch_slots[slot].sequence;
                oldest_slot = (int)slot;
            }
        }
    }

    return oldest_slot;
}

int qsim_process_batch_buffer(struct qsim_state *st, unsigned int slot_idx)
{
    int ret;

    ret = qsim_process_batch_slot(st, slot_idx);
    if (ret) {
        return ret;
    }

    st->batch_slots[slot_idx].status = 1;
    st->batch_slots[slot_idx].sequence = st->batch_sequence++;
    st->batch_ready_count++;

    pt_debug("slot %u marked ready, sequence=%llu\n", slot_idx, st->batch_slots[slot_idx].sequence);
    return 0;
}


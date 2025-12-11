// SPDX-License-Identifier: GPL-2.0-only


#include "qsim.h"
#include <linux/iio/trigger.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/iio/triggered_buffer.h> 
#include <linux/hrtimer.h>
#include <linux/string.h>

static void qsim_prepare_scan_locked(struct qsim_state *st,
                                     u16 *scan,
                                     u64 *timestamp_ns)
{
    int ch;

    for (ch = 0; ch < QSIM_NUM_CHANNELS; ch++) {
        qsim_apply_loopback(st, ch, st->dac_raw[ch]);
        qsim_apply_adc(st, ch);

        scan[QSIM_SCAN_DAC0 + ch] = st->dac_raw[ch];
        scan[QSIM_SCAN_LOOPBACK0 + ch] = st->loopback_raw[ch];
        scan[QSIM_SCAN_ADC0 + ch] = st->adc_raw[ch];
    }

    st->sample_index++;

    if (st->timestamp_mode == QSIM_TS_MODE_VIRTUAL) {
        u64 sample_period_ns;
        unsigned int fs = st->adc_sample_rate_hz ? st->adc_sample_rate_hz : st->sample_rate_hz;

        if (fs > 0) {
            sample_period_ns = 1000000000ULL / (u64)fs;
        } else {
            sample_period_ns = 1000ULL;
        }

        *timestamp_ns = st->virtual_timestamp_ns;
        st->virtual_timestamp_ns += sample_period_ns;
    } else {
        *timestamp_ns = ktime_get_ns();
        st->virtual_timestamp_ns = *timestamp_ns;
    }
}

void qsim_trigger_scan(struct iio_dev *indio_dev)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    struct iio_dev *target = indio_dev;
    u16 scan[QSIM_NUM_CHANNELS * 3]; /* DAC[0..3], LOOPBACK[0..3], ADC[0..3] */
    u64 timestamp_ns = 0;
    bool push = false;

    pt_debug("start: mode=%d\n", st->operating_mode);

    if (!qsim_is_adc(indio_dev) && st->adc_indio) {
        target = st->adc_indio;
    }

    mutex_lock(&st->lock);

    if (st->operating_mode != QSIM_OP_MODE_SINGLE) {
        mutex_unlock(&st->lock);
        pt_debug("end: not in single mode\n");
        return;
    }

    if (qsim_is_adc(target) && st->trigger && st->buffer) {
        mutex_unlock(&st->lock);
        iio_trigger_poll_nested(st->trigger);
    } else {
        qsim_prepare_scan_locked(st, scan, &timestamp_ns);
        if (st->buffer) {
            push = true;
        }
        mutex_unlock(&st->lock);

        if (push) {
            qsim_push_sample(indio_dev, scan, timestamp_ns);
        }
    }

    pt_debug("end: processed all channels\n");
}

void qsim_fire_trigger(struct iio_dev *indio_dev)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    struct iio_dev *adc_dev = indio_dev;

    if (!qsim_is_adc(indio_dev) && st->adc_indio) {
        adc_dev = st->adc_indio;
    }

    st = qsim_state_from_indio(adc_dev);

    if (!st->trigger) {
        pt_debug("fire_trigger: no trigger registered\n");
        return;
    }

    iio_trigger_poll_nested(st->trigger);
}

irqreturn_t qsim_trigger_handler(int irq, void *p)
{
    struct iio_poll_func *pf = p;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u16 scan[QSIM_NUM_CHANNELS * 3];
    u64 timestamp_ns = 0;

    mutex_lock(&st->lock);
    
    if (st->sync_start_pending) {
        st->sync_start_pending = false;
        st->sync_aligned = true;
        st->sync_trigger_sequence++;
        st->capture_count = 0;
        if (st->capture_samples > 0) {
            st->capture_active = true;
        }
    }
    
    if (st->capture_active && st->capture_samples > 0) {
        if (st->capture_count >= st->capture_samples) {
            st->capture_active = false;
            mutex_unlock(&st->lock);
            iio_trigger_notify_done(indio_dev->trig);
            return IRQ_HANDLED;
        }
        st->capture_count++;
    }
    
    if (st->dac_buffer && st->operating_mode == QSIM_OP_MODE_BUFFER) {
        qsim_process_dac_buffer(st);
    }
    
    if (st->sync_aligned) {
        st->sync_aligned = false;
    }
    
    qsim_prepare_scan_locked(st, scan, &timestamp_ns);
    
    if (st->buffer) {
        /* TODO: Implement proper buffer size checking for kernel 5.15 */
    }
    
    mutex_unlock(&st->lock);

    iio_push_to_buffers_with_timestamp(indio_dev, scan, timestamp_ns);
    iio_trigger_notify_done(indio_dev->trig);

    return IRQ_HANDLED;
}

irqreturn_t qsim_dac_trigger_handler(int irq, void *p)
{
    struct iio_poll_func *pf = p;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct qsim_state *st = qsim_state_from_indio(indio_dev);

    mutex_lock(&st->lock);
    qsim_process_dac_buffer(st);
    mutex_unlock(&st->lock);

    iio_trigger_notify_done(indio_dev->trig);
    return IRQ_HANDLED;
}

enum hrtimer_restart qsim_timer_trigger_callback(struct hrtimer *timer)
{
    struct qsim_state *st = container_of(timer, struct qsim_state, timer);
    
    if (st->timer_trigger && st->timer_running) {
        iio_trigger_poll_nested(st->timer_trigger);
        hrtimer_forward_now(timer, st->timer_period);
        return HRTIMER_RESTART;
    }
    
    return HRTIMER_NORESTART;
}

void qsim_process_dac_buffer(struct qsim_state *st)
{
    pt_debug("DAC buffer processing: using batch buffer system\n");    
}


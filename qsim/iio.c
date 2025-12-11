// SPDX-License-Identifier: GPL-2.0-only
/*
 * IIO callbacks for qsim
 */

#include "qsim.h"

void qsim_push_sample(struct iio_dev *indio_dev, u16 *scan, u64 timestamp_ns)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);

    pt_debug("start: timestamp_ns=%llu\n", timestamp_ns);

    if (!st->buffer) {
        pt_debug("end: no buffer\n");
        return;
    }

    iio_push_to_buffers_with_timestamp(indio_dev, scan, timestamp_ns);
    pt_debug("end\n");
}

static int qsim_read_raw(struct iio_dev *indio_dev,
                         const struct iio_chan_spec *chan,
                         int *val, int *val2, long mask)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool is_adc = qsim_is_adc(indio_dev);
    int ret = -EINVAL;

    pt_debug("start\n");

    mutex_lock(&st->lock);

    switch (mask) {
        case IIO_CHAN_INFO_RAW:
            if (chan->type != IIO_VOLTAGE)
                break;

            if (chan->output) {
                if (chan->channel < 0 || chan->channel >= QSIM_NUM_CHANNELS) {
                    break;
                }

                *val = st->dac_raw[chan->channel];
                ret = IIO_VAL_INT;
                break;
            }

            if (!is_adc) {
                break;
            }

            /* ADC device: read DAC mirror, loopback, or ADC */
            if (chan->channel < 0 || chan->channel >= QSIM_NUM_CHANNELS)
                break;

            if (chan->scan_index >= QSIM_SCAN_DAC0 &&
                chan->scan_index <= QSIM_SCAN_DAC3) {
                *val = st->dac_raw[chan->channel];
                ret = IIO_VAL_INT;
            } else if (chan->scan_index >= QSIM_SCAN_LOOPBACK0 &&
                       chan->scan_index <= QSIM_SCAN_LOOPBACK3) {
                *val = st->loopback_raw[chan->channel];
                ret = IIO_VAL_INT;
            } else if (chan->scan_index >= QSIM_SCAN_ADC0 &&
                       chan->scan_index <= QSIM_SCAN_ADC3) {
                *val = st->adc_raw[chan->channel];
                ret = IIO_VAL_INT;
            }
            break;

        case IIO_CHAN_INFO_SAMP_FREQ:
            *val = st->sample_rate_hz;
            *val2 = 0;
            ret = IIO_VAL_INT;
            break;

        default:
            break;
    }

    mutex_unlock(&st->lock);
    pt_debug("end\n");
    return ret;
}

static int qsim_write_raw(struct iio_dev *indio_dev,
                          const struct iio_chan_spec *chan,
                          int val, int val2, long mask)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool is_adc = qsim_is_adc(indio_dev);
    int ret = -EINVAL;
    bool push = false;

    /* DAC[0..3], LOOPBACK[0..3], ADC[0..3] */
    u16 scan[QSIM_NUM_CHANNELS * 3]; 
    u64 timestamp_ns = 0;
    int i;
    struct iio_dev *push_dev = qsim_is_adc(indio_dev) ?
                               indio_dev : qsim_state_from_indio(indio_dev)->adc_indio;

    pt_debug("start\n");

    mutex_lock(&st->lock);

    switch (mask) {
        case IIO_CHAN_INFO_RAW:
            if (chan->type != IIO_VOLTAGE)
                break;

            if (!chan->output) {
                ret = -EPERM;
                break;
            }

            if (is_adc) {
                ret = -EPERM;
                break;
            }

            if (chan->channel < 0 || chan->channel >= QSIM_NUM_CHANNELS) {
                ret = -EINVAL;
                break;
            }

            qsim_apply_dac(st, chan->channel, (u16)val);

            pr_debug("qsim: write_raw ch=%d dac_raw=%u mode=%d\n",
                    chan->channel, st->dac_raw[chan->channel], st->operating_mode);

            if (st->operating_mode == QSIM_OP_MODE_SINGLE) {
                ret = 0;
            } else if (st->operating_mode == QSIM_OP_MODE_BUFFER) {
                ret = -EPERM;
                pr_debug("qsim: single write not allowed in buffer mode\n");
            } else {
                qsim_apply_loopback(st, chan->channel, st->dac_raw[chan->channel]);
                qsim_apply_adc(st, chan->channel);

                pr_info("qsim: after loopback+adc ch=%d loopback_raw=%u adc_raw=%u\n",
                        chan->channel,
                        st->loopback_raw[chan->channel],
                        st->adc_raw[chan->channel]);

                for (i = 0; i < QSIM_NUM_CHANNELS; i++) {
                    scan[QSIM_SCAN_DAC0 + i] = st->dac_raw[i];
                    scan[QSIM_SCAN_LOOPBACK0 + i] = st->loopback_raw[i];
                    scan[QSIM_SCAN_ADC0 + i] = st->adc_raw[i];
                }

                if (st->buffer) {
                    if (st->timestamp_mode == QSIM_TS_MODE_VIRTUAL) {
                        u64 sample_period_ns;
                        if (st->sample_rate_hz > 0) {
                            sample_period_ns = 1000000000ULL / (u64)st->sample_rate_hz;
                        } else {
                            sample_period_ns = 1000ULL; /* 1 us default */
                        }
                        timestamp_ns = st->virtual_timestamp_ns;
                        st->virtual_timestamp_ns += sample_period_ns;
                    } else {
                        timestamp_ns = ktime_get_ns();
                    }
                    push = true;
                }
                ret = 0;
            }
            break;

        case IIO_CHAN_INFO_SAMP_FREQ:
            if (val <= 0) {
                ret = -EINVAL;
                break;
            }
            st->sample_rate_hz = val;
            ret = 0;
            break;

        default:
            break;
    }

    mutex_unlock(&st->lock);

    if (push && push_dev)
        qsim_push_sample(push_dev, scan, timestamp_ns);

    pt_debug("end\n");
    return ret;
}

int qsim_validate_trigger(struct iio_dev *indio_dev,
                          struct iio_trigger *trig)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);

    if (!qsim_is_adc(indio_dev)) {
        return -EINVAL;
    }

    if (st->trigger != trig) {
        return -EINVAL;
    }

    return 0;
}

int qsim_update_scan_mode(struct iio_dev *indio_dev,
                          const unsigned long *scan_mask)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool is_adc = qsim_is_adc(indio_dev);

    pt_debug("start: is_adc=%d\n", is_adc);

    mutex_lock(&st->lock);
    if (scan_mask) {
        if (is_adc) {
            st->active_scan_mask = *scan_mask;
        } else
            st->active_dac_scan_mask = *scan_mask;
        }
    } else {
        if (is_adc) {
            st->active_scan_mask = 0;
        } else {
            st->active_dac_scan_mask = 0;
        }
    }
    mutex_unlock(&st->lock);

    pt_debug("end: %s mask=0x%lx\n", is_adc ? "ADC" : "DAC",
             is_adc ? st->active_scan_mask : st->active_dac_scan_mask);
    return 0;
}

const struct iio_info qsim_info = {
    .read_raw = qsim_read_raw,
    .write_raw = qsim_write_raw,
    .attrs = &qsim_attr_group,
    .validate_trigger = qsim_validate_trigger,
    .update_scan_mode = qsim_update_scan_mode,
};


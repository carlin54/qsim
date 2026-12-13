// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim IIO read_raw/write_raw callbacks and iio_info tables.
 */

#include "qsim.h"

static int qsim_read_raw(struct iio_dev *indio_dev,
			 struct iio_chan_spec const *chan,
			 int *val, int *val2, long mask)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	int ch = chan->channel;
	int ret = -EINVAL;

	if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
		return -EINVAL;

	mutex_lock(&st->lock);
	switch (mask) {
	case IIO_CHAN_INFO_RAW:
		if (chan->output || chan->scan_index < QSIM_SCAN_LOOPBACK0)
			*val = st->dac_raw[ch];
		else if (chan->scan_index < QSIM_SCAN_ADC0)
			*val = st->loopback_raw[ch];
		else
			*val = st->adc_raw[ch];
		ret = IIO_VAL_INT;
		break;
	case IIO_CHAN_INFO_SAMP_FREQ:
		*val = st->sample_rate_hz;
		ret = IIO_VAL_INT;
		break;
	}
	mutex_unlock(&st->lock);

	return ret;
}

static int qsim_write_raw(struct iio_dev *indio_dev,
			  struct iio_chan_spec const *chan,
			  int val, int val2, long mask)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	struct qsim_scan scan = { };
	int ret = 0;

	mutex_lock(&st->lock);
	switch (mask) {
	case IIO_CHAN_INFO_RAW:
		/* Only the DAC device's output channels are writable. */
		if (!chan->output || chan->channel < 0 ||
		    chan->channel >= QSIM_NUM_CHANNELS || val < 0) {
			ret = -EINVAL;
			break;
		}

		switch (st->operating_mode) {
		case QSIM_OP_MODE_SINGLE:
			qsim_apply_dac(st, chan->channel, min(val, (int)U16_MAX));
			break;
		case QSIM_OP_MODE_AUTO:
			qsim_apply_dac(st, chan->channel, min(val, (int)U16_MAX));
			qsim_clock_chain_locked(st, &scan);
			qsim_push_scan(st, &scan);
			break;
		default:
			/* STREAM mode: samples go through the batch interface. */
			ret = -EBUSY;
			break;
		}
		break;
	case IIO_CHAN_INFO_SAMP_FREQ:
		if (val <= 0) {
			ret = -EINVAL;
			break;
		}
		st->sample_rate_hz = val;
		qsim_update_resample_step(st);
		break;
	default:
		ret = -EINVAL;
		break;
	}
	mutex_unlock(&st->lock);

	return ret;
}

static int qsim_validate_trigger(struct iio_dev *indio_dev,
				 struct iio_trigger *trig)
{
	return iio_trigger_get_drvdata(trig) == indio_dev ? 0 : -EINVAL;
}

const struct iio_info qsim_adc_info = {
	.read_raw = qsim_read_raw,
	.write_raw = qsim_write_raw,
	.attrs = &qsim_attr_group,
	.validate_trigger = qsim_validate_trigger,
};

const struct iio_info qsim_dac_info = {
	.read_raw = qsim_read_raw,
	.write_raw = qsim_write_raw,
};

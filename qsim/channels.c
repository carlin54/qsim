// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim IIO channel definitions.
 *
 * The ADC-side device exposes three views of every channel, in scan order:
 *   in_voltageN_dac_raw       - the code the DAC is currently driving
 *   in_voltageN_loopback_raw  - the analog channel output (delay, gain,
 *                               noise, distortion applied)
 *   in_voltageN_adc_raw       - what the ADC samples (gain, offset, noise,
 *                               quantisation, or a synthetic source)
 * plus a timestamp. The DAC-side device exposes out_voltageN_dac_raw.
 */

#include "qsim.h"

#define QSIM_SCAN_TYPE {			\
	.sign = 'u',				\
	.realbits = QSIM_RESOLUTION_BITS,	\
	.storagebits = 16,			\
	.endianness = IIO_CPU,			\
}

#define QSIM_IN_CHAN(_ch, _name, _base, _ext) {			\
	.type = IIO_VOLTAGE,					\
	.indexed = 1,						\
	.channel = (_ch),					\
	.extend_name = (_name),					\
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),		\
	.info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),\
	.scan_index = (_base) + (_ch),				\
	.scan_type = QSIM_SCAN_TYPE,				\
	.ext_info = (_ext),					\
}

#define QSIM_OUT_CHAN(_ch) {					\
	.type = IIO_VOLTAGE,					\
	.output = 1,						\
	.indexed = 1,						\
	.channel = (_ch),					\
	.extend_name = "dac",					\
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),		\
	.info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),\
	.scan_index = -1,					\
}

const struct iio_chan_spec qsim_adc_channels[] = {
	QSIM_IN_CHAN(0, "dac", QSIM_SCAN_DAC0, NULL),
	QSIM_IN_CHAN(1, "dac", QSIM_SCAN_DAC0, NULL),
	QSIM_IN_CHAN(2, "dac", QSIM_SCAN_DAC0, NULL),
	QSIM_IN_CHAN(3, "dac", QSIM_SCAN_DAC0, NULL),

	QSIM_IN_CHAN(0, "loopback", QSIM_SCAN_LOOPBACK0, NULL),
	QSIM_IN_CHAN(1, "loopback", QSIM_SCAN_LOOPBACK0, NULL),
	QSIM_IN_CHAN(2, "loopback", QSIM_SCAN_LOOPBACK0, NULL),
	QSIM_IN_CHAN(3, "loopback", QSIM_SCAN_LOOPBACK0, NULL),

	QSIM_IN_CHAN(0, "adc", QSIM_SCAN_ADC0, qsim_adc_ext_info),
	QSIM_IN_CHAN(1, "adc", QSIM_SCAN_ADC0, qsim_adc_ext_info),
	QSIM_IN_CHAN(2, "adc", QSIM_SCAN_ADC0, qsim_adc_ext_info),
	QSIM_IN_CHAN(3, "adc", QSIM_SCAN_ADC0, qsim_adc_ext_info),

	IIO_CHAN_SOFT_TIMESTAMP(QSIM_SCAN_TIMESTAMP),
};

const struct iio_chan_spec qsim_dac_channels[] = {
	QSIM_OUT_CHAN(0),
	QSIM_OUT_CHAN(1),
	QSIM_OUT_CHAN(2),
	QSIM_OUT_CHAN(3),
};

/*
 * The driver always produces full 12-word scans. Advertising only the full
 * mask makes the IIO core demux the scan down to whatever subset of
 * channels userspace enabled, instead of the driver having to pack it.
 */
const unsigned long qsim_scan_masks[] = {
	GENMASK(QSIM_SCAN_WORDS - 1, 0),
	0,
};

const unsigned int qsim_num_adc_channels = ARRAY_SIZE(qsim_adc_channels);
const unsigned int qsim_num_dac_channels = ARRAY_SIZE(qsim_dac_channels);

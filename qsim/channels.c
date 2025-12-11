// SPDX-License-Identifier: GPL-2.0-only
/*
 * Channel definitions for qsim
 */

#include "qsim.h"


const struct iio_chan_spec qsim_adc_channels[] = {
        /* DAC mirror channels (read-only, output=0) */
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 0,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC0,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 1,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC1,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 2,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC2,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 3,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC3,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },

        /* Loopback outputs */
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 0,
                .extend_name = "loopback",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_LOOPBACK0,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 1,
                .extend_name = "loopback",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_LOOPBACK1,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 2,
                .extend_name = "loopback",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_LOOPBACK2,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 3,
                .extend_name = "loopback",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_LOOPBACK3,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },

        /* ADC channels */
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 0,
                .extend_name = "adc",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_ADC0,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
                .ext_info = qsim_adc_ext_info,
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 1,
                .extend_name = "adc",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_ADC1,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
                .ext_info = qsim_adc_ext_info,
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 2,
                .extend_name = "adc",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_ADC2,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
                .ext_info = qsim_adc_ext_info,
        },
        {
                .type = IIO_VOLTAGE,
                .indexed = 1,
                .channel = 3,
                .extend_name = "adc",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_ADC3,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
                .ext_info = qsim_adc_ext_info,
        },

        /* Timestamp for buffered mode */
        IIO_CHAN_SOFT_TIMESTAMP(QSIM_SCAN_TIMESTAMP),
};

const struct iio_chan_spec qsim_dac_channels[] = {
        {
                .type = IIO_VOLTAGE,
                .output = 1,
                .indexed = 1,
                .channel = 0,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC0,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .output = 1,
                .indexed = 1,
                .channel = 1,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC1,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .output = 1,
                .indexed = 1,
                .channel = 2,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC2,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
        {
                .type = IIO_VOLTAGE,
                .output = 1,
                .indexed = 1,
                .channel = 3,
                .extend_name = "dac",
                .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
                .info_mask_shared_by_dir = BIT(IIO_CHAN_INFO_SAMP_FREQ),
                .scan_index = QSIM_SCAN_DAC3,
                .scan_type = {
                        .sign = 'u',
                        .realbits = 12,
                        .storagebits = 16,
                        .shift = 0,
                },
        },
};

const unsigned int qsim_num_adc_channels = ARRAY_SIZE(qsim_adc_channels);
const unsigned int qsim_num_dac_channels = ARRAY_SIZE(qsim_dac_channels);


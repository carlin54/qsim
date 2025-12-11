// SPDX-License-Identifier: GPL-2.0-only
/*
 * Sysfs attributes for qsim
 */

#include <linux/string.h>
#include "qsim.h"

static const char * const qsim_mode_items[QSIM_MODE_MAX] = {
    [QSIM_MODE_LOOPBACK]        = "loopback",
    [QSIM_MODE_RAMP]            = "ramp",
    [QSIM_MODE_SINE]            = "sine",
    [QSIM_MODE_QUANTUM]         = "quantum",
    [QSIM_MODE_PATTERN]         = "pattern",
    [QSIM_MODE_QUANTUM_RESP]    = "quantum_resp",
};

static int qsim_get_mode(struct iio_dev *indio_dev,
                         const struct iio_chan_spec *chan)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int mode;
    int ch;

    pt_debug("start\n");

    if (chan->channel < 0 || chan->channel >= QSIM_NUM_CHANNELS)
        return -EINVAL;

    ch = chan->channel;

    mutex_lock(&st->lock);
    mode = st->mode[ch];
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return mode;
}

static int qsim_set_mode(struct iio_dev *indio_dev,
                         const struct iio_chan_spec *chan,
                         unsigned int mode)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int ch;

    pt_debug("start\n");

    if (mode >= QSIM_MODE_MAX) {
        pt_debug("end\n");
        return -EINVAL;
    }

    if (chan->channel < 0 || chan->channel >= QSIM_NUM_CHANNELS) {
        pt_debug("end\n");
        return -EINVAL;
    }

    ch = chan->channel;

    mutex_lock(&st->lock);
    st->mode[ch] = mode;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return 0;
}

static const struct iio_enum qsim_mode_enum = {
    .items     = qsim_mode_items,
    .num_items = QSIM_MODE_MAX,
    .get       = qsim_get_mode,
    .set       = qsim_set_mode,
};

/* Extended attributes for ADC channels - includes mode enum (per-channel) */
const struct iio_chan_spec_ext_info qsim_adc_ext_info[] = {
    IIO_ENUM("mode", IIO_SEPARATE, &qsim_mode_enum),
    IIO_ENUM_AVAILABLE("mode", IIO_SEPARATE, &qsim_mode_enum),
    { }
};

/* adc_gain_milli */
static ssize_t qsim_show_adc_gain(struct device *dev,
                                  struct device_attribute *attr,
                                  char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->adc_gain_milli;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_adc_gain(struct device *dev,
                                   struct device_attribute *attr,
                                   const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v == 0) {
        v = QSIM_ADC_GAIN_MILLI_DEFAULT;
    }
    if (v > QSIM_ADC_GAIN_MILLI_MAX) {
        v = QSIM_ADC_GAIN_MILLI_MAX;
    }

    mutex_lock(&st->lock);
    st->adc_gain_milli = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(adc_gain_milli, 0644,
                   qsim_show_adc_gain,
                   qsim_store_adc_gain);

/* adc_offset_lsb */
static ssize_t qsim_show_adc_offset(struct device *dev,
                                    struct device_attribute *attr,
                                    char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->adc_offset_lsb;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%d\n", v);
}

static ssize_t qsim_store_adc_offset(struct device *dev,
                                     struct device_attribute *attr,
                                     const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtoint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    mutex_lock(&st->lock);
    st->adc_offset_lsb = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(adc_offset_lsb, 0644,
                   qsim_show_adc_offset,
                   qsim_store_adc_offset);

/* adc_noise_snr_db */
static ssize_t qsim_show_adc_noise_snr(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->adc_noise_snr_db;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_adc_noise_snr(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v > QSIM_ADC_SNR_DB_MAX)
        v = QSIM_ADC_SNR_DB_MAX;

    mutex_lock(&st->lock);
    st->adc_noise_snr_db = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(adc_noise_snr_db, 0644,
                   qsim_show_adc_noise_snr,
                   qsim_store_adc_noise_snr);

/* adc_lsb_step */
static ssize_t qsim_show_adc_lsb_step(struct device *dev,
                                      struct device_attribute *attr,
                                      char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->adc_lsb_step;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_adc_lsb_step(struct device *dev,
                                       struct device_attribute *attr,
                                       const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v == 0) {
        v = 1;
    }

    mutex_lock(&st->lock);
    st->adc_lsb_step = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(adc_lsb_step, 0644,
                   qsim_show_adc_lsb_step,
                   qsim_store_adc_lsb_step);

/* sample_rate_hz (global, all channels share this) */
static ssize_t qsim_show_sample_rate(struct device *dev,
                                     struct device_attribute *attr,
                                     char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->sample_rate_hz;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_sample_rate(struct device *dev,
                                      struct device_attribute *attr,
                                      const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v == 0) {
        pt_debug("end\n");
        return -EINVAL;
    }

    mutex_lock(&st->lock);
    st->sample_rate_hz = v;
    if (st->adc_sample_rate_hz == 0)
        st->adc_sample_rate_hz = v;
    qsim_update_resample_step(st);
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(sample_rate_hz, 0644, qsim_show_sample_rate, qsim_store_sample_rate);

/* adc_sample_rate_hz */
static ssize_t qsim_show_adc_sample_rate(struct device *dev,
                                         struct device_attribute *attr,
                                         char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    mutex_lock(&st->lock);
    v = st->adc_sample_rate_hz;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_adc_sample_rate(struct device *dev,
                                          struct device_attribute *attr,
                                          const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }

    if (v == 0) {
        return -EINVAL;
    }

    mutex_lock(&st->lock);
    st->adc_sample_rate_hz = v;
    qsim_update_resample_step(st);
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(adc_sample_rate_hz, 0644,
                   qsim_show_adc_sample_rate,
                   qsim_store_adc_sample_rate);

/* resample_mode: 0=hold, 1=linear */
static ssize_t qsim_show_resample_mode(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    mutex_lock(&st->lock);
    v = st->resample_mode;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_resample_mode(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret)
        return ret;

    if (v >= QSIM_RESAMPLE_MAX)
        return -EINVAL;

    mutex_lock(&st->lock);
    st->resample_mode = v;
    {
        int i;
        for (i = 0; i < QSIM_NUM_CHANNELS; i++)
            st->resample_phase_fp[i] = 0;
    }
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(resample_mode, 0644,
                   qsim_show_resample_mode,
                   qsim_store_resample_mode);

/* delay_samples */
static ssize_t qsim_show_loopback_delay(struct device *dev,
                                        struct device_attribute *attr,
                                        char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->loopback_delay_samples;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_loopback_delay(struct device *dev,
                                         struct device_attribute *attr,
                                         const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v > QSIM_MAX_DELAY_SAMPLES) {
        v = QSIM_MAX_DELAY_SAMPLES;
    }

    mutex_lock(&st->lock);
    st->loopback_delay_samples = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(loopback_delay_samples, 0644,
                   qsim_show_loopback_delay,
                   qsim_store_loopback_delay);

/* gain_milli */
static ssize_t qsim_show_loopback_gain(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->loopback_gain_milli;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_loopback_gain(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    pt_debug("start\n");
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v == 0) { 
        v = QSIM_GAIN_MILLI_DEFAULT;
    }

    if (v > QSIM_GAIN_MILLI_MAX) {
        v = QSIM_GAIN_MILLI_MAX;
    }

    mutex_lock(&st->lock);
    st->loopback_gain_milli = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(loopback_gain_milli, 0644,
                   qsim_show_loopback_gain,
                   qsim_store_loopback_gain);

/* noise_snr_db */
static ssize_t qsim_show_loopback_noise_snr(struct device *dev,
                                            struct device_attribute *attr,
                                            char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    pt_debug("start\n");

    mutex_lock(&st->lock);
    v = st->loopback_noise_snr_db;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_loopback_noise_snr(struct device *dev,
                                             struct device_attribute *attr,
                                             const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    pt_debug("start\n");
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end\n");
        return ret;
    }

    if (v > QSIM_SNR_DB_MAX)
        v = QSIM_SNR_DB_MAX;

    mutex_lock(&st->lock);
    st->loopback_noise_snr_db = v;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(loopback_noise_snr_db, 0644,
                   qsim_show_loopback_noise_snr,
                   qsim_store_loopback_noise_snr);

/* loopback_distortion_ppm */
static ssize_t qsim_show_loopback_distortion(struct device *dev,
                                             struct device_attribute *attr,
                                             char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    mutex_lock(&st->lock);
    v = st->loopback_distortion_ppm;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_loopback_distortion(struct device *dev,
                                              struct device_attribute *attr,
                                              const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret)
        return ret;

    /* clamp */
    if (v > 1000000) {
        v = 1000000;
    }

    mutex_lock(&st->lock);
    st->loopback_distortion_ppm = v;
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(loopback_distortion_ppm, 0644,
                   qsim_show_loopback_distortion,
                   qsim_store_loopback_distortion);

/* ramp_freq_hz */
static ssize_t qsim_show_ramp_freq(struct device *dev,
                                   struct device_attribute *attr,
                                   char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    mutex_lock(&st->lock);
    v = st->ramp_freq_hz;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_ramp_freq(struct device *dev,
                                    struct device_attribute *attr,
                                    const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }

    mutex_lock(&st->lock);
    st->ramp_freq_hz = v;
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(ramp_freq_hz, 0644,
                   qsim_show_ramp_freq,
                   qsim_store_ramp_freq);

/* sine_freq_hz */
static ssize_t qsim_show_sine_freq(struct device *dev,
                                   struct device_attribute *attr,
                                   char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;

    mutex_lock(&st->lock);
    v = st->sine_freq_hz;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_sine_freq(struct device *dev,
                                    struct device_attribute *attr,
                                    const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret)
        return ret;

    mutex_lock(&st->lock);
    st->sine_freq_hz = v;
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(sine_freq_hz, 0644,
                   qsim_show_sine_freq,
                   qsim_store_sine_freq);

/* timestamp_mode */
/* 0 = virtual (simulated, increments by 1/fs), 1 = realtime (uses ktime_get_ns()) */
static ssize_t qsim_show_timestamp_mode(struct device *dev,
                                        struct device_attribute *attr,
                                        char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int mode;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    mode = (unsigned int)st->timestamp_mode;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", mode);
}

static ssize_t qsim_store_timestamp_mode(struct device *dev,
                                         struct device_attribute *attr,
                                         const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end: invalid input\n");
        return ret;
    }

    if (v > QSIM_TS_MODE_REALTIME) {
        pt_debug("end: out of range\n");
        return -EINVAL;
    }

    mutex_lock(&st->lock);
    st->timestamp_mode = (enum qsim_timestamp_mode)v;
    /* Reset virtual timestamp when switching to virtual mode */
    if (v == QSIM_TS_MODE_VIRTUAL)
        st->virtual_timestamp_ns = 0;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(timestamp_mode, 0644,
                   qsim_show_timestamp_mode,
                   qsim_store_timestamp_mode);

static void qsim_clear_batch_buffers_locked(struct qsim_state *st)
{
    size_t input_size, output_size;
    unsigned int i;

    if (!st->batch_slots || st->batch_buffer_size == 0)
        goto reset_counters;

    input_size = st->batch_buffer_size * QSIM_NUM_CHANNELS * sizeof(u16);
    output_size = st->batch_buffer_size * 12 * sizeof(u16);

    for (i = 0; i < st->batch_num_slots; i++) {
        if (st->batch_slots[i].input_buffer) {
            memset(st->batch_slots[i].input_buffer, 0, input_size);
        }

        if (st->batch_slots[i].output_buffer) {
            memset(st->batch_slots[i].output_buffer, 0, output_size);
        }
        st->batch_slots[i].status = 0;
        st->batch_slots[i].sequence = 0;
    }

reset_counters:
    st->batch_write_slot = 0;
    st->batch_read_slot = 0;
    st->batch_ready_count = 0;
    st->batch_sequence = 0;
}

static void qsim_clear_state_locked(struct qsim_state *st)
{
    int i, j;

    st->sample_index = 0;
    st->virtual_timestamp_ns = 0;

    for (i = 0; i < QSIM_NUM_CHANNELS; i++) {
        st->dac_raw[i] = 0;
        st->loopback_raw[i] = 0;
        st->adc_raw[i] = 0;
        st->delay_pos[i] = 0;
        for (j = 0; j < QSIM_MAX_DELAY_SAMPLES; j++) {
            st->delay_buf[i][j] = 0;
        }
    }

    qsim_clear_batch_buffers_locked(st);
}

static ssize_t qsim_store_clear_state(struct device *dev,
                                      struct device_attribute *attr,
                                      const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);

    pt_debug("start: clearing state\n");

    mutex_lock(&st->lock);
    qsim_clear_state_locked(st);
    mutex_unlock(&st->lock);

    pt_debug("end: cleared\n");
    return len;
}

static DEVICE_ATTR(clear_state, 0200,
                   NULL,
                   qsim_store_clear_state);

/* batch_buffer_size */
static ssize_t qsim_show_batch_buffer_size(struct device *dev,
                                           struct device_attribute *attr,
                                           char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int size;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    size = st->batch_buffer_size;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", size);
}

static ssize_t qsim_store_batch_buffer_size(struct device *dev,
                                            struct device_attribute *attr,
                                            const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    size_t input_size, output_size;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end: invalid input\n");
        return ret;
    }

    if (v == 0) {
        pt_debug("end: buffer size must be > 0\n");
        return -EINVAL;
    }

    mutex_lock(&st->lock);

    if (st->batch_buffer_size != v) {
        int i;
        
        if (st->batch_ready_count > 0) {
            mutex_unlock(&st->lock);
            pt_debug("end: cannot change size while buffers are in flight (ready_count=%u)\n", 
                     st->batch_ready_count);
            return -EBUSY;  /* Prevent data loss - user must read all buffers first */
        }
        
        if (st->batch_slots) {
            for (i = 0; i < (int)st->batch_num_slots; i++) {
                if (st->batch_slots[i].input_buffer) {
                    kfree(st->batch_slots[i].input_buffer);
                    st->batch_slots[i].input_buffer = NULL;
                }
                if (st->batch_slots[i].output_buffer) {
                    kfree(st->batch_slots[i].output_buffer);
                    st->batch_slots[i].output_buffer = NULL;
                }
                st->batch_slots[i].status = 0;  /* EMPTY */
                st->batch_slots[i].sequence = 0;
            }
        }

        if (!st->batch_slots) {
            st->batch_slots = kcalloc(st->batch_num_slots, sizeof(*st->batch_slots), GFP_KERNEL);
            if (!st->batch_slots) {
                mutex_unlock(&st->lock);
                pt_debug("end: failed to allocate slot array\n");
                return -ENOMEM;
            }
        }

        input_size = v * QSIM_NUM_CHANNELS * sizeof(u16);
        output_size = v * 12 * sizeof(u16);  /* 12 values per sample */

        for (i = 0; i < (int)st->batch_num_slots; i++) {
            st->batch_slots[i].input_buffer = kmalloc(input_size, GFP_KERNEL);
            if (!st->batch_slots[i].input_buffer) {
                for (i--; i >= 0; i--) {
                    kfree(st->batch_slots[i].input_buffer);
                    kfree(st->batch_slots[i].output_buffer);
                    st->batch_slots[i].input_buffer = NULL;
                    st->batch_slots[i].output_buffer = NULL;
                }
                mutex_unlock(&st->lock);
                pt_debug("end: failed to allocate input buffers\n");
                return -ENOMEM;
            }

            st->batch_slots[i].output_buffer = kmalloc(output_size, GFP_KERNEL);
            if (!st->batch_slots[i].output_buffer) {
                kfree(st->batch_slots[i].input_buffer);
                st->batch_slots[i].input_buffer = NULL;
                for (i--; i >= 0; i--) {
                    kfree(st->batch_slots[i].input_buffer);
                    kfree(st->batch_slots[i].output_buffer);
                    st->batch_slots[i].input_buffer = NULL;
                    st->batch_slots[i].output_buffer = NULL;
                }
                mutex_unlock(&st->lock);
                pt_debug("end: failed to allocate output buffers\n");
                return -ENOMEM;
            }
        }

        st->batch_buffer_size = v;
        st->batch_write_slot = 0;
        st->batch_read_slot = 0;
        st->batch_ready_count = 0;
        st->batch_sequence = 0;
    }

    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(batch_buffer_size, 0644,
                   qsim_show_batch_buffer_size,
                   qsim_store_batch_buffer_size);

/* buffer_len_samples - kfifo length for buffered streaming */
static ssize_t qsim_show_buffer_len(struct device *dev,
                                    struct device_attribute *attr,
                                    char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int len;

    mutex_lock(&st->lock);
    len = st->buffer_len;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", len);
}

static ssize_t qsim_store_buffer_len(struct device *dev,
                                     struct device_attribute *attr,
                                     const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }

    if (v == 0) {
        return -EINVAL;
    }

    if (v > QSIM_KFIFO_BUFFER_MAX) {
        v = QSIM_KFIFO_BUFFER_MAX;
    }

    mutex_lock(&st->lock);
    st->buffer_len = v;
    mutex_unlock(&st->lock);

    return len;
}

static DEVICE_ATTR(buffer_len_samples, 0644,
                   qsim_show_buffer_len,
                   qsim_store_buffer_len);

/* batch_num_slots - number of buffer slots in circular buffer */
static ssize_t qsim_show_batch_num_slots(struct device *dev,
                                         struct device_attribute *attr,
                                         char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int slots;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    slots = st->batch_num_slots;
    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return sysfs_emit(buf, "%u\n", slots);
}

static ssize_t qsim_store_batch_num_slots(struct device *dev,
                                          struct device_attribute *attr,
                                          const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    int i;
    size_t input_size, output_size;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end: invalid input\n");
        return ret;
    }

    if (v == 0) {
        pt_debug("end: batch_num_slots must be > 0\n");
        return -EINVAL;
    }

    mutex_lock(&st->lock);

    /* Check if there are in-flight buffers in slots we'd be removing */
    if (v < st->batch_num_slots && st->batch_slots) {
        /* Check if any slots beyond the new count have in-flight data */
        for (i = (int)v; i < (int)st->batch_num_slots; i++) {
            if (st->batch_slots[i].status == 1) {  /* READY */
                mutex_unlock(&st->lock);
                pt_debug("end: cannot reduce slots while buffers are in flight\n");
                return -EBUSY;  /* Prevent data loss */
            }
        }
    }

    if (st->batch_num_slots != v) {
        unsigned int old_num_slots = st->batch_num_slots;
        typeof(*st->batch_slots) *new_slots;

        if (v < old_num_slots && st->batch_slots) {
            for (i = (int)v; i < (int)old_num_slots; i++) {
                if (st->batch_slots[i].input_buffer) {
                    kfree(st->batch_slots[i].input_buffer);
                    st->batch_slots[i].input_buffer = NULL;
                }
                if (st->batch_slots[i].output_buffer) {
                    kfree(st->batch_slots[i].output_buffer);
                    st->batch_slots[i].output_buffer = NULL;
                }
            }
        }

        if (!st->batch_slots) {
            new_slots = kcalloc(v, sizeof(*new_slots), GFP_KERNEL);
            if (!new_slots) {
                mutex_unlock(&st->lock);
                pt_debug("end: failed to allocate slot array\n");
                return -ENOMEM;
            }
        } else {
            new_slots = krealloc(st->batch_slots, v * sizeof(*new_slots), GFP_KERNEL);
            if (!new_slots) {
                mutex_unlock(&st->lock);
                pt_debug("end: failed to reallocate slot array\n");
                return -ENOMEM;
            }
            if (v > old_num_slots) {
                memset(&new_slots[old_num_slots], 0, 
                       (v - old_num_slots) * sizeof(*new_slots));
            }
        }

        st->batch_slots = new_slots;

        if (v > old_num_slots && st->batch_buffer_size > 0) {
            input_size = st->batch_buffer_size * QSIM_NUM_CHANNELS * sizeof(u16);
            output_size = st->batch_buffer_size * 12 * sizeof(u16);

            for (i = (int)old_num_slots; i < (int)v; i++) {
                st->batch_slots[i].input_buffer = kmalloc(input_size, GFP_KERNEL);
                if (!st->batch_slots[i].input_buffer) {
                    for (i--; i >= (int)old_num_slots; i--) {
                        kfree(st->batch_slots[i].input_buffer);
                        kfree(st->batch_slots[i].output_buffer);
                        st->batch_slots[i].input_buffer = NULL;
                        st->batch_slots[i].output_buffer = NULL;
                    }
                    mutex_unlock(&st->lock);
                    pt_debug("end: failed to allocate input buffers\n");
                    return -ENOMEM;
                }

                st->batch_slots[i].output_buffer = kmalloc(output_size, GFP_KERNEL);
                if (!st->batch_slots[i].output_buffer) {
                    kfree(st->batch_slots[i].input_buffer);
                    st->batch_slots[i].input_buffer = NULL;
                    for (i--; i >= (int)old_num_slots; i--) {
                        kfree(st->batch_slots[i].input_buffer);
                        kfree(st->batch_slots[i].output_buffer);
                        st->batch_slots[i].input_buffer = NULL;
                        st->batch_slots[i].output_buffer = NULL;
                    }
                    mutex_unlock(&st->lock);
                    pt_debug("end: failed to allocate output buffers\n");
                    return -ENOMEM;
                }
                st->batch_slots[i].status = 0;  /* EMPTY */
                st->batch_slots[i].sequence = 0;
            }
        }

        st->batch_num_slots = v;
        if (st->batch_write_slot >= v) {
            st->batch_write_slot = 0;
        }
        if (st->batch_read_slot >= v) {
            st->batch_read_slot = 0;
        }
    }

    mutex_unlock(&st->lock);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(batch_num_slots, 0644,
                   qsim_show_batch_num_slots,
                   qsim_store_batch_num_slots);

/* batch_input_buffer - write input DAC values */
static ssize_t qsim_store_batch_input_buffer(struct device *dev,
                                             struct device_attribute *attr,
                                             const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    size_t expected_size;
    int slot_idx;
    int ret;

    pt_debug("start\n");

    mutex_lock(&st->lock);

    if (st->batch_buffer_size == 0) {
        mutex_unlock(&st->lock);
        pt_debug("end: buffer not allocated\n");
        return -EINVAL;
    }

    expected_size = st->batch_buffer_size * QSIM_NUM_CHANNELS * sizeof(u16);
    if (len != expected_size) {
        mutex_unlock(&st->lock);
        pt_debug("end: size mismatch: got %zu, expected %zu\n", len, expected_size);
        return -EINVAL;
    }

    slot_idx = qsim_find_empty_slot(st);
    if (slot_idx < 0) {
        mutex_unlock(&st->lock);
        pt_debug("end: all buffers full\n");
        return -EBUSY;
    }

    memcpy(st->batch_slots[slot_idx].input_buffer, buf, len);

    ret = qsim_process_batch_buffer(st, (unsigned int)slot_idx);
    if (ret) {
        st->batch_slots[slot_idx].status = 0;
        mutex_unlock(&st->lock);
        pt_debug("end: processing failed\n");
        return ret;
    }

    st->batch_write_slot = ((unsigned int)slot_idx + 1) % st->batch_num_slots;

    mutex_unlock(&st->lock);

    pt_debug("end: wrote to slot %d, sequence=%llu\n", slot_idx, st->batch_slots[slot_idx].sequence);
    return len;
}

static DEVICE_ATTR(batch_input_buffer, 0200,
                   NULL,
                   qsim_store_batch_input_buffer);

/* batch_output_buffer - read processed output (FIFO order) */
static ssize_t qsim_show_batch_output_buffer(struct device *dev,
                                             struct device_attribute *attr,
                                             char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    size_t output_size;
    int slot_idx;

    pt_debug("start\n");

    mutex_lock(&st->lock);

    if (st->batch_buffer_size == 0 || !st->batch_slots) {
        mutex_unlock(&st->lock);
        pt_debug("end: buffer not allocated\n");
        return -EINVAL;
    }

    /* Find oldest ready slot (FIFO order by sequence number) */
    slot_idx = qsim_find_ready_slot(st);
    if (slot_idx < 0) {
        mutex_unlock(&st->lock);
        pt_debug("end: no ready buffers\n");
        return -EAGAIN;  /* No data ready - userspace should retry */
    }

    output_size = st->batch_buffer_size * 12 * sizeof(u16);
    memcpy(buf, st->batch_slots[slot_idx].output_buffer, output_size);

    /* Mark slot as empty after read - allows reuse */
    st->batch_slots[slot_idx].status = 0;  /* EMPTY */
    st->batch_slots[slot_idx].sequence = 0;
    st->batch_ready_count--;

    /* Update read pointer */
    st->batch_read_slot = ((unsigned int)slot_idx + 1) % st->batch_num_slots;

    mutex_unlock(&st->lock);

    pt_debug("end: read from slot %d\n", slot_idx);
    return output_size;
}

static DEVICE_ATTR(batch_output_buffer, 0400,
                   qsim_show_batch_output_buffer,
                   NULL);

/* batch_ready_count - number of buffers ready to read */
static ssize_t qsim_show_batch_ready_count(struct device *dev,
                                           struct device_attribute *attr,
                                           char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int count;

    mutex_lock(&st->lock);
    count = st->batch_ready_count;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%u\n", count);
}

static DEVICE_ATTR(batch_ready_count, 0444,
                   qsim_show_batch_ready_count,
                   NULL);

/* batch_sequence - current sequence number (for tracking batch order) */
static ssize_t qsim_show_batch_sequence(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u64 seq;

    mutex_lock(&st->lock);
    seq = st->batch_sequence;
    mutex_unlock(&st->lock);

    return sysfs_emit(buf, "%llu\n", seq);
}

static DEVICE_ATTR(batch_sequence, 0444,
                   qsim_show_batch_sequence,
                   NULL);

/* trigger_process_scan - trigger processing in single-shot mode */
static ssize_t qsim_store_trigger_process_scan(struct device *dev,
                                               struct device_attribute *attr,
                                               const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    
    pt_debug("start: trigger_process_scan mode=%d\n", st->operating_mode);
    
    if (st->operating_mode != QSIM_OP_MODE_SINGLE) {
        pt_debug("end: trigger only allowed in SINGLE mode, current mode=%d\n", st->operating_mode);
        return -EINVAL;
    }
    
    /* Trigger processing of all channels */
    qsim_trigger_scan(indio_dev);
    
    pt_debug("end: trigger processed\n");
    return len;
}

static DEVICE_ATTR(trigger_process_scan, 0200,
                   NULL,
                   qsim_store_trigger_process_scan);

/* trigger_fire - invoke the registered trigger (buffered path) */
static ssize_t qsim_store_trigger_fire(struct device *dev,
                                       struct device_attribute *attr,
                                       const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);

    pt_debug("start\n");

    qsim_fire_trigger(indio_dev);

    pt_debug("end\n");
    return len;
}

static DEVICE_ATTR(trigger_fire, 0200, NULL, qsim_store_trigger_fire);

/* timer_period_ns - hrtimer trigger period */
static ssize_t qsim_show_timer_period(struct device *dev,
                                      struct device_attribute *attr,
                                      char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    ktime_t period;
    
    mutex_lock(&st->lock);
    period = st->timer_period;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%lld\n", ktime_to_ns(period));
}

static ssize_t qsim_store_timer_period(struct device *dev,
                                       struct device_attribute *attr,
                                       const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u64 ns;
    int ret;
    
    ret = kstrtou64(buf, 0, &ns);
    if (ret) {
        return ret;
    }
    
    if (ns == 0 || ns > 1000000000ULL) {
        return -EINVAL;
    }
    
    mutex_lock(&st->lock);
    st->timer_period = ns_to_ktime(ns);
    if (st->timer_running) {
        hrtimer_cancel(&st->timer);
        hrtimer_start(&st->timer, st->timer_period, HRTIMER_MODE_REL);
    }
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(timer_period_ns, 0644,
                   qsim_show_timer_period,
                   qsim_store_timer_period);

/* timer_enable - start/stop timer trigger */
static ssize_t qsim_show_timer_enable(struct device *dev,
                                      struct device_attribute *attr,
                                      char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool running;
    
    mutex_lock(&st->lock);
    running = st->timer_running;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%d\n", running ? 1 : 0);
}

static ssize_t qsim_store_timer_enable(struct device *dev,
                                       struct device_attribute *attr,
                                       const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    mutex_lock(&st->lock);
    if (v && !st->timer_running && st->timer_trigger) {
        st->timer_running = true;
        hrtimer_start(&st->timer, st->timer_period, HRTIMER_MODE_REL);
    } else if (!v && st->timer_running) {
        st->timer_running = false;
        hrtimer_cancel(&st->timer);
    }
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(timer_enable, 0644,
                   qsim_show_timer_enable,
                   qsim_store_timer_enable);

/* ext_trigger_enable - enable external trigger simulation */
static ssize_t qsim_show_ext_trigger_enable(struct device *dev,
                                            struct device_attribute *attr,
                                            char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool enabled;
    
    mutex_lock(&st->lock);
    enabled = st->ext_trigger_enabled;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%d\n", enabled ? 1 : 0);
}

static ssize_t qsim_store_ext_trigger_enable(struct device *dev,
                                             struct device_attribute *attr,
                                             const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret)
        return ret;
    
    mutex_lock(&st->lock);
    st->ext_trigger_enabled = (v != 0);
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(ext_trigger_enable, 0644,
                   qsim_show_ext_trigger_enable,
                   qsim_store_ext_trigger_enable);

/* ext_trigger_fire - manually fire external trigger */
static ssize_t qsim_store_ext_trigger_fire(struct device *dev,
                                           struct device_attribute *attr,
                                           const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    
    if (st->ext_trigger && st->ext_trigger_enabled) {
        st->ext_trigger_count++;
        iio_trigger_poll_nested(st->ext_trigger);
    }
    
    return len;
}

static DEVICE_ATTR(ext_trigger_fire, 0200, NULL, qsim_store_ext_trigger_fire);

/* buffer_overflow_count - read-only overflow counter */
static ssize_t qsim_show_buffer_overflow(struct device *dev,
                                         struct device_attribute *attr,
                                         char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u64 count;
    
    mutex_lock(&st->lock);
    count = st->buffer_overflow_count;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%llu\n", count);
}

static DEVICE_ATTR(buffer_overflow_count, 0444,
                   qsim_show_buffer_overflow,
                   NULL);

/* buffer_watermark - watermark threshold */
static ssize_t qsim_show_buffer_watermark(struct device *dev,
                                          struct device_attribute *attr,
                                          char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int wm;
    
    mutex_lock(&st->lock);
    wm = st->buffer_watermark;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", wm);
}

static ssize_t qsim_store_buffer_watermark(struct device *dev,
                                           struct device_attribute *attr,
                                           const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    if (v > st->buffer_len) {
        v = st->buffer_len;
    }
    
    mutex_lock(&st->lock);
    st->buffer_watermark = v;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(buffer_watermark, 0644,
                   qsim_show_buffer_watermark,
                   qsim_store_buffer_watermark);

/* buffer_watermark_hits - read-only watermark hit counter */
static ssize_t qsim_show_buffer_watermark_hits(struct device *dev,
                                               struct device_attribute *attr,
                                               char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u64 hits;
    
    mutex_lock(&st->lock);
    hits = st->buffer_watermark_hits;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%llu\n", hits);
}

static DEVICE_ATTR(buffer_watermark_hits, 0444,
                   qsim_show_buffer_watermark_hits,
                   NULL);

/* pattern_upload - upload predefined pattern data */
static ssize_t qsim_store_pattern_upload(struct device *dev,
                                         struct device_attribute *attr,
                                         const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int samples = st->pattern_length;
    u16 *new_pattern = NULL;
    size_t expected_bytes;
    
    if (samples == 0) {
        return -EINVAL;
    }
    
    expected_bytes = samples * QSIM_NUM_CHANNELS * sizeof(u16);
    if (len < expected_bytes) {
        return -EINVAL;
    }
    
    new_pattern = kmalloc(expected_bytes, GFP_KERNEL);
    if (!new_pattern) {
        return -ENOMEM;
    }
    
    memcpy(new_pattern, buf, expected_bytes);
    
    mutex_lock(&st->lock);
    if (st->pattern_table) {
        kfree(st->pattern_table);
    }

    st->pattern_table = new_pattern;
    st->pattern_pos = 0;
    mutex_unlock(&st->lock);
    
    return expected_bytes;
}

static DEVICE_ATTR(pattern_upload, 0200, NULL, qsim_store_pattern_upload);

/* pattern_length - set pattern length in samples */
static ssize_t qsim_show_pattern_length(struct device *dev,
                                        struct device_attribute *attr,
                                        char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int len;
    
    mutex_lock(&st->lock);
    len = st->pattern_length;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", len);
}

static ssize_t qsim_store_pattern_length(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    if (v > 100000) {
        return -EINVAL;
    }
    
    mutex_lock(&st->lock);
    if (st->pattern_table && st->pattern_length != v) {
        kfree(st->pattern_table);
        st->pattern_table = NULL;
    }
    st->pattern_length = v;
    st->pattern_pos = 0;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(pattern_length, 0644,
                   qsim_show_pattern_length,
                   qsim_store_pattern_length);

/* pattern_repeat - pattern repeat count */
static ssize_t qsim_show_pattern_repeat(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int repeat;
    
    mutex_lock(&st->lock);
    repeat = st->pattern_repeat;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", repeat);
}

static ssize_t qsim_store_pattern_repeat(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    mutex_lock(&st->lock);
    st->pattern_repeat = v;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(pattern_repeat, 0644,
                   qsim_show_pattern_repeat,
                   qsim_store_pattern_repeat);

/* quantum_decay_time_ns - quantum state decay time constant */
static ssize_t qsim_show_quantum_decay(struct device *dev,
                                      struct device_attribute *attr,
                                      char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int decay;
    
    mutex_lock(&st->lock);
    decay = st->quantum_decay_time_ns;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", decay);
}

static ssize_t qsim_store_quantum_decay(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    mutex_lock(&st->lock);
    st->quantum_decay_time_ns = v;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(quantum_decay_time_ns, 0644,
                   qsim_show_quantum_decay,
                   qsim_store_quantum_decay);

/* quantum_noise_level - quantum noise amplitude in LSBs */
static ssize_t qsim_show_quantum_noise(struct device *dev,
                                      struct device_attribute *attr,
                                      char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int noise;
    
    mutex_lock(&st->lock);
    noise = st->quantum_noise_level;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", noise);
}

static ssize_t qsim_store_quantum_noise(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    if (v > 4095) {
        v = 4095;
    }
    
    mutex_lock(&st->lock);
    st->quantum_noise_level = v;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(quantum_noise_level, 0644,
                   qsim_show_quantum_noise,
                   qsim_store_quantum_noise);

/* sync_start - request synchronized start on next trigger */
static ssize_t qsim_store_sync_start(struct device *dev,
                                    struct device_attribute *attr,
                                    const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    
    mutex_lock(&st->lock);
    st->sync_start_pending = true;
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(sync_start, 0200, NULL, qsim_store_sync_start);

/* capture_samples - set number of samples to capture (0 = unlimited) */
static ssize_t qsim_show_capture_samples(struct device *dev,
                                        struct device_attribute *attr,
                                        char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    
    mutex_lock(&st->lock);
    v = st->capture_samples;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", v);
}

static ssize_t qsim_store_capture_samples(struct device *dev,
                                         struct device_attribute *attr,
                                         const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;
    
    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        return ret;
    }
    
    mutex_lock(&st->lock);
    st->capture_samples = v;
    st->capture_count = 0;
    st->capture_active = (v > 0);
    mutex_unlock(&st->lock);
    
    return len;
}

static DEVICE_ATTR(capture_samples, 0644,
                   qsim_show_capture_samples,
                   qsim_store_capture_samples);

/* capture_count - read-only current capture count */
static ssize_t qsim_show_capture_count(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    
    mutex_lock(&st->lock);
    v = st->capture_count;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%u\n", v);
}

static DEVICE_ATTR(capture_count, 0444,
                   qsim_show_capture_count,
                   NULL);

/* capture_active - read-only capture status */
static ssize_t qsim_show_capture_active(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    bool active;
    
    mutex_lock(&st->lock);
    active = st->capture_active;
    mutex_unlock(&st->lock);
    
    return sysfs_emit(buf, "%d\n", active ? 1 : 0);
}

static DEVICE_ATTR(capture_active, 0444,
                   qsim_show_capture_active,
                   NULL);

/* timestamp - read the last timestamp from the most recent trigger */
static ssize_t qsim_show_timestamp(struct device *dev,
                                   struct device_attribute *attr,
                                   char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    u64 timestamp_ns;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    timestamp_ns = st->virtual_timestamp_ns;
    mutex_unlock(&st->lock);

    pt_debug("end: timestamp_ns=%llu\n", timestamp_ns);
    return sysfs_emit(buf, "%llu\n", timestamp_ns);
}

static DEVICE_ATTR(timestamp, 0444,
                   qsim_show_timestamp,
                   NULL);

/* driver_mode - operating mode: SINGLE, STREAM, or DMA */
static ssize_t qsim_show_driver_mode(struct device *dev,
                                     struct device_attribute *attr,
                                     char *buf)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int mode;

    pt_debug("start\n");

    mutex_lock(&st->lock);
    mode = (unsigned int)st->operating_mode;
    mutex_unlock(&st->lock);

    pt_debug("end: mode=%u\n", mode);
    return sysfs_emit(buf, "%u\n", mode);
}

static ssize_t qsim_store_driver_mode(struct device *dev,
                                      struct device_attribute *attr,
                                      const char *buf, size_t len)
{
    struct iio_dev *indio_dev = dev_to_iio_dev(dev);
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    unsigned int v;
    int ret;

    pt_debug("start\n");

    ret = kstrtouint(buf, 0, &v);
    if (ret) {
        pt_debug("end: invalid input\n");
        return ret;
    }

    if (v >= QSIM_OP_MODE_MAX) {
        pt_debug("end: out of range (0-%u)\n", QSIM_OP_MODE_MAX - 1);
        return -EINVAL;
    }

    mutex_lock(&st->lock);
    st->operating_mode = (enum qsim_operating_mode)v;
    mutex_unlock(&st->lock);

    pt_debug("end: mode=%u\n", v);
    return len;
}

static DEVICE_ATTR(driver_mode, 0644,
                   qsim_show_driver_mode,
                   qsim_store_driver_mode);

/* attribute group */
static struct attribute *qsim_attrs[] = {
    &dev_attr_loopback_delay_samples.attr,
    &dev_attr_loopback_gain_milli.attr,
    &dev_attr_loopback_noise_snr_db.attr,
    &dev_attr_loopback_distortion_ppm.attr,
    &dev_attr_sample_rate_hz.attr,
    &dev_attr_adc_sample_rate_hz.attr,
    &dev_attr_resample_mode.attr,
    &dev_attr_ramp_freq_hz.attr,
    &dev_attr_sine_freq_hz.attr,
    &dev_attr_adc_gain_milli.attr,
    &dev_attr_adc_offset_lsb.attr,
    &dev_attr_adc_noise_snr_db.attr,
    &dev_attr_adc_lsb_step.attr,
    &dev_attr_timestamp_mode.attr,
    &dev_attr_buffer_len_samples.attr,
    &dev_attr_batch_buffer_size.attr,
    &dev_attr_batch_num_slots.attr,
    &dev_attr_batch_input_buffer.attr,
    &dev_attr_batch_output_buffer.attr,
    &dev_attr_batch_ready_count.attr,
    &dev_attr_batch_sequence.attr,
    &dev_attr_driver_mode.attr,
    &dev_attr_clear_state.attr,
    &dev_attr_trigger_process_scan.attr,
    &dev_attr_trigger_fire.attr,
    &dev_attr_timestamp.attr,
    &dev_attr_timer_period_ns.attr,
    &dev_attr_timer_enable.attr,
    &dev_attr_ext_trigger_enable.attr,
    &dev_attr_ext_trigger_fire.attr,
    &dev_attr_buffer_overflow_count.attr,
    &dev_attr_buffer_watermark.attr,
    &dev_attr_buffer_watermark_hits.attr,
    &dev_attr_pattern_upload.attr,
    &dev_attr_pattern_length.attr,
    &dev_attr_pattern_repeat.attr,
    &dev_attr_quantum_decay_time_ns.attr,
    &dev_attr_quantum_noise_level.attr,
    &dev_attr_sync_start.attr,
    &dev_attr_capture_samples.attr,
    &dev_attr_capture_count.attr,
    &dev_attr_capture_active.attr,
    NULL,
};

const struct attribute_group qsim_attr_group = {
    .attrs = qsim_attrs,
};


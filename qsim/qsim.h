// SPDX-License-Identifier: GPL-2.0-only
/*
 * Quantum signal simulator (IIO dummy-like driver)
 *
 * Header file with common definitions, structures, and function declarations
 */

#ifndef QSIM_H
#define QSIM_H

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/random.h>
#include <linux/timekeeping.h>

#include <linux/iio/iio.h>
#include <linux/iio/sysfs.h>
#include <linux/iio/sw_device.h>
#include <linux/iio/buffer.h>
#include <linux/iio/kfifo_buf.h>
#include <linux/iio/trigger.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/hrtimer.h>
#include <linux/iio/events.h>

/* Debug macro - compile-time flag: define QSIM_DEBUG_ENABLE to enable */
#ifdef QSIM_DEBUG_ENABLE
#define pt_debug(fmt, ...) \
    do { \
        pr_info("qsim: %s():" fmt, __func__, ##__VA_ARGS__); \
    } while (0)
#else
#define pt_debug(fmt, ...) do { } while (0)
#endif

/* Constants */
#define QSIM_NUM_CHANNELS           4
#define QSIM_KFIFO_BUFFER_DEFAULT   (16 * 1024) /* samples */
#define QSIM_KFIFO_BUFFER_MAX       (1024 * 1024) /* samples */
#define QSIM_MAX_DELAY_SAMPLES   4096
#define QSIM_RESAMPLE_FP_BITS    24
#define QSIM_RESAMPLE_FP_ONE     (1U << QSIM_RESAMPLE_FP_BITS)
#define QSIM_GAIN_MILLI_DEFAULT  1000 /* 1.0x */
#define QSIM_GAIN_MILLI_MAX      2000 /* 2.0x */
#define QSIM_DEFAULT_BATCH_SLOTS 4  /* Default number of buffer slots for circular buffer */
#define QSIM_SNR_DB_MAX          96   /* arbitrary cap */
#define QSIM_ADC_GAIN_MILLI_DEFAULT  1000 /* 1.0x */
#define QSIM_ADC_GAIN_MILLI_MAX      2000 /* 2.0x */
#define QSIM_ADC_SNR_DB_MAX          96   /* arbitrary cap */
#define QSIM_SINE_TABLE_SIZE 16

/* Scan indices */
enum qsim_scan_index {
    QSIM_SCAN_DAC0 = 0,
    QSIM_SCAN_DAC1,
    QSIM_SCAN_DAC2,
    QSIM_SCAN_DAC3,

    QSIM_SCAN_LOOPBACK0,
    QSIM_SCAN_LOOPBACK1,
    QSIM_SCAN_LOOPBACK2,
    QSIM_SCAN_LOOPBACK3,

    QSIM_SCAN_ADC0,
    QSIM_SCAN_ADC1,
    QSIM_SCAN_ADC2,
    QSIM_SCAN_ADC3,

    QSIM_SCAN_TIMESTAMP,
};

enum qsim_buffer_backend {
    QSIM_BUF_NONE,
    QSIM_BUF_KFIFO,
    QSIM_BUF_DMA,
};

enum qsim_operating_mode {
    QSIM_OP_MODE_SINGLE,
    QSIM_OP_MODE_BUFFER,
    QSIM_OP_MODE_DMA,
    QSIM_OP_MODE_MAX,
};

enum qsim_timestamp_mode {
    QSIM_TS_MODE_VIRTUAL,
    QSIM_TS_MODE_REALTIME,
}

enum qsim_mode {
    QSIM_MODE_LOOPBACK,
    QSIM_MODE_RAMP,
    QSIM_MODE_SINE,
    QSIM_MODE_QUANTUM,
    QSIM_MODE_PATTERN,
    QSIM_MODE_QUANTUM_RESP,
    QSIM_MODE_MAX,
};

enum qsim_resample_mode {
    QSIM_RESAMPLE_HOLD = 0,
    QSIM_RESAMPLE_LINEAR = 1,
    QSIM_RESAMPLE_MAX,
};

/* Trigger types */
enum qsim_trigger_type {
    QSIM_TRIG_SOFTWARE,
    QSIM_TRIG_TIMER,
    QSIM_TRIG_EXTERNAL,
    QSIM_TRIG_MAX,
};

struct qsim_state {
    struct mutex lock;

    unsigned int sample_rate_hz;
    unsigned int adc_sample_rate_hz;
    unsigned int resolution_bits;
    unsigned int buffer_len;

    unsigned int mode[QSIM_NUM_CHANNELS];

    u32 sample_index;
    unsigned int ramp_freq_hz;
    unsigned int sine_freq_hz;

    unsigned int loopback_delay_samples;
    unsigned int loopback_gain_milli;
    unsigned int loopback_noise_snr_db;
    unsigned int loopback_distortion_ppm;

    u16 dac_raw[QSIM_NUM_CHANNELS];
    u16 dac_prev_raw[QSIM_NUM_CHANNELS];
    u16 loopback_raw[QSIM_NUM_CHANNELS];
    u16 loopback_prev[QSIM_NUM_CHANNELS];
    u16 adc_raw[QSIM_NUM_CHANNELS];

    u16 delay_buf[QSIM_NUM_CHANNELS][QSIM_MAX_DELAY_SAMPLES];
    unsigned int delay_pos[QSIM_NUM_CHANNELS];

    enum qsim_operating_mode operating_mode; 

    struct iio_buffer *buffer;
    struct iio_buffer *dac_buffer;
    bool adc_buffer_setup;
    bool dac_buffer_setup;
    struct iio_trigger *trigger;
    struct iio_trigger *timer_trigger;
    struct iio_trigger *ext_trigger;
    
    struct hrtimer timer;
    ktime_t timer_period;
    bool timer_running;
    
    bool ext_trigger_enabled;
    u64 ext_trigger_count;

    unsigned int adc_gain_milli;
    int          adc_offset_lsb;
    unsigned int adc_noise_snr_db;
    unsigned int adc_lsb_step;

    enum qsim_timestamp_mode timestamp_mode;
    u64 virtual_timestamp_ns;

    enum qsim_resample_mode resample_mode;
    u32 resample_step_fp;
    u32 resample_phase_fp[QSIM_NUM_CHANNELS];

    unsigned int batch_buffer_size;
    unsigned int batch_num_slots;
    unsigned int batch_write_slot;
    unsigned int batch_read_slot;
    unsigned int batch_ready_count;
    u64 batch_sequence;
    
    struct {
        u16 *input_buffer;
        u16 *output_buffer;
        u64 sequence;
        unsigned int status;
    } *batch_slots;

    struct iio_dev *adc_indio;
    struct iio_dev *dac_indio;
    
    u64 buffer_overflow_count;
    u64 buffer_watermark_hits;
    unsigned int buffer_watermark;
    
    bool sync_start_pending;
    u64 sync_trigger_sequence;
    bool sync_aligned;
    
    unsigned int capture_samples;
    unsigned int capture_count;
    bool capture_active;
    
    unsigned long active_scan_mask;
    unsigned long active_dac_scan_mask;
    
    u16 *pattern_table;
    unsigned int pattern_length;
    unsigned int pattern_repeat;
    unsigned int pattern_pos;
    
    unsigned int quantum_decay_time_ns;
    unsigned int quantum_noise_level;
    u16 quantum_state[QSIM_NUM_CHANNELS];
};

struct qsim_dev {
    struct qsim_state *state;
    bool is_adc;
};

static inline struct qsim_dev *qsim_dev_from_indio(struct iio_dev *indio_dev)
{
    return iio_priv(indio_dev);
}

static inline struct qsim_state *qsim_state_from_indio(struct iio_dev *indio_dev)
{
    return qsim_dev_from_indio(indio_dev)->state;
}

static inline bool qsim_is_adc(struct iio_dev *indio_dev)
{
    return qsim_dev_from_indio(indio_dev)->is_adc;
}

extern int backend;
extern const struct iio_chan_spec qsim_adc_channels[];
extern const unsigned int qsim_num_adc_channels;
extern const struct iio_chan_spec qsim_dac_channels[];
extern const unsigned int qsim_num_dac_channels;
extern const struct iio_chan_spec_ext_info qsim_adc_ext_info[];
extern const struct attribute_group qsim_attr_group;
extern const struct iio_info qsim_info;
extern const struct iio_trigger_ops qsim_trigger_ops;

void qsim_apply_dac(struct qsim_state *st, int ch, u16 input_value);
void qsim_apply_loopback(struct qsim_state *st, int ch, u16 sample);
void qsim_apply_default_adc(struct qsim_state *st, int ch);
void qsim_apply_adc(struct qsim_state *st, int ch);
void qsim_run_mode_ramp(struct qsim_state *st, int ch);
void qsim_run_mode_sine(struct qsim_state *st, int ch);
void qsim_run_mode_quantum(struct qsim_state *st, int ch);
void qsim_update_resample_step(struct qsim_state *st);
void qsim_push_sample(struct iio_dev *indio_dev, u16 *scan, u64 timestamp_ns);
int qsim_process_batch_buffer(struct qsim_state *st, unsigned int slot_idx);
int qsim_find_empty_slot(struct qsim_state *st);
int qsim_find_ready_slot(struct qsim_state *st);
void qsim_trigger_scan(struct iio_dev *indio_dev);
irqreturn_t qsim_trigger_handler(int irq, void *p);
irqreturn_t qsim_dac_trigger_handler(int irq, void *p);
int qsim_validate_trigger(struct iio_dev *indio_dev, struct iio_trigger *trig);
void qsim_fire_trigger(struct iio_dev *indio_dev);
enum hrtimer_restart qsim_timer_trigger_callback(struct hrtimer *timer);
void qsim_process_dac_buffer(struct qsim_state *st);
void qsim_run_mode_pattern(struct qsim_state *st, int ch);
void qsim_run_mode_quantum_response(struct qsim_state *st, int ch);
int qsim_update_scan_mode(struct iio_dev *indio_dev, const unsigned long *scan_mask);

#endif /* QSIM_H */


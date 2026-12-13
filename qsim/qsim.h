/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qsim - simulated DAC -> analog channel -> ADC signal chain, exposed
 * through the Linux Industrial I/O (IIO) subsystem.
 *
 * Shared definitions for all translation units of the driver.
 */

#ifndef QSIM_H
#define QSIM_H

#include <linux/hrtimer.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/random.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/timekeeping.h>
#include <linux/version.h>

#include <linux/iio/buffer.h>
#include <linux/iio/buffer_impl.h>
#include <linux/iio/iio.h>
#include <linux/iio/kfifo_buf.h>
#include <linux/iio/sw_device.h>
#include <linux/iio/sysfs.h>
#include <linux/iio/trigger.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/iio/triggered_buffer.h>

/*
 * Verbose tracing of every call. Compiled out unless the module is built
 * with QSIM_DEBUG=1, because the sample path runs from trigger handlers
 * at up to kHz rates and would otherwise flood the kernel log.
 */
#ifdef QSIM_DEBUG_ENABLE
#define qsim_dbg(fmt, ...) pr_debug("qsim: %s(): " fmt, __func__, ##__VA_ARGS__)
#else
#define qsim_dbg(fmt, ...) no_printk(fmt, ##__VA_ARGS__)
#endif

#define QSIM_NUM_CHANNELS		4
/* DAC mirror, loopback and ADC value for every channel. */
#define QSIM_SCAN_WORDS			(QSIM_NUM_CHANNELS * 3)

/* Default kfifo length in scans. The IIO core's own default is 2. */
#define QSIM_KFIFO_BUFFER_DEFAULT	(16 * 1024)
#define QSIM_MAX_DELAY_SAMPLES		4096
#define QSIM_RESAMPLE_FP_BITS		24
#define QSIM_RESAMPLE_FP_ONE		(1U << QSIM_RESAMPLE_FP_BITS)
#define QSIM_GAIN_MILLI_DEFAULT		1000	/* 1.0x */
#define QSIM_GAIN_MILLI_MAX		2000	/* 2.0x */
#define QSIM_SNR_DB_MAX			96
#define QSIM_DISTORTION_PPM_MAX		1000000
#define QSIM_RESOLUTION_BITS		12
#define QSIM_BATCH_SLOTS_DEFAULT	4
#define QSIM_BATCH_SLOTS_MAX		64
#define QSIM_BATCH_SIZE_DEFAULT		1000	/* samples per slot */
#define QSIM_BATCH_SIZE_MAX		(1024 * 1024)	/* samples per slot */
#define QSIM_PATTERN_MAX		100000	/* samples */
#define QSIM_QNOISE_MAX			4095
#define QSIM_TIMER_PERIOD_MIN_NS	10000	/* 100 kHz */
#define QSIM_TIMER_PERIOD_MAX_NS	1000000000ULL

/* Bytes per sample in the batch interface. */
#define QSIM_BATCH_IN_BYTES		(QSIM_NUM_CHANNELS * sizeof(u16))
#define QSIM_BATCH_OUT_BYTES		(QSIM_SCAN_WORDS * sizeof(u16))

/* Scan indices of the ADC-side IIO device. */
enum qsim_scan_index {
	QSIM_SCAN_DAC0 = 0,
	QSIM_SCAN_LOOPBACK0 = QSIM_SCAN_DAC0 + QSIM_NUM_CHANNELS,
	QSIM_SCAN_ADC0 = QSIM_SCAN_LOOPBACK0 + QSIM_NUM_CHANNELS,
	QSIM_SCAN_TIMESTAMP = QSIM_SCAN_ADC0 + QSIM_NUM_CHANNELS,
};

enum qsim_buffer_backend {
	QSIM_BUF_NONE = 0,
	QSIM_BUF_KFIFO = 1,
};

/*
 * How DAC writes advance the simulated signal chain.
 *
 * SINGLE: a write to out_voltageN_dac_raw only latches the DAC code; the
 *         chain is clocked by trigger_process_scan or by an IIO trigger.
 * STREAM: per-sample writes are rejected; data flows through the batch
 *         interface (batch_input / batch_output).
 * AUTO:   every DAC write immediately clocks the chain and pushes a scan.
 */
enum qsim_operating_mode {
	QSIM_OP_MODE_SINGLE = 0,
	QSIM_OP_MODE_STREAM = 1,
	QSIM_OP_MODE_AUTO = 2,
	QSIM_OP_MODE_MAX,
};

enum qsim_timestamp_mode {
	QSIM_TS_MODE_VIRTUAL = 0,	/* advances by exactly 1/fs per scan */
	QSIM_TS_MODE_REALTIME = 1,	/* ktime_get_ns() */
};

/* Per-channel signal source for the ADC output. */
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

enum qsim_slot_status {
	QSIM_SLOT_EMPTY = 0,
	QSIM_SLOT_FILLING,	/* partially written by userspace */
	QSIM_SLOT_READY,	/* processed, waiting to be read */
	QSIM_SLOT_DRAINING,	/* partially read by userspace */
};

struct qsim_batch_slot {
	u16 *input;		/* batch_size * QSIM_NUM_CHANNELS words */
	u16 *output;		/* batch_size * QSIM_SCAN_WORDS words */
	u64 sequence;
	enum qsim_slot_status status;
};

/*
 * One scan as pushed to the IIO buffer: 12 u16 values followed by an
 * 8-byte aligned timestamp. The IIO core writes the timestamp into the
 * last 8 bytes of the scan, so the buffer must have room for it.
 */
struct qsim_scan {
	u16 data[QSIM_SCAN_WORDS];
	s64 timestamp __aligned(8);
};

struct qsim_state {
	/* Protects every field below. */
	struct mutex lock;

	unsigned int sample_rate_hz;
	unsigned int adc_sample_rate_hz;
	unsigned int resolution_bits;

	unsigned int mode[QSIM_NUM_CHANNELS];

	u32 sample_index;
	unsigned int ramp_freq_hz;
	unsigned int sine_freq_hz;

	unsigned int loopback_delay_samples;
	unsigned int loopback_gain_milli;
	unsigned int loopback_noise_snr_db;
	unsigned int loopback_distortion_ppm;

	u16 dac_raw[QSIM_NUM_CHANNELS];
	u16 loopback_raw[QSIM_NUM_CHANNELS];
	u16 loopback_prev[QSIM_NUM_CHANNELS];
	u16 adc_raw[QSIM_NUM_CHANNELS];

	u16 delay_buf[QSIM_NUM_CHANNELS][QSIM_MAX_DELAY_SAMPLES];
	unsigned int delay_pos[QSIM_NUM_CHANNELS];

	unsigned int operating_mode;		/* enum qsim_operating_mode */

	/* IIO plumbing. */
	struct iio_dev *adc_indio;
	struct iio_dev *dac_indio;
	bool buffer_setup;
	struct iio_trigger *trigger;		/* software trigger */
	struct iio_trigger *timer_trigger;	/* periodic, hrtimer driven */
	struct iio_trigger *ext_trigger;	/* simulated external input */

	struct hrtimer timer;
	ktime_t timer_period;
	bool timer_running;

	bool ext_trigger_enabled;
	u64 ext_trigger_count;

	unsigned int adc_gain_milli;
	int adc_offset_lsb;
	unsigned int adc_noise_snr_db;
	unsigned int adc_lsb_step;

	unsigned int timestamp_mode;		/* enum qsim_timestamp_mode */
	u64 virtual_timestamp_ns;
	u64 last_timestamp_ns;

	unsigned int resample_mode;		/* enum qsim_resample_mode */
	u32 resample_step_fp;
	u32 resample_phase_fp[QSIM_NUM_CHANNELS];

	/* Batch (STREAM mode) interface. */
	struct qsim_batch_slot *batch_slots;
	unsigned int batch_buffer_size;
	unsigned int batch_num_slots;
	unsigned int batch_ready_count;
	u64 batch_sequence;
	int batch_fill_slot;	/* slot being written, or -1 */
	int batch_drain_slot;	/* slot being read, or -1 */

	u64 buffer_overflow_count;
	u64 buffer_watermark_hits;
	unsigned int buffer_watermark;
	u64 buffer_fill;		/* scans pushed since buffer enable */

	bool sync_start_pending;
	u64 sync_trigger_sequence;

	unsigned int capture_samples;
	unsigned int capture_count;
	bool capture_active;

	/* PATTERN mode: pattern_length * QSIM_NUM_CHANNELS words. */
	u16 *pattern_table;
	u16 *pattern_staging;
	unsigned int pattern_length;
	unsigned int pattern_repeat;
	unsigned int pattern_pos;

	/* QUANTUM_RESP mode: first-order response state, in LSB << 16. */
	unsigned int quantum_decay_time_ns;
	unsigned int quantum_noise_level;
	s64 quantum_state[QSIM_NUM_CHANNELS];
};

/* iio_priv() of both IIO devices: they share one qsim_state. */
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

static inline u32 qsim_max_code(const struct qsim_state *st)
{
	return (1U << st->resolution_bits) - 1U;
}

extern int backend;
extern const struct iio_chan_spec qsim_adc_channels[];
extern const unsigned int qsim_num_adc_channels;
extern const struct iio_chan_spec qsim_dac_channels[];
extern const unsigned int qsim_num_dac_channels;
extern const unsigned long qsim_scan_masks[];
extern const struct iio_chan_spec_ext_info qsim_adc_ext_info[];
extern const struct attribute_group qsim_attr_group;
extern const struct iio_info qsim_adc_info;
extern const struct iio_info qsim_dac_info;
extern const struct iio_trigger_ops qsim_trigger_ops;

/* signal.c: the simulated signal chain. Callers hold st->lock. */
void qsim_apply_dac(struct qsim_state *st, int ch, u16 input_value);
void qsim_apply_loopback(struct qsim_state *st, int ch, u16 sample);
void qsim_apply_adc(struct qsim_state *st, int ch);
void qsim_update_resample_step(struct qsim_state *st);
u64 qsim_sample_period_ns(const struct qsim_state *st);
void qsim_clock_chain_locked(struct qsim_state *st, struct qsim_scan *scan);

/* trigger.c */
void qsim_push_scan(struct qsim_state *st, struct qsim_scan *scan);
int qsim_trigger_scan(struct iio_dev *indio_dev);
void qsim_fire_trigger(struct iio_dev *indio_dev);
irqreturn_t qsim_trigger_handler(int irq, void *p);
enum hrtimer_restart qsim_timer_trigger_callback(struct hrtimer *timer);

/* attrs.c */
int qsim_batch_alloc_locked(struct qsim_state *st, unsigned int size,
			    unsigned int slots);
void qsim_batch_free_locked(struct qsim_state *st);
void qsim_batch_reset_locked(struct qsim_state *st);
int qsim_create_bin_attrs(struct iio_dev *indio_dev);
void qsim_remove_bin_attrs(struct iio_dev *indio_dev);

#endif /* QSIM_H */

// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim signal chain model.
 *
 *   DAC code --> [ clamp ] --> [ delay | gain | noise | distortion ] --> loopback
 *   loopback --> [ resample | gain | offset | noise | quantise ] --> ADC code
 *
 * Every function here runs with st->lock held. All arithmetic is integer
 * (milli-units, ppm and fixed point), as floating point is not available
 * in kernel context.
 */

#include <linux/fixp-arith.h>
#include <linux/math64.h>

#include "qsim.h"

/* Uniform noise in [-amp, +amp]. */
static int qsim_uniform_noise(u32 amp)
{
	if (!amp)
		return 0;
	return (int)(get_random_u32() % (2 * amp + 1)) - (int)amp;
}

/*
 * Map an SNR knob in dB to a uniform noise amplitude: every 6 dB halves
 * the amplitude, starting from full scale. 0 disables the noise source.
 */
static u32 qsim_noise_amp(const struct qsim_state *st, unsigned int snr_db)
{
	unsigned int shift;

	if (!snr_db)
		return 0;
	shift = min_t(unsigned int, snr_db, QSIM_SNR_DB_MAX) / 6;
	return shift < 16 ? qsim_max_code(st) >> shift : 0;
}

static int qsim_clamp_code(const struct qsim_state *st, int value)
{
	return clamp_t(int, value, 0, (int)qsim_max_code(st));
}

/* Scale by a gain in milli-units (1000 = 1.0x), rounding to nearest. */
static int qsim_apply_gain(int value, unsigned int gain_milli)
{
	s64 scaled = (s64)value * gain_milli;

	return (int)div_s64(scaled + (scaled >= 0 ? 500 : -500), 1000);
}

u64 qsim_sample_period_ns(const struct qsim_state *st)
{
	unsigned int fs = st->adc_sample_rate_hz ?: st->sample_rate_hz;

	return fs ? div_u64(NSEC_PER_SEC, fs) : 1000;
}

void qsim_update_resample_step(struct qsim_state *st)
{
	u64 step;

	if (!st->adc_sample_rate_hz || !st->sample_rate_hz) {
		st->resample_step_fp = QSIM_RESAMPLE_FP_ONE;
		return;
	}

	step = div_u64((u64)st->sample_rate_hz << QSIM_RESAMPLE_FP_BITS,
		       st->adc_sample_rate_hz);
	st->resample_step_fp = clamp_t(u64, step, 1, U32_MAX);
}

/* DAC: clamp the requested code to the converter's resolution. */
void qsim_apply_dac(struct qsim_state *st, int ch, u16 input_value)
{
	if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
		return;

	st->dac_raw[ch] = min_t(u32, input_value, qsim_max_code(st));
}

/* Analog channel between DAC and ADC: delay line, gain, noise, distortion. */
void qsim_apply_loopback(struct qsim_state *st, int ch, u16 sample)
{
	unsigned int delay, pos;
	u16 delayed;
	int value;

	if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
		return;

	delay = min_t(unsigned int, st->loopback_delay_samples,
		      QSIM_MAX_DELAY_SAMPLES - 1);
	pos = st->delay_pos[ch];

	/* Circular delay line: write at pos, read "delay" samples behind. */
	st->delay_buf[ch][pos] = sample;
	delayed = st->delay_buf[ch][(pos + QSIM_MAX_DELAY_SAMPLES - delay) %
				    QSIM_MAX_DELAY_SAMPLES];
	st->delay_pos[ch] = (pos + 1) % QSIM_MAX_DELAY_SAMPLES;

	value = qsim_apply_gain(delayed, st->loopback_gain_milli);
	value += qsim_uniform_noise(qsim_noise_amp(st, st->loopback_noise_snr_db));

	/* Second-order nonlinearity: v += ppm * v^2 / full_scale. */
	if (st->loopback_distortion_ppm) {
		s64 term = div_s64((s64)value * value, qsim_max_code(st));

		value += (int)div_s64(term * st->loopback_distortion_ppm, 1000000);
	}

	st->loopback_prev[ch] = st->loopback_raw[ch];
	st->loopback_raw[ch] = qsim_clamp_code(st, value);
}

/* ADC front end in LOOPBACK mode. */
static void qsim_apply_default_adc(struct qsim_state *st, int ch)
{
	unsigned int step = st->adc_lsb_step ?: 1;
	int value = st->loopback_raw[ch];

	/*
	 * Linear interpolation between the previous and current loopback
	 * sample, at the fractional position given by the DAC/ADC rate ratio.
	 * HOLD mode still tracks the phase so switching modes is seamless.
	 */
	if (st->resample_mode == QSIM_RESAMPLE_LINEAR) {
		int prev = st->loopback_prev[ch];

		value = prev + (int)(((s64)st->resample_phase_fp[ch] *
				      (value - prev)) >> QSIM_RESAMPLE_FP_BITS);
	}
	st->resample_phase_fp[ch] += st->resample_step_fp;
	while (st->resample_phase_fp[ch] >= QSIM_RESAMPLE_FP_ONE)
		st->resample_phase_fp[ch] -= QSIM_RESAMPLE_FP_ONE;

	value = qsim_apply_gain(value, st->adc_gain_milli);
	value += st->adc_offset_lsb;
	value += qsim_uniform_noise(qsim_noise_amp(st, st->adc_noise_snr_db));

	/* Quantise to a coarser step, rounding half away from zero. */
	if (step > 1) {
		int half = step / 2;

		value = (value >= 0 ? value + half : value - half) / (int)step * (int)step;
	}

	st->adc_raw[ch] = qsim_clamp_code(st, value);
}

/* RAMP: sawtooth from 0 to full scale at ramp_freq_hz. */
static void qsim_run_mode_ramp(struct qsim_state *st, int ch)
{
	u32 period, pos;

	if (!st->sample_rate_hz || !st->ramp_freq_hz)
		return;

	period = max(st->sample_rate_hz / st->ramp_freq_hz, 2U);
	pos = st->sample_index % period;
	st->adc_raw[ch] = div_u64((u64)pos * qsim_max_code(st), period - 1);
}

/* SINE: full-scale sine at sine_freq_hz, interpolated from the kernel's table. */
static void qsim_run_mode_sine(struct qsim_state *st, int ch)
{
	u32 period, pos, mdeg, deg;
	s32 v1, v2;
	s64 s;

	if (!st->sample_rate_hz || !st->sine_freq_hz)
		return;

	period = max(st->sample_rate_hz / st->sine_freq_hz, 2U);
	pos = st->sample_index % period;

	/*
	 * Not fixp_sin32_rad(): it divides by twopi / 360, which is zero for
	 * periods under 360 samples (a divide error in the kernel), and it
	 * BUG()s for periods over 2^18. Interpolate the 1-degree table here
	 * instead, in millidegrees, which works for any period.
	 */
	mdeg = div_u64((u64)pos * 360000, period);
	deg = mdeg / 1000;
	v1 = fixp_sin32(deg);
	v2 = fixp_sin32(deg + 1);
	s = v1 + div_s64((s64)(v2 - v1) * (mdeg % 1000), 1000);	/* [-0x7fffffff, 0x7fffffff] */
	/* div64_u64, not div_s64(): the divisor does not fit in 32 bits. */
	st->adc_raw[ch] = div64_u64((u64)(s + 0x7fffffffLL) * qsim_max_code(st),
				    2ULL * 0x7fffffff);
}

/* QUANTUM: loopback ADC result plus a small dither of -16..+15 LSB. */
static void qsim_run_mode_quantum(struct qsim_state *st, int ch)
{
	qsim_apply_default_adc(st, ch);
	st->adc_raw[ch] = qsim_clamp_code(st, st->adc_raw[ch] +
					  (int)(get_random_u32() & 0x1f) - 16);
}

/* PATTERN: play back an uploaded table, pattern_repeat extra times. */
static void qsim_run_mode_pattern(struct qsim_state *st, int ch)
{
	if (!st->pattern_table || !st->pattern_length) {
		st->adc_raw[ch] = 0;
		return;
	}

	if (st->pattern_pos >= st->pattern_length) {
		if (st->pattern_repeat > 0) {
			st->pattern_pos = 0;
			st->pattern_repeat--;
		} else {
			st->pattern_pos = st->pattern_length - 1;
		}
	}

	st->adc_raw[ch] = st->pattern_table[st->pattern_pos * QSIM_NUM_CHANNELS + ch];
}

/*
 * QUANTUM_RESP: a first-order response (like a readout resonator ringing
 * up) that follows the loopback ADC value with time constant
 * quantum_decay_time_ns, plus uniform readout noise of
 * +/- quantum_noise_level LSB. State is kept in LSB << 16.
 */
static void qsim_run_mode_quantum_response(struct qsim_state *st, int ch)
{
	u64 dt = qsim_sample_period_ns(st);
	u32 tau = st->quantum_decay_time_ns;
	s64 alpha, target;
	int value;

	qsim_apply_default_adc(st, ch);
	target = (s64)st->adc_raw[ch] << 16;

	/* alpha = dt / tau in 16.16 fixed point, saturated at 1.0. */
	alpha = (!tau || dt >= tau) ? 1 << 16 : div_u64(dt << 16, tau);
	st->quantum_state[ch] += ((target - st->quantum_state[ch]) * alpha) >> 16;

	value = (int)(st->quantum_state[ch] >> 16);
	value += qsim_uniform_noise(st->quantum_noise_level);
	st->adc_raw[ch] = qsim_clamp_code(st, value);
}

void qsim_apply_adc(struct qsim_state *st, int ch)
{
	if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
		return;

	switch (st->mode[ch]) {
	case QSIM_MODE_RAMP:
		qsim_run_mode_ramp(st, ch);
		break;
	case QSIM_MODE_SINE:
		qsim_run_mode_sine(st, ch);
		break;
	case QSIM_MODE_QUANTUM:
		qsim_run_mode_quantum(st, ch);
		break;
	case QSIM_MODE_PATTERN:
		qsim_run_mode_pattern(st, ch);
		break;
	case QSIM_MODE_QUANTUM_RESP:
		qsim_run_mode_quantum_response(st, ch);
		break;
	case QSIM_MODE_LOOPBACK:
	default:
		qsim_apply_default_adc(st, ch);
		break;
	}
}

/*
 * Advance the whole chain by one sample, using the currently latched DAC
 * codes, and fill @scan with the result. The timestamp is the virtual
 * sample clock or the real time, depending on timestamp_mode.
 */
void qsim_clock_chain_locked(struct qsim_state *st, struct qsim_scan *scan)
{
	int ch;

	for (ch = 0; ch < QSIM_NUM_CHANNELS; ch++) {
		qsim_apply_loopback(st, ch, st->dac_raw[ch]);
		qsim_apply_adc(st, ch);

		scan->data[QSIM_SCAN_DAC0 + ch] = st->dac_raw[ch];
		scan->data[QSIM_SCAN_LOOPBACK0 + ch] = st->loopback_raw[ch];
		scan->data[QSIM_SCAN_ADC0 + ch] = st->adc_raw[ch];
	}

	if (st->pattern_table && st->pattern_pos < st->pattern_length)
		st->pattern_pos++;
	st->sample_index++;

	if (st->timestamp_mode == QSIM_TS_MODE_VIRTUAL) {
		scan->timestamp = st->virtual_timestamp_ns;
		st->virtual_timestamp_ns += qsim_sample_period_ns(st);
	} else {
		scan->timestamp = ktime_get_ns();
	}
	st->last_timestamp_ns = scan->timestamp;
}

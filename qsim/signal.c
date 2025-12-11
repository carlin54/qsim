// SPDX-License-Identifier: GPL-2.0-only
/*
 * Signal processing functions for qsim
 */

#include "qsim.h"
#include <linux/math64.h>

void qsim_update_resample_step(struct qsim_state *st)
{
    u64 num, den;

    if (!st->adc_sample_rate_hz || !st->sample_rate_hz) {
        st->resample_step_fp = QSIM_RESAMPLE_FP_ONE;
        return;
    }

    num = (u64)st->sample_rate_hz * QSIM_RESAMPLE_FP_ONE;
    den = (u64)st->adc_sample_rate_hz;
    st->resample_step_fp = (u32)div64_u64(num, den);
    if (st->resample_step_fp == 0)
        st->resample_step_fp = 1; /* avoid zero step */
}

/*
 * Apply DAC processing to an input value.
 * This simulates DAC behavior: clamping to resolution, quantization, etc.
 * Must be called with st->lock held.
 */
void qsim_apply_dac(struct qsim_state *st, int ch, u16 input_value)
{
    u16 dac_output;

    pt_debug("start: ch=%d input=%u\n", ch, input_value);

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    /* Clamp to resolution */
    if (input_value >= (1U << st->resolution_bits))
        dac_output = (1U << st->resolution_bits) - 1;
    else
        dac_output = input_value;

    /* Store DAC output, track previous for interpolation */
    st->dac_prev_raw[ch] = st->dac_raw[ch];
    st->dac_raw[ch] = dac_output;

    pt_debug("end: ch=%d dac_output=%u\n", ch, dac_output);
}

/*
 * Apply per-channel delay, gain and noise to a newly written DAC sample
 * and update the corresponding loopback/ADC samples.
 *
 * This is called under st->lock from qsim_write_raw().
 */
void qsim_apply_loopback(struct qsim_state *st, int ch, u16 sample)
{
    u32 max_code;
    unsigned int delay_len;
    unsigned int pos;
    u16 delayed;
    int value;
    unsigned int gain_milli;
    unsigned int snr_db;
    u32 noise_amp = 0;

    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    max_code = (1U << st->resolution_bits) - 1U;

    /* Cap delay to buffer depth. */
    delay_len = st->loopback_delay_samples;
    if (delay_len > QSIM_MAX_DELAY_SAMPLES) {
        delay_len = QSIM_MAX_DELAY_SAMPLES;
    }

    pos = st->delay_pos[ch];
    st->loopback_prev[ch] = st->loopback_raw[ch];
    st->delay_buf[ch][pos] = sample;

    if (delay_len == 0) {
        delayed = sample;
    } else {
        unsigned int read_pos;

        /*
         * Simple circular buffer:
         *  write at pos, read "delay_len" samples behind.
         */
        read_pos = (pos + QSIM_MAX_DELAY_SAMPLES - delay_len) %
                   QSIM_MAX_DELAY_SAMPLES;
        delayed = st->delay_buf[ch][read_pos];
    }

    st->delay_pos[ch] = (pos + 1) % QSIM_MAX_DELAY_SAMPLES;

    /* Apply gain in milli (1000 = 1.0x). */
    gain_milli = st->loopback_gain_milli;
    if (gain_milli > QSIM_GAIN_MILLI_MAX)
        gain_milli = QSIM_GAIN_MILLI_MAX;
    if (gain_milli == 0)
        gain_milli = QSIM_GAIN_MILLI_DEFAULT;

    value = (int)delayed * (int)gain_milli;
    value = (value + 500) / 1000;

    /* Noise knob, same as before... */
    snr_db = st->loopback_noise_snr_db;
    if (snr_db > QSIM_SNR_DB_MAX)
        snr_db = QSIM_SNR_DB_MAX;

    if (snr_db > 0) {
        unsigned int shift = snr_db / 6;

        if (shift < 16)
            noise_amp = max_code >> shift;
        else
            noise_amp = 0;
    }

    if (noise_amp > 0) {
        u32 r = get_random_u32();
        int noise;

        noise = (int)(r % (2 * noise_amp + 1)) - (int)noise_amp;
        value += noise;
    }

    /* Optional simple nonlinearity: quadratic term scaled in ppm */
    if (st->loopback_distortion_ppm) {
        s64 term = (s64)value * (s64)value;
        term = div_s64(term, (s64)max_code ? (s64)max_code : 1);
        term = div_s64(term * (s64)st->loopback_distortion_ppm, 1000000LL);
        value += (int)term;
    }

    if (value < 0)
        value = 0;
    if (value > (int)max_code)
        value = (int)max_code;

    st->loopback_raw[ch] = (u16)value;

    pr_info("qsim: apply_loopback ch=%d delayed=%u value=%d loopback_raw=%u "
            "delay_len=%u gain_milli=%u snr_db=%u\n",
            ch, delayed, value, st->loopback_raw[ch],
            delay_len, gain_milli, snr_db);
    pt_debug("end\n");
}

/*
 * Default ADC processing (LOOPBACK mode):
 * Applies ADC gain, offset, noise, and quantization to loopback signal.
 */
void qsim_apply_default_adc(struct qsim_state *st, int ch)
{
    u32 max_code;
    int value;
    unsigned int gain_milli;
    unsigned int snr_db;
    unsigned int step;
    u32 noise_amp = 0;

    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    max_code = (1U << st->resolution_bits) - 1U;

    /* Start from loopback node with optional resampling/interp */
    value = st->loopback_raw[ch];
    if (st->resample_mode == QSIM_RESAMPLE_LINEAR) {
        int curr = st->loopback_raw[ch];
        int prev = st->loopback_prev[ch];
        int diff = curr - prev;
        int interp = prev + (int)(((s64)st->resample_phase_fp[ch] * diff) >> QSIM_RESAMPLE_FP_BITS);
        value = interp;
        /* Advance phase; wrap and update prev when reaching next sample */
        st->resample_phase_fp[ch] += st->resample_step_fp;
        if (st->resample_phase_fp[ch] >= QSIM_RESAMPLE_FP_ONE) {
            st->resample_phase_fp[ch] -= QSIM_RESAMPLE_FP_ONE;
            st->loopback_prev[ch] = st->loopback_raw[ch];
        }
    } else {
        /* HOLD mode: still advance phase to track position */
        st->resample_phase_fp[ch] += st->resample_step_fp;
        if (st->resample_phase_fp[ch] >= QSIM_RESAMPLE_FP_ONE)
            st->resample_phase_fp[ch] -= QSIM_RESAMPLE_FP_ONE;
    }

    /* ADC gain in milli (separate from loopback gain). */
    gain_milli = st->adc_gain_milli;
    if (gain_milli == 0)
        gain_milli = QSIM_ADC_GAIN_MILLI_DEFAULT;
    if (gain_milli > QSIM_ADC_GAIN_MILLI_MAX)
        gain_milli = QSIM_ADC_GAIN_MILLI_MAX;

    value = value * (int)gain_milli;
    value = (value + 500) / 1000;

    /* ADC offset in LSBs (signed). */
    value += st->adc_offset_lsb;

    /* Extra ADC noise knob (same rough mapping as loopback). */
    snr_db = st->adc_noise_snr_db;
    if (snr_db > QSIM_ADC_SNR_DB_MAX)
        snr_db = QSIM_ADC_SNR_DB_MAX;

    if (snr_db > 0) {
        unsigned int shift = snr_db / 6;

        if (shift < 16)
            noise_amp = max_code >> shift;
        else
            noise_amp = 0;
    }

    if (noise_amp > 0) {
        u32 r = get_random_u32();
        int noise;

        /* Uniform noise in [-noise_amp, +noise_amp]. */
        noise = (int)(r % (2 * noise_amp + 1)) - (int)noise_amp;
        value += noise;
    }

    /* Quantisation: step in LSBs (>=1). */
    step = st->adc_lsb_step;
    if (step == 0)
        step = 1;

    if (step > 1) {
        int half = (int)(step / 2);

        if (value >= 0)
            value = ((value + half) / (int)step) * (int)step;
        else
            value = ((value - half) / (int)step) * (int)step;
    }

    /* Clamp to ADC range. */
    if (value < 0)
        value = 0;
    if (value > (int)max_code)
        value = (int)max_code;

    st->adc_raw[ch] = (u16)value;

    pr_info("qsim: adc_update ch=%d loopback_raw=%u adc_raw=%u "
            "gain_milli=%u offset_lsb=%d snr_db=%u step=%u\n",
            ch, st->loopback_raw[ch], st->adc_raw[ch],
            gain_milli, st->adc_offset_lsb, snr_db, step);
    pt_debug("end\n");
}

/*
 * RAMP mode:
 *
 * Continuous-time ideal sawtooth:
 *    x_ramp(t) = code_min +
 *                (code_max - code_min) * frac(f_ramp * t)
 *
 * Discrete-time (n-th sample at fs):
 *    x_ramp[n] = code_min +
 *                (code_max - code_min) *
 *                frac(n * f_ramp / f_s)
 *
 * Here we implement it as:
 *  - period_samples = f_s / f_ramp   (integer)
 *  - pos = sample_index % period_samples
 *  - code = code_max * pos / (period_samples - 1)
 *
 * Note: All channels get the same ramp waveform (no phase offset).
 */
void qsim_run_mode_ramp(struct qsim_state *st, int ch)
{
    u32 fs = st->sample_rate_hz;
    u32 f = st->ramp_freq_hz;
    u32 period_samples;
    u32 pos;
    u32 max_code;
    u16 code;

    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    if (!fs || !f)
        return;

    period_samples = fs / f;
    if (period_samples < 2)
        period_samples = 2;

    pos = (u32)(st->sample_index % period_samples);

    max_code = (1U << st->resolution_bits) - 1U;
    code = (u16)((u64)pos * max_code / (period_samples - 1));

    st->adc_raw[ch] = code;
    pt_debug("end\n");
}

/*
 * SINE mode:
 *  - Use a small lookup table representing one sine period.
 *  - Map sample_index -> table index based on fs and sine_freq_hz.
 *  - All channels get the same sine waveform (no phase offset).
 */
static const u16 qsim_sine_table[QSIM_SINE_TABLE_SIZE] = {
    /* 12-bit approx sine: offset ~2048, amplitude ~1800 */
    2048, 2810, 3490, 3960,
    4095, 3960, 3490, 2810,
    2048, 1285,  605,  135,
       0,  135,  605, 1285,
};

void qsim_run_mode_sine(struct qsim_state *st, int ch)
{
    u32 fs = st->sample_rate_hz;
    u32 f = st->sine_freq_hz;
    u32 period_samples;
    u32 pos;
    u32 idx;
    u16 sample;
    u32 max_code;

    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    if (!fs || !f)
        return;

    period_samples = fs / f;
    if (period_samples < QSIM_SINE_TABLE_SIZE)
        period_samples = QSIM_SINE_TABLE_SIZE;

    pos = (u32)(st->sample_index % period_samples);

    idx = (u32)((u64)pos * QSIM_SINE_TABLE_SIZE / period_samples);
    if (idx >= QSIM_SINE_TABLE_SIZE)
        idx = QSIM_SINE_TABLE_SIZE - 1;

    sample = qsim_sine_table[idx];

    /* Adjust to resolution_bits if not 12. */
    if (st->resolution_bits > 12)
        sample <<= (st->resolution_bits - 12);
    else if (st->resolution_bits < 12)
        sample >>= (12 - st->resolution_bits);

    max_code = (1U << st->resolution_bits) - 1U;
    if (sample > max_code)
        sample = max_code;

    st->adc_raw[ch] = sample;
    pt_debug("end\n");
}

/*
 * QUANTUM mode:
 *  - Start from normal ADC output (loopback -> ADC),
 *  - then add small non-linear random dither.
 *  - Uses loopback_raw[] as the "physics" input.
 */
void qsim_run_mode_quantum(struct qsim_state *st, int ch)
{
    u32 max_code = (1U << st->resolution_bits) - 1U;
    int v;
    u32 r;

    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS) {
        return;
    }

    qsim_apply_default_adc(st, ch);

    r = get_random_u32();
    v = st->adc_raw[ch];

    v += (int)(r & 0x1F) - 16;

    if (v < 0) {
        v = 0;
    }

    if (v > (int)max_code) {
        v = (int)max_code;
    }

    st->adc_raw[ch] = (u16)v;
    pt_debug("end\n");
}


void qsim_apply_adc(struct qsim_state *st, int ch)
{
    pt_debug("start\n");

    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;

    switch (st->mode[ch]) {
    case QSIM_MODE_LOOPBACK:
        qsim_apply_default_adc(st, ch);
        break;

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

    default:
        qsim_apply_default_adc(st, ch);
        break;
    }
    pt_debug("end\n");
}

void qsim_run_mode_pattern(struct qsim_state *st, int ch)
{
    u16 sample;
    
    pt_debug("start\n");
    
    if (ch < 0 || ch >= QSIM_NUM_CHANNELS) {
        return;
    }
    
    if (!st->pattern_table || st->pattern_length == 0) {
        st->adc_raw[ch] = 0;
        pt_debug("end: no pattern\n");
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
    
    sample = st->pattern_table[st->pattern_pos * QSIM_NUM_CHANNELS + ch];
    st->adc_raw[ch] = sample;
    
    if (ch == QSIM_NUM_CHANNELS - 1) {
        st->pattern_pos++;
    }
    
    pt_debug("end\n");
}

void qsim_run_mode_quantum_response(struct qsim_state *st, int ch)
{
    u32 max_code = (1U << st->resolution_bits) - 1U;
    int value;
    u64 now_ns;
    u64 decay_factor;
    u32 r;
    
    pt_debug("start\n");
    
    if (ch < 0 || ch >= QSIM_NUM_CHANNELS)
        return;
    
    qsim_apply_default_adc(st, ch);
    value = st->adc_raw[ch];
    
    if (st->timestamp_mode == QSIM_TS_MODE_VIRTUAL) {
        u64 sample_period_ns;
        unsigned int fs = st->adc_sample_rate_hz ? st->adc_sample_rate_hz : st->sample_rate_hz;
        if (fs > 0) {
            sample_period_ns = 1000000000ULL / (u64)fs;
        } else {
            sample_period_ns = 1000ULL;
        }
        now_ns = st->virtual_timestamp_ns;
    } else {
        now_ns = ktime_get_ns();
    }
    
    if (st->quantum_decay_time_ns > 0) {
        s64 dt = (s64)(now_ns - st->virtual_timestamp_ns);
        if (dt > 0 && st->quantum_decay_time_ns > 0) {
            decay_factor = (u64)st->quantum_decay_time_ns - (u64)dt;
            if (decay_factor < st->quantum_decay_time_ns) {
                value = (int)((s64)st->quantum_state[ch] * (s64)decay_factor / (s64)st->quantum_decay_time_ns);
            } else {
                value = st->quantum_state[ch];
            }
        }
    }
    
    if (st->quantum_noise_level > 0) {
        int noise;
        r = get_random_u32();
        noise = (int)(r % (2 * st->quantum_noise_level + 1)) - (int)st->quantum_noise_level;
        value += noise;
    }
    
    value = (value + st->adc_raw[ch]) / 2;
    
    st->quantum_state[ch] = (u16)value;
    
    if (value < 0) {
        value = 0;
    }

    if (value > (int)max_code) {
        value = (int)max_code;
    }
    
    st->adc_raw[ch] = (u16)value;
    pt_debug("end\n");
}


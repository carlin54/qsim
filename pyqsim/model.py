"""Pure-Python reference model of the qsim signal chain.

It mirrors the integer arithmetic in ``qsim/signal.c`` exactly (C-style
truncating division, fixed-point resampling, clamping), so for every
deterministic configuration -- no noise sources, no SINE/QUANTUM modes --
the driver's output must match this model bit for bit. The VM test suite
checks exactly that on randomised configurations and inputs.

The model needs no kernel, which also makes it handy for prototyping a
configuration before running it on the driver.
"""

from __future__ import annotations

from dataclasses import dataclass, field

import numpy as np

NUM_CHANNELS = 4
MAX_DELAY = 4096
RESAMPLE_FP_BITS = 24
RESAMPLE_FP_ONE = 1 << RESAMPLE_FP_BITS
U32_MAX = (1 << 32) - 1


def _cdiv(a: int, b: int) -> int:
    """Integer division truncating toward zero, like C's ``/``."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


def _gain(value: int, gain_milli: int) -> int:
    scaled = value * gain_milli
    return _cdiv(scaled + (500 if scaled >= 0 else -500), 1000)


@dataclass
class ChainConfig:
    """The deterministic knobs of one qsim instance (sysfs names)."""

    resolution_bits: int = 12
    loopback_delay_samples: int = 0
    loopback_gain_milli: int = 1000
    loopback_distortion_ppm: int = 0
    adc_gain_milli: int = 1000
    adc_offset_lsb: int = 0
    adc_lsb_step: int = 1
    resample_mode: int = 0  # 0 = hold, 1 = linear
    sample_rate_hz: int = 1_000_000
    adc_sample_rate_hz: int = 0  # 0 = same as sample_rate_hz
    ramp_freq_hz: int = 1000
    modes: list[str] = field(default_factory=lambda: ["loopback"] * NUM_CHANNELS)

    @property
    def max_code(self) -> int:
        return (1 << self.resolution_bits) - 1

    @property
    def sample_period_ns(self) -> int:
        fs = self.adc_sample_rate_hz or self.sample_rate_hz
        return 1_000_000_000 // fs if fs else 1000

    @property
    def resample_step_fp(self) -> int:
        if not self.adc_sample_rate_hz or not self.sample_rate_hz:
            return RESAMPLE_FP_ONE
        step = (self.sample_rate_hz << RESAMPLE_FP_BITS) // self.adc_sample_rate_hz
        return min(max(step, 1), U32_MAX)


class ChainModel:
    """Stateful model: feed it DAC frames, get (DAC, loopback, ADC) scans back."""

    def __init__(self, config: ChainConfig | None = None) -> None:
        self.cfg = config or ChainConfig()
        self.reset()

    def reset(self) -> None:
        self.sample_index = 0
        self.virtual_ts = 0
        self.dac = [0] * NUM_CHANNELS
        self.loopback = [0] * NUM_CHANNELS
        self.loopback_prev = [0] * NUM_CHANNELS
        self.adc = [0] * NUM_CHANNELS
        self.delay_buf = [[0] * MAX_DELAY for _ in range(NUM_CHANNELS)]
        self.delay_pos = [0] * NUM_CHANNELS
        self.phase = [0] * NUM_CHANNELS

    def _clamp(self, v: int) -> int:
        return min(max(v, 0), self.cfg.max_code)

    def _loopback(self, ch: int, sample: int) -> None:
        cfg = self.cfg
        delay = min(cfg.loopback_delay_samples, MAX_DELAY - 1)
        pos = self.delay_pos[ch]
        self.delay_buf[ch][pos] = sample
        delayed = self.delay_buf[ch][(pos + MAX_DELAY - delay) % MAX_DELAY]
        self.delay_pos[ch] = (pos + 1) % MAX_DELAY

        value = _gain(delayed, cfg.loopback_gain_milli)
        if cfg.loopback_distortion_ppm:
            term = _cdiv(value * value, cfg.max_code)
            value += _cdiv(term * cfg.loopback_distortion_ppm, 1_000_000)

        self.loopback_prev[ch] = self.loopback[ch]
        self.loopback[ch] = self._clamp(value)

    def _adc_loopback(self, ch: int) -> None:
        cfg = self.cfg
        value = self.loopback[ch]
        if cfg.resample_mode == 1:
            prev = self.loopback_prev[ch]
            value = prev + ((self.phase[ch] * (value - prev)) >> RESAMPLE_FP_BITS)
        self.phase[ch] = (self.phase[ch] + cfg.resample_step_fp) & U32_MAX
        while self.phase[ch] >= RESAMPLE_FP_ONE:
            self.phase[ch] -= RESAMPLE_FP_ONE

        value = _gain(value, cfg.adc_gain_milli) + cfg.adc_offset_lsb
        step = cfg.adc_lsb_step or 1
        if step > 1:
            half = step // 2
            value = _cdiv(value + half if value >= 0 else value - half, step) * step
        self.adc[ch] = self._clamp(value)

    def _adc_ramp(self, ch: int) -> None:
        cfg = self.cfg
        if not cfg.sample_rate_hz or not cfg.ramp_freq_hz:
            return
        period = max(cfg.sample_rate_hz // cfg.ramp_freq_hz, 2)
        pos = self.sample_index % period
        self.adc[ch] = pos * cfg.max_code // (period - 1)

    def step(self, frame: list[int] | np.ndarray) -> tuple[list[int], int]:
        """Clock one sample. Returns the 12-value scan and its virtual timestamp."""
        for ch in range(NUM_CHANNELS):
            self.dac[ch] = min(int(frame[ch]), self.cfg.max_code)
        for ch in range(NUM_CHANNELS):
            self._loopback(ch, self.dac[ch])
            mode = self.cfg.modes[ch]
            if mode == "loopback":
                self._adc_loopback(ch)
            elif mode == "ramp":
                self._adc_ramp(ch)
            else:
                raise ValueError(f"mode {mode!r} is not deterministic; the model cannot predict it")
        self.sample_index += 1
        ts = self.virtual_ts
        self.virtual_ts += self.cfg.sample_period_ns
        return self.dac + self.loopback + self.adc, ts

    def run(self, frames: np.ndarray) -> np.ndarray:
        """Run (N, 4) DAC frames through the chain; returns (N, 12) uint16."""
        frames = np.asarray(frames)
        out = np.empty((len(frames), 3 * NUM_CHANNELS), dtype=np.uint16)
        for i, frame in enumerate(frames):
            out[i], _ = self.step(frame)
        return out

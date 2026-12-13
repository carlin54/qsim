"""Synthetic ADC sources: ramp, sine, quantum dither, pattern playback, first-order response."""

from __future__ import annotations

import numpy as np
import pytest

from pyqsim import Mode, QSim


def _clock(dev: QSim, n: int, channel: int = 0) -> list[int]:
    out = []
    for _ in range(n):
        dev.trigger_process_scan()
        out.append(int(dev.read_adc(channel)))
    return out


def test_ramp_is_a_sawtooth(transparent: QSim) -> None:
    transparent.set_sample_rate(10_000)
    transparent.set_ramp_freq(1000)  # period of 10 samples
    transparent.set_mode(Mode.RAMP, channel=0)
    samples = _clock(transparent, 20)
    one_period = [i * 4095 // 9 for i in range(10)]
    assert samples == one_period * 2


def test_sine_shape(transparent: QSim) -> None:
    transparent.set_sample_rate(64_000)
    transparent.set_sine_freq(1000)  # period of 64 samples
    transparent.set_mode(Mode.SINE, channel=1)
    samples = np.array(_clock(transparent, 128, channel=1))
    assert samples[0] == pytest.approx(2047, abs=2)
    assert samples.max() >= 4090 and samples.min() <= 5
    assert np.argmax(samples[:64]) == 16  # quarter period
    assert np.array_equal(samples[:64], samples[64:])  # periodic
    ideal = 2047.5 + 2047.5 * np.sin(2 * np.pi * np.arange(64) / 64)
    assert np.max(np.abs(samples[:64] - ideal)) <= 4


def test_quantum_dither(transparent: QSim) -> None:
    transparent.set_mode(Mode.QUANTUM, channel=0)
    transparent.write_dac(2000, channel=0)
    samples = _clock(transparent, 64)
    assert len(set(samples)) > 1
    assert all(1984 <= s <= 2015 for s in samples)


def test_pattern_playback_and_repeat(transparent: QSim) -> None:
    length, repeat = 10, 2
    table = np.array([[i * 100, i * 200, i * 300, i * 400] for i in range(length)])
    transparent.set_pattern_length(length)
    transparent.set_pattern_repeat(repeat)
    transparent.upload_pattern(table)
    transparent.set_mode(Mode.PATTERN)

    rows = []
    for _ in range(length * (repeat + 1) + 3):
        transparent.trigger_process_scan()
        rows.append(transparent.read_adc().tolist())

    expected = table.tolist() * (repeat + 1) + [table[-1].tolist()] * 3  # then holds
    assert rows == expected


def test_pattern_without_table_outputs_zero(transparent: QSim) -> None:
    transparent.set_mode(Mode.PATTERN, channel=0)
    transparent.write_dac(1234, channel=0)
    assert _clock(transparent, 3) == [0, 0, 0]


def test_large_pattern_upload(transparent: QSim) -> None:
    length = 50_000  # 400 KB: far beyond one sysfs page
    table = np.arange(length * 4).reshape(length, 4) % 4096
    transparent.set_pattern_length(length)
    transparent.upload_pattern(table)
    transparent.set_mode(Mode.PATTERN)
    for i in range(3):
        transparent.trigger_process_scan()
        assert transparent.read_adc().tolist() == table[i].tolist()


def test_quantum_response_time_constant(transparent: QSim) -> None:
    """A step on the DAC rises like 1 - exp(-t/tau) towards the new level."""
    transparent.set_sample_rate(1_000_000)  # 1 us per sample
    transparent.set_quantum_decay_time_ns(10_000)  # tau = 10 samples
    transparent.set_quantum_noise_level(0)
    transparent.set_mode(Mode.QUANTUM_RESP, channel=0)
    transparent.write_dac(4000, channel=0)
    samples = np.array(_clock(transparent, 60))

    assert np.all(np.diff(samples) >= 0), "step response must be monotonic"
    # Discrete first-order filter with alpha = dt/tau = 0.1.
    ideal = 4000 * (1 - 0.9 ** np.arange(1, 61))
    assert np.max(np.abs(samples - ideal)) <= 2
    assert samples[-1] >= 3990


def test_quantum_response_noise(transparent: QSim) -> None:
    transparent.set_quantum_decay_time_ns(0)  # follow the input immediately
    transparent.set_quantum_noise_level(50)
    transparent.set_mode(Mode.QUANTUM_RESP, channel=0)
    transparent.write_dac(2000, channel=0)
    samples = _clock(transparent, 64)
    assert len(set(samples)) > 1
    assert all(1950 <= s <= 2050 for s in samples)


@pytest.mark.parametrize(
    ("rate", "freq"),
    [(1000, 500), (64_000, 1000), (1_000_000, 1)],
    ids=["period-2", "period-64", "period-1M"],
)
def test_sine_any_period(transparent: QSim, rate: int, freq: int) -> None:
    """Periods under 360 samples used to divide by zero in the kernel, and
    periods over 2^18 hit a BUG_ON in fixp_sin32_rad()."""
    transparent.set_sample_rate(rate)
    transparent.set_sine_freq(freq)
    transparent.set_mode(Mode.SINE, channel=0)
    samples = _clock(transparent, 8)
    assert all(0 <= s <= 4095 for s in samples)

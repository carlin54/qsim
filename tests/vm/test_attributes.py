"""Every sysfs knob round-trips, and out-of-range writes behave as documented."""

from __future__ import annotations

import pytest

from pyqsim import DriverMode, Mode, QSim, QSimError

# (attribute, values that must read back unchanged)
ROUNDTRIP = [
    ("loopback_delay_samples", [0, 1, 8, 64, 4095]),
    ("loopback_gain_milli", [1, 500, 1000, 1500, 2000]),
    ("loopback_noise_snr_db", [0, 6, 48, 96]),
    ("loopback_distortion_ppm", [0, 1, 1000, 1_000_000]),
    ("sample_rate_hz", [1, 1000, 1_000_000, 100_000_000]),
    ("adc_sample_rate_hz", [0, 1, 48_000, 1_000_000]),
    ("resample_mode", [0, 1]),
    ("ramp_freq_hz", [0, 1, 100_000]),
    ("sine_freq_hz", [0, 1, 100_000]),
    ("timestamp_mode", [0, 1]),
    ("driver_mode", [0, 1, 2]),
    ("adc_gain_milli", [1, 1000, 2000]),
    ("adc_offset_lsb", [-4096, -50, 0, 50, 4096]),
    ("adc_noise_snr_db", [0, 12, 96]),
    ("adc_lsb_step", [1, 4, 256, 4096]),
    ("pattern_length", [0, 10, 100_000]),
    ("pattern_repeat", [0, 3]),
    ("quantum_decay_time_ns", [0, 1, 1_000_000]),
    ("quantum_noise_level", [0, 100, 4095]),
    ("capture_samples", [0, 10]),
    ("batch_buffer_size", [1, 1000, 100_000]),
    ("batch_num_slots", [1, 4, 64]),
    ("timer_period_ns", [10_000, 1_000_000, 1_000_000_000]),
]

# (attribute, written, expected read-back): values clamped into range
CLAMPED = [
    ("loopback_delay_samples", 100_000, 4095),
    ("loopback_gain_milli", 0, 1000),  # 0 means "default"
    ("loopback_gain_milli", 5000, 2000),
    ("loopback_noise_snr_db", 200, 96),
    ("loopback_distortion_ppm", 5_000_000, 1_000_000),
    ("adc_gain_milli", 0, 1000),
    ("adc_gain_milli", 9999, 2000),
    ("adc_lsb_step", 0, 1),
    ("adc_offset_lsb", 100_000, 4096),
    ("adc_offset_lsb", -100_000, -4096),
    ("quantum_noise_level", 10_000, 4095),
]

# (attribute, value): rejected with EINVAL
REJECTED = [
    ("sample_rate_hz", 0),
    ("resample_mode", 2),
    ("timestamp_mode", 2),
    ("driver_mode", 3),
    ("pattern_length", 100_001),
    ("batch_buffer_size", 0),
    ("batch_num_slots", 0),
    ("batch_num_slots", 65),
    ("timer_period_ns", 9_999),
    ("timer_period_ns", 1_000_000_001),
    ("loopback_gain_milli", "abc"),
]


@pytest.mark.parametrize(("attr", "values"), ROUNDTRIP, ids=[a for a, _ in ROUNDTRIP])
def test_roundtrip(dev: QSim, attr: str, values: list[int]) -> None:
    for value in values:
        dev._write(attr, value)
        assert int(dev._read(attr)) == value


@pytest.mark.parametrize(("attr", "written", "expected"), CLAMPED)
def test_clamped(dev: QSim, attr: str, written: int, expected: int) -> None:
    dev._write(attr, written)
    assert int(dev._read(attr)) == expected


@pytest.mark.parametrize(("attr", "value"), REJECTED)
def test_rejected(dev: QSim, attr: str, value: object) -> None:
    before = dev._read(attr)
    with pytest.raises(QSimError):
        dev._write(attr, value)
    assert dev._read(attr) == before


def test_iio_sampling_frequency(dev: QSim) -> None:
    for hz in (1, 10_000, 1_000_000):
        dev.set_sample_rate(hz)
        assert dev.get_sample_rate() == hz
        assert int(dev._read("sample_rate_hz")) == hz


def test_mode_per_channel(dev: QSim) -> None:
    modes = [Mode.LOOPBACK, Mode.RAMP, Mode.SINE, Mode.QUANTUM]
    for ch, mode in enumerate(modes):
        dev.set_mode(mode, channel=ch)
    assert [dev.get_mode(ch) for ch in range(4)] == modes

    dev.set_mode(Mode.PATTERN)
    assert all(dev.get_mode(ch) is Mode.PATTERN for ch in range(4))

    available = dev._read("in_voltage0_adc_mode_available").split()
    assert available == [m.value for m in Mode]

    with pytest.raises(QSimError):
        dev._write("in_voltage0_adc_mode", "bogus")


def test_defaults(dev: QSim) -> None:
    assert dev.get_driver_mode() is DriverMode.SINGLE
    assert dev.get_loopback_gain_milli() == 1000
    assert dev.get_adc_gain_milli() == 1000
    assert dev.get_adc_lsb_step() == 1
    assert dev.get_sample_rate() == 1_000_000
    assert dev.get_batch_buffer_size() == 1000
    assert dev.get_batch_num_slots() == 4
    assert all(dev.get_mode(ch) is Mode.LOOPBACK for ch in range(4))


def test_status_attributes_are_read_only(dev: QSim) -> None:
    for attr in (
        "batch_ready_count",
        "batch_sequence",
        "timestamp",
        "sample_index",
        "buffer_overflow_count",
        "ext_trigger_count",
        "capture_count",
        "capture_active",
    ):
        int(dev._read(attr))
        with pytest.raises(QSimError):
            dev._write(attr, 1)


def test_dac_rejects_negative(dev: QSim) -> None:
    with pytest.raises(QSimError):
        dev.write_dac(-1, channel=0)

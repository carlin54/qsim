"""The DAC -> loopback -> ADC chain, checked against the reference model."""

from __future__ import annotations

import numpy as np
import pytest

from pyqsim import DriverMode, Mode, QSim, QSimError
from pyqsim.model import ChainConfig, ChainModel


def _apply(dev: QSim, cfg: ChainConfig) -> None:
    """Configure the driver with the same knobs as a model config."""
    dev.set_sample_rate(cfg.sample_rate_hz)
    dev.set_adc_sample_rate(cfg.adc_sample_rate_hz)
    dev.set_loopback_delay(cfg.loopback_delay_samples)
    dev.set_loopback_gain_milli(cfg.loopback_gain_milli)
    dev.set_loopback_noise_snr_db(0)
    dev.set_loopback_distortion_ppm(cfg.loopback_distortion_ppm)
    dev.set_adc_gain_milli(cfg.adc_gain_milli)
    dev.set_adc_offset_lsb(cfg.adc_offset_lsb)
    dev.set_adc_noise_snr_db(0)
    dev.set_adc_lsb_step(cfg.adc_lsb_step)
    dev.set_resample_mode(cfg.resample_mode)
    dev.set_ramp_freq(cfg.ramp_freq_hz)
    for ch, mode in enumerate(cfg.modes):
        dev.set_mode(Mode(mode), channel=ch)


def test_adc_tracks_dac(transparent: QSim) -> None:
    vectors = [[0, 0, 0, 0], [1, 100, 1000, 4095], [123, 456, 789, 2048], [4095, 2048, 1024, 512]]
    for codes in vectors:
        transparent.write_dac(codes)
        transparent.trigger_process_scan()
        assert transparent.read_dac().tolist() == codes
        assert transparent.read_loopback().tolist() == codes
        assert transparent.read_adc().tolist() == codes


def test_single_mode_write_only_latches(transparent: QSim) -> None:
    transparent.write_dac(1234, channel=0)
    assert transparent.read_dac(0) == 1234
    assert transparent.read_adc(0) == 0  # not clocked yet
    transparent.trigger_process_scan()
    assert transparent.read_adc(0) == 1234


def test_auto_mode_clocks_on_every_write(transparent: QSim) -> None:
    transparent.set_driver_mode(DriverMode.AUTO)
    transparent.write_dac(777, channel=2)
    assert transparent.read_adc(2) == 777
    assert transparent.get_sample_index() == 1


def test_stream_mode_rejects_single_writes(transparent: QSim) -> None:
    transparent.set_driver_mode(DriverMode.STREAM)
    with pytest.raises(QSimError):
        transparent.write_dac(1, channel=0)
    with pytest.raises(QSimError):
        transparent.trigger_process_scan()


def test_dac_clamps_to_resolution(transparent: QSim) -> None:
    transparent.write_dac(60000, channel=1)
    transparent.trigger_process_scan()
    assert transparent.read_dac(1) == 4095
    assert transparent.read_adc(1) == 4095


def test_loopback_delay(transparent: QSim) -> None:
    transparent.set_loopback_delay(2)
    inputs = [[10, 20, 30, 40], [50, 60, 70, 80], [90, 100, 110, 120], [130, 140, 150, 160]]
    for i, codes in enumerate(inputs):
        transparent.write_dac(codes)
        transparent.trigger_process_scan()
        expected = inputs[i - 2] if i >= 2 else [0, 0, 0, 0]
        assert transparent.read_adc().tolist() == expected


@pytest.mark.parametrize("gain", [500, 1000, 1500, 2000])
def test_loopback_gain(transparent: QSim, gain: int) -> None:
    transparent.set_loopback_gain_milli(gain)
    codes = [500, 1000, 2000, 3000]
    transparent.write_dac(codes)
    transparent.trigger_process_scan()
    expected = [min(4095, (c * gain + 500) // 1000) for c in codes]
    assert transparent.read_loopback().tolist() == expected
    assert transparent.read_adc().tolist() == expected


def test_adc_gain_offset_and_step(transparent: QSim) -> None:
    transparent.set_adc_gain_milli(1500)
    transparent.write_dac(1000, channel=0)
    transparent.trigger_process_scan()
    assert transparent.read_adc(0) == 1500
    assert transparent.read_loopback(0) == 1000  # gain is applied after the loopback tap

    transparent.set_adc_gain_milli(1000)
    for offset, expected in [(50, 1050), (-50, 950), (-5000, 0), (5000, 4095)]:
        transparent.set_adc_offset_lsb(offset)
        transparent.trigger_process_scan()
        assert transparent.read_adc(0) == expected

    transparent.set_adc_offset_lsb(0)
    transparent.set_adc_lsb_step(4)
    transparent.write_dac(1001, channel=0)
    transparent.trigger_process_scan()
    assert transparent.read_adc(0) == 1000


@pytest.mark.parametrize("which", ["loopback", "adc"])
def test_noise_sources(transparent: QSim, which: str) -> None:
    getattr(transparent, f"set_{which}_noise_snr_db")(24)  # +/- 4095 >> 4 = 255 LSB
    samples = []
    for _ in range(32):
        transparent.write_dac(2000, channel=0)
        transparent.trigger_process_scan()
        samples.append(transparent.read_adc(0))
    assert len(set(samples)) > 1, "noise enabled but output constant"
    assert all(abs(s - 2000) <= 256 for s in samples)


def test_timestamps_are_virtual_sample_clock(transparent: QSim) -> None:
    transparent.set_sample_rate(10_000)
    stamps = []
    for _ in range(5):
        transparent.trigger_process_scan()
        stamps.append(transparent.read_timestamp())
    assert stamps == [i * 100_000 for i in range(5)]


def test_clear_state(transparent: QSim) -> None:
    transparent.set_loopback_delay(3)
    for _ in range(5):
        transparent.write_dac(999, channel=0)
        transparent.trigger_process_scan()
    transparent.clear_state()
    assert transparent.get_sample_index() == 0
    assert transparent.read_timestamp() == 0
    assert transparent.read_adc().tolist() == [0, 0, 0, 0]
    # The delay line was flushed too: three zero samples come out first.
    transparent.write_dac(500, channel=0)
    transparent.trigger_process_scan()
    assert transparent.read_adc(0) == 0


RANDOM_CONFIGS = [
    ChainConfig(),
    ChainConfig(loopback_delay_samples=7, loopback_gain_milli=1250),
    ChainConfig(loopback_gain_milli=731, adc_gain_milli=1999, adc_offset_lsb=-37),
    ChainConfig(loopback_distortion_ppm=250_000, adc_lsb_step=16),
    ChainConfig(adc_sample_rate_hz=300_000, resample_mode=1, loopback_delay_samples=1),
    ChainConfig(adc_sample_rate_hz=3_000_000, resample_mode=1, adc_offset_lsb=11),
    ChainConfig(
        modes=["loopback", "ramp", "loopback", "ramp"],
        sample_rate_hz=48_000,
        ramp_freq_hz=1000,
        loopback_delay_samples=4095,
    ),
]


@pytest.mark.parametrize(
    "cfg",
    RANDOM_CONFIGS,
    ids=lambda c: (
        f"delay{c.loopback_delay_samples}"
        f"-g{c.loopback_gain_milli}-d{c.loopback_distortion_ppm}"
        f"-rs{c.resample_mode}"
    ),
)
@pytest.mark.parametrize("path", ["single", "batch"])
def test_bit_exact_against_model(dev: QSim, cfg: ChainConfig, path: str) -> None:
    """Driver output equals the Python model for every sample, on both data paths."""
    rng = np.random.default_rng(1234)
    n = 64 if path == "single" else 5000
    frames = rng.integers(0, 4096, size=(n, 4))

    _apply(dev, cfg)
    if path == "single":
        got = dev.process_samples(frames)
    else:
        dev.set_batch_buffer_size(1024)
        got = dev.process_block(frames)

    expected = ChainModel(cfg).run(frames)
    mismatch = np.argwhere(got != expected)
    assert mismatch.size == 0, (
        f"first mismatch at sample {mismatch[0][0]}, column {mismatch[0][1]}: "
        f"driver={got[mismatch[0][0]].tolist()} model={expected[mismatch[0][0]].tolist()}"
    )

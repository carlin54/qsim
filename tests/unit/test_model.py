"""Host-only tests of the reference model (no kernel module needed)."""

from __future__ import annotations

import numpy as np
import pytest

from pyqsim.model import ChainConfig, ChainModel, _cdiv


@pytest.mark.parametrize(("a", "b", "q"), [(7, 2, 3), (-7, 2, -3), (7, -2, -3), (-7, -2, 3), (0, 5, 0)])
def test_c_division_truncates_toward_zero(a: int, b: int, q: int) -> None:
    assert _cdiv(a, b) == q


def test_transparent_chain_is_identity() -> None:
    frames = np.random.default_rng(0).integers(0, 4096, size=(100, 4))
    out = ChainModel().run(frames)
    assert np.array_equal(out[:, 0:4], frames)
    assert np.array_equal(out[:, 4:8], frames)
    assert np.array_equal(out[:, 8:12], frames)


def test_dac_clamps() -> None:
    out = ChainModel().run([[5000, 4095, 0, 65535]])
    assert out[0, :4].tolist() == [4095, 4095, 0, 4095]


def test_delay_line() -> None:
    model = ChainModel(ChainConfig(loopback_delay_samples=3))
    out = model.run([[i, 0, 0, 0] for i in range(1, 8)])
    assert out[:, 8].tolist() == [0, 0, 0, 1, 2, 3, 4]


def test_gain_rounds_half_up() -> None:
    model = ChainModel(ChainConfig(loopback_gain_milli=1500))
    # 3 * 1.5 = 4.5 -> 5, 1 * 1.5 = 1.5 -> 2, 2730 * 1.5 = 4095
    assert model.run([[3, 1, 2730, 4000]])[0, 4:8].tolist() == [5, 2, 4095, 4095]


def test_offset_and_quantisation() -> None:
    model = ChainModel(ChainConfig(adc_offset_lsb=-10, adc_lsb_step=8))
    # 100 - 10 = 90 -> nearest multiple of 8 (ties away from zero) = 88
    assert model.run([[100, 5, 4095, 13]])[0, 8:].tolist() == [88, 0, 4088, 0]


def test_distortion_is_expansive() -> None:
    model = ChainModel(ChainConfig(loopback_distortion_ppm=100_000))
    out = model.run([[1000, 2000, 3000, 0]])[0, 4:8]
    # v + 0.1 * v^2 / 4095
    assert out.tolist() == [1000 + 24, 2000 + 97, 3000 + 219, 0]


def test_linear_resampling_interpolates() -> None:
    # ADC at twice the DAC rate: step = 0.5, so every other output is a midpoint.
    cfg = ChainConfig(sample_rate_hz=1000, adc_sample_rate_hz=2000, resample_mode=1)
    out = ChainModel(cfg).run([[0, 0, 0, 0], [1000, 0, 0, 0], [2000, 0, 0, 0]])
    assert out[:, 8].tolist() == [0, 500, 1000]


def test_ramp_mode() -> None:
    cfg = ChainConfig(sample_rate_hz=10_000, ramp_freq_hz=1000, modes=["ramp"] * 4)
    out = ChainModel(cfg).run(np.zeros((12, 4), dtype=int))
    assert out[:, 8].tolist() == [i * 4095 // 9 for i in range(10)] + [0, 455]


def test_virtual_timestamps() -> None:
    model = ChainModel(ChainConfig(sample_rate_hz=48_000))
    stamps = [model.step([0, 0, 0, 0])[1] for _ in range(3)]
    assert stamps == [0, 20833, 41666]


def test_nondeterministic_modes_are_refused() -> None:
    with pytest.raises(ValueError):
        ChainModel(ChainConfig(modes=["sine"] * 4)).step([0, 0, 0, 0])

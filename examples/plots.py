"""Generate the README figures from the real qsim driver.

Every curve in these plots is data read back from the kernel module, not
from the Python model. Run it inside the test VM:

    make plots            # boots the VM, writes docs/img/*.png

It needs matplotlib (pip install -e '.[examples]').
"""

from __future__ import annotations

import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

import pyqsim  # noqa: E402
from pyqsim import Backend, Mode, QSim  # noqa: E402

OUT = ROOT / "docs" / "img"
FULL_SCALE = 4095

plt.rcParams.update(
    {
        "figure.dpi": 110,
        "savefig.dpi": 160,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.grid": True,
        "grid.alpha": 0.25,
        "font.size": 10,
    }
)


def sine(n: int, cycles: float, amplitude: float = 1500, mid: float = 2048) -> np.ndarray:
    t = np.arange(n)
    return np.round(mid + amplitude * np.sin(2 * np.pi * cycles * t / n)).astype(np.uint16)


def save(fig: plt.Figure, name: str) -> None:
    fig.tight_layout()
    fig.savefig(OUT / name, bbox_inches="tight")
    plt.close(fig)
    print(f"wrote docs/img/{name}")


def signal_chain(dev: QSim) -> None:
    """One waveform at each tap of the chain: DAC, loopback, ADC."""
    dev.configure_transparent()
    dev.set_loopback_delay(12)
    dev.set_loopback_gain_milli(800)
    dev.set_loopback_distortion_ppm(150_000)
    dev.set_loopback_noise_snr_db(48)
    dev.set_adc_offset_lsb(120)
    dev.set_adc_lsb_step(64)
    dev.clear_state()

    n = 200
    out = dev.process_block(sine(n, 2))
    t = np.arange(n)
    fig, ax = plt.subplots(figsize=(8, 3.6))
    ax.plot(t, out[:, 0], label="DAC code written", lw=2)
    ax.plot(t, out[:, 4], label="loopback (delay, gain, distortion, noise)", lw=1.2)
    ax.step(t, out[:, 8], where="post", label="ADC code read (offset, 64-LSB quantiser)", lw=1.2)
    ax.set(
        xlabel="sample",
        ylabel="code (12-bit)",
        ylim=(0, FULL_SCALE),
        title="One block through the simulated signal chain (channel 0)",
    )
    ax.legend(loc="lower left", fontsize=8, frameon=False)
    save(fig, "signal_chain.png")


def gain_sweep(dev: QSim) -> None:
    """ADC transfer curve for several loopback gains: clipping at full scale."""
    dev.configure_transparent()
    ramp = np.linspace(0, FULL_SCALE, 256).astype(np.uint16)
    fig, ax = plt.subplots(figsize=(5, 4))
    for gain in (500, 1000, 1500, 2000):
        dev.set_loopback_gain_milli(gain)
        dev.clear_state()
        out = dev.process_block(ramp)
        ax.plot(ramp, out[:, 8], label=f"gain {gain / 1000:.1f}x")
    ax.set(
        xlabel="DAC code",
        ylabel="ADC code",
        title="Loopback gain and clipping",
        xlim=(0, FULL_SCALE),
        ylim=(0, FULL_SCALE + 100),
    )
    ax.legend(fontsize=8, frameon=False)
    save(fig, "gain_sweep.png")


def sources(dev: QSim) -> None:
    """The per-channel ADC sources: loopback, ramp, sine, first-order response."""
    dev.configure_transparent()
    dev.set_sample_rate(100_000)
    dev.set_ramp_freq(500)
    dev.set_sine_freq(1000)
    dev.set_quantum_decay_time_ns(150_000)
    dev.set_quantum_noise_level(0)
    dev.set_mode(Mode.LOOPBACK, channel=0)
    dev.set_mode(Mode.RAMP, channel=1)
    dev.set_mode(Mode.SINE, channel=2)
    dev.set_mode(Mode.QUANTUM_RESP, channel=3)
    dev.clear_state()

    n = 400
    square = np.where((np.arange(n) // 100) % 2, 3500, 500).astype(np.uint16)
    out = dev.process_block(square)
    t_us = np.arange(n) * 10
    names = ["loopback", "ramp (500 Hz)", "sine (1 kHz)", "first-order response to the DAC"]
    fig, axes = plt.subplots(4, 1, figsize=(8, 6), sharex=True)
    for ch, (ax, name) in enumerate(zip(axes, names, strict=True)):
        ax.plot(t_us, out[:, 8 + ch], lw=1.3, color=f"C{ch}")
        ax.set_ylim(0, FULL_SCALE)
        ax.set_ylabel(f"ch{ch}")
        ax.set_title(name, fontsize=9, loc="left")
    axes[-1].set_xlabel("time (µs) at 100 kS/s")
    fig.suptitle("ADC sources, one per channel, same DAC square wave input")
    save(fig, "sources.png")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    with pyqsim.session(backend=Backend.NONE) as dev:
        dev.set_batch_buffer_size(100)
        signal_chain(dev)
        gain_sweep(dev)
        sources(dev)


if __name__ == "__main__":
    main()

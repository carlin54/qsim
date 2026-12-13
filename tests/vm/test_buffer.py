"""Buffered capture through /dev/iio:deviceN, driven by qsim's three triggers."""

from __future__ import annotations

import time

import numpy as np
import pytest

from pyqsim import DriverMode, QSim, QSimError


@pytest.fixture
def capture(kfifo_dev: QSim):
    """kfifo_dev, transparent, with the buffer running on the software trigger."""
    kfifo_dev.set_driver_mode(DriverMode.SINGLE)
    kfifo_dev.configure_transparent()
    kfifo_dev.set_current_trigger("qsim0-trigger")
    kfifo_dev.enable_buffer()
    yield kfifo_dev
    kfifo_dev.disable_buffer()


def test_triggers_are_registered(kfifo_dev: QSim) -> None:
    assert kfifo_dev.get_current_trigger() == "qsim0-trigger"  # default
    for name in ("qsim0-timer", "qsim0-ext", "qsim0-trigger"):
        kfifo_dev.set_current_trigger(name)
        assert kfifo_dev.get_current_trigger() == name


def test_unknown_trigger_detaches(kfifo_dev: QSim) -> None:
    # The IIO core treats a name it does not know as "no trigger".
    kfifo_dev.set_current_trigger("not-a-trigger")
    assert kfifo_dev.get_current_trigger() == ""


def test_default_buffer_length(kfifo_dev: QSim) -> None:
    # The IIO default of 2 scans silently dropped bursts; qsim sets 16384.
    assert kfifo_dev.get_buffer_length() == 16384


def test_no_buffer_with_backend_none(dev: QSim) -> None:
    if dev.backend.name == "KFIFO":
        pytest.skip("only meaningful for backend=0")
    assert not (dev.sysfs_path / "buffer").exists()
    with pytest.raises(QSimError):
        dev.enable_buffer()
    with pytest.raises(QSimError):
        dev.set_timer_enable(True)


def test_scan_lands_in_buffer(capture: QSim) -> None:
    capture.write_dac([1234, 1, 2, 3])
    capture.trigger_process_scan()
    data, ts = capture.read_buffer(1)
    assert data[0].tolist() == [1234, 1, 2, 3] * 3
    assert ts[0] == 0


def test_fire_trigger(capture: QSim) -> None:
    for i in range(5):
        capture.write_dac([i * 100, i * 200, i * 300, i * 400])
        capture.fire_trigger()
    data, _ = capture.read_buffer(5)
    assert data[:, 8].tolist() == [0, 100, 200, 300, 400]


def test_virtual_timestamps(capture: QSim) -> None:
    capture.set_sample_rate(10_000)
    for _ in range(5):
        capture.trigger_process_scan()
    _, ts = capture.read_buffer(5)
    assert np.diff(ts).tolist() == [100_000] * 4


def test_realtime_timestamps(capture: QSim) -> None:
    capture.set_timestamp_mode(1)
    before = time.monotonic_ns()
    for _ in range(5):
        capture.trigger_process_scan()
        time.sleep(0.002)
    after = time.monotonic_ns()
    _, ts = capture.read_buffer(5)
    # Realtime stamps are ktime_get_ns(), i.e. CLOCK_MONOTONIC.
    assert before <= ts[0] and ts[-1] <= after
    assert np.all(np.diff(ts) >= 2_000_000)


def test_auto_mode_pushes_every_write(capture: QSim) -> None:
    capture.set_driver_mode(DriverMode.AUTO)
    for code in (10, 20, 30):
        capture.write_dac(code, channel=3)
    data, _ = capture.read_buffer(3)
    assert data[:, 11].tolist() == [10, 20, 30]


def test_subset_of_channels_is_demuxed(kfifo_dev: QSim) -> None:
    """Enabling only some scan elements yields only those, packed (IIO core demux)."""
    kfifo_dev.configure_transparent()
    scan = kfifo_dev.sysfs_path / "scan_elements"
    for en in scan.glob("*_en"):
        en.write_text("0\n")
    (scan / "in_voltage2_adc_en").write_text("1\n")
    kfifo_dev._write("buffer/enable", 1)
    try:
        kfifo_dev.write_dac([0, 0, 2222, 0])
        kfifo_dev.trigger_process_scan()
        raw = kfifo_dev._read_devnode(2, timeout=2.0)
        assert int.from_bytes(raw, "little") == 2222
    finally:
        kfifo_dev._write("buffer/enable", 0)


def test_timer_trigger_streams_samples(kfifo_dev: QSim) -> None:
    kfifo_dev.configure_transparent()
    kfifo_dev.set_current_trigger("qsim0-timer")
    kfifo_dev.set_timer_period_ns(1_000_000)  # 1 kHz
    kfifo_dev.enable_buffer()
    try:
        kfifo_dev.set_timer_enable(True)
        _, ts = kfifo_dev.read_buffer(50, timeout=5.0)
        kfifo_dev.set_timer_enable(False)
    finally:
        kfifo_dev.disable_buffer()
    assert len(ts) == 50
    assert np.all(np.diff(ts) > 0)
    assert not kfifo_dev.get_timer_enable()


def test_timer_period_change_while_running(kfifo_dev: QSim) -> None:
    kfifo_dev.set_current_trigger("qsim0-timer")
    kfifo_dev.enable_buffer()
    try:
        kfifo_dev.set_timer_enable(True)
        for period in (100_000, 2_000_000, 50_000, 1_000_000):
            kfifo_dev.set_timer_period_ns(period)
            time.sleep(0.02)
        kfifo_dev.set_timer_enable(False)
        assert kfifo_dev.drain_buffer() > 0
    finally:
        kfifo_dev.disable_buffer()


def test_external_trigger_only_fires_when_enabled(kfifo_dev: QSim) -> None:
    kfifo_dev.configure_transparent()
    kfifo_dev.set_current_trigger("qsim0-ext")
    kfifo_dev.enable_buffer()
    try:
        kfifo_dev.fire_ext_trigger()  # disabled: ignored
        assert kfifo_dev.get_ext_trigger_count() == 0
        kfifo_dev.set_ext_trigger_enable(True)
        kfifo_dev.write_dac(42, channel=0)
        kfifo_dev.fire_ext_trigger()
        kfifo_dev.fire_ext_trigger()
        assert kfifo_dev.get_ext_trigger_count() == 2
        data, _ = kfifo_dev.read_buffer(2)
        assert data[:, 8].tolist() == [42, 42]
        assert kfifo_dev.drain_buffer() == 0
    finally:
        kfifo_dev.disable_buffer()


def test_capture_window(capture: QSim) -> None:
    capture.set_capture_samples(3)
    assert capture.get_capture_active()
    for _ in range(10):
        capture.fire_trigger()
    assert capture.get_capture_count() == 3
    assert not capture.get_capture_active()
    capture.read_buffer(3)
    assert capture.drain_buffer() == 0

    # sync_start re-arms the window on the next trigger.
    capture.request_sync_start()
    for _ in range(10):
        capture.fire_trigger()
    assert capture.get_capture_count() == 3
    capture.read_buffer(3)
    assert capture.drain_buffer() == 0


def test_overflow_is_counted(kfifo_dev: QSim) -> None:
    kfifo_dev.set_buffer_length(8)
    kfifo_dev.enable_buffer()
    try:
        for _ in range(20):
            kfifo_dev.fire_trigger()
        assert kfifo_dev.get_buffer_overflow_count() >= 10
        kfifo_dev.read_buffer(8)
    finally:
        kfifo_dev.disable_buffer()

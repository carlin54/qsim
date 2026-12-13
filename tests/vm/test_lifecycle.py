"""Module load/unload and instance create/remove, including the teardown races
that a driver gets wrong most often: removing a device while its timer is
firing and its buffer is running."""

from __future__ import annotations

import os
import threading
import time

import pytest

import pyqsim
from pyqsim import Backend, QSim, session
from pyqsim.session import QSIM_CONFIGFS, _run


@pytest.mark.parametrize("backend", [Backend.NONE, Backend.KFIFO])
def test_load_unload_repeatedly(backend: Backend) -> None:
    for _ in range(10):
        with session(backend=backend) as dev:
            dev.write_dac(1, channel=0)
    assert not pyqsim.module_loaded()


def test_invalid_backend_is_rejected() -> None:
    """backend= is validated when an instance is created."""
    pyqsim.load_module(Backend.KFIFO)
    pyqsim.unload_module()
    _run("insmod", os.environ["QSIM_MODULE"], "backend=7")
    try:
        result = _run("mkdir", str(QSIM_CONFIGFS / "bad"), check=False)
        assert result.returncode != 0
        assert not (QSIM_CONFIGFS / "bad").exists()
    finally:
        pyqsim.unload_module()


def test_multiple_instances_are_independent() -> None:
    pyqsim.load_module(Backend.KFIFO)
    try:
        pyqsim.create_instance("qsim0")
        pyqsim.create_instance("qsim1")
        a, b = QSim("qsim0"), QSim("qsim1")
        a.set_loopback_gain_milli(2000)
        b.set_loopback_gain_milli(500)
        for dev in (a, b):
            dev.write_dac(1000, channel=0)
            dev.trigger_process_scan()
        assert a.read_adc(0) == 2000
        assert b.read_adc(0) == 500
        assert b.get_current_trigger() == "qsim1-trigger"
        with pytest.raises(pyqsim.QSimError):
            a.set_current_trigger("qsim1-trigger")  # not a's trigger
    finally:
        pyqsim.unload_module()


def test_remove_while_timer_and_buffer_running() -> None:
    """Tear the instance down with a 20 kHz timer pushing into an open buffer."""
    for _ in range(5):
        pyqsim.load_module(Backend.KFIFO)
        pyqsim.create_instance("qsim0")
        dev = QSim("qsim0")
        dev.set_current_trigger("qsim0-timer")
        dev.set_timer_period_ns(50_000)
        dev.enable_buffer()
        dev.set_timer_enable(True)
        time.sleep(0.05)
        _run("rmdir", str(QSIM_CONFIGFS / "qsim0"))
        pyqsim.unload_module()
    assert not pyqsim.module_loaded()


def test_remove_while_reader_blocked() -> None:
    """A reader blocked in read() on the char device must be woken, not crash."""
    pyqsim.load_module(Backend.KFIFO)
    pyqsim.create_instance("qsim0")
    dev = QSim("qsim0")
    dev.enable_buffer()
    errors: list[BaseException] = []

    def reader() -> None:
        try:
            with open(dev.devnode, "rb") as f:
                f.read(32)
        except OSError as exc:
            errors.append(exc)

    t = threading.Thread(target=reader, daemon=True)
    t.start()
    time.sleep(0.1)
    _run("rmdir", str(QSIM_CONFIGFS / "qsim0"))
    t.join(timeout=5)
    assert not t.is_alive(), "reader still blocked after device removal"
    pyqsim.unload_module()


def test_concurrent_sysfs_hammering(kfifo_dev: QSim) -> None:
    """Writers on every path at once, with the timer trigger running."""
    kfifo_dev.set_current_trigger("qsim0-timer")
    kfifo_dev.set_timer_period_ns(100_000)
    kfifo_dev.enable_buffer()
    kfifo_dev.set_timer_enable(True)
    stop = time.monotonic() + 1.5
    failures: list[BaseException] = []

    def loop(fn) -> None:
        try:
            while time.monotonic() < stop:
                fn()
        except BaseException as exc:
            failures.append(exc)

    jobs = [
        lambda: kfifo_dev.write_dac([1, 2, 3, 4]),
        lambda: kfifo_dev.trigger_process_scan(),
        lambda: kfifo_dev.set_loopback_delay(int(time.monotonic_ns()) % 100),
        lambda: kfifo_dev.set_sample_rate(1000 + int(time.monotonic_ns()) % 1000),
        lambda: kfifo_dev.read_adc(),
        lambda: kfifo_dev.drain_buffer(),
        lambda: kfifo_dev.clear_state(),
    ]
    threads = [threading.Thread(target=loop, args=(job,)) for job in jobs]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    kfifo_dev.set_timer_enable(False)
    kfifo_dev.disable_buffer()
    assert not failures, failures

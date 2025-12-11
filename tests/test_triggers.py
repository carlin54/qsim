#!/usr/bin/env python3
from __future__ import annotations

import errno
import time
import pytest
from python import qsim


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_trigger_binding_and_capture(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()

            device.set_current_trigger("qsim0-trigger")

            device.write_dac(1234, channel=0)

            device.trigger_process_scan()
            samples = device.read_buffer_samples(1)

            assert len(samples) == 1
            ts, vals = samples[0]
            assert ts >= 0
            assert vals[0] == 1234
            assert vals[4] == 1234
            assert vals[8] == 1234
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise


def test_trigger_rejects_foreign_trigger() -> None:
    try:
        with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
            with pytest.raises(OSError):
                device.set_current_trigger("not-a-trigger")
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_timer_trigger(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            device.set_current_trigger("qsim0-trigger")
            
            device.set_timer_period_ns(1000000)
            assert device.get_timer_period_ns() == 1000000
            
            device.set_timer_enable(True)
            assert device.get_timer_enable() is True
            
            time.sleep(0.1)
            
            device.set_timer_enable(False)
            assert device.get_timer_enable() is False
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_external_trigger(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            
            device.set_ext_trigger_enable(True)
            assert device.get_ext_trigger_enable() is True
            
            device.fire_ext_trigger()
            
            device.set_ext_trigger_enable(False)
            assert device.get_ext_trigger_enable() is False
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_sync_start(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            device.set_current_trigger("qsim0-trigger")
            
            device.request_sync_start()
            
            device.write_dac([1000, 2000, 3000, 4000])
            device.fire_trigger()
            
            samples = device.read_buffer_samples(1)
            assert len(samples) == 1
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise

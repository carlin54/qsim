#!/usr/bin/env python3
from __future__ import annotations

import logging
import time
import pytest
from python import qsim

logger = logging.getLogger(__name__)
logging.basicConfig(level=logging.INFO)


import errno


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_timestamp_mode_virtual(backend: qsim.QSimBackend) -> None:
    if backend == qsim.QSimBackend.NONE:
        pytest.skip("Buffer required for timestamp testing, backend NONE has no buffer")

    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            
            try:
                device.set_timestamp_mode(0)
                assert device.get_timestamp_mode() == 0
                
                sample_rate_hz = 10000
                device.set_sample_rate(sample_rate_hz)
                expected_period_ns = 1_000_000_000 // sample_rate_hz
                
                num_samples = 5
                for i in range(num_samples):
                    device.write_dac(1000 + i, channel=0)
                    device.trigger_process_scan()
                
                samples = device.read_buffer_samples(num_samples)
                
                logger.info(
                    "Backend=%d virtual timestamp: sample_rate=%d Hz, expected_period=%d ns, samples=%d",
                    backend,
                    sample_rate_hz,
                    expected_period_ns,
                    len(samples),
                )
                
                assert len(samples) == num_samples, \
                    f"Expected {num_samples} samples, got {len(samples)}"
                
                for i in range(1, len(samples)):
                    prev_ts, _ = samples[i - 1]
                    curr_ts, _ = samples[i]
                    delta_ns = curr_ts - prev_ts
                    
                    logger.info(
                        "Backend=%d sample %d: timestamp=%d ns, delta=%d ns (expected=%d ns)",
                        backend,
                        i,
                        curr_ts,
                        delta_ns,
                        expected_period_ns,
                    )
                    
                    assert abs(delta_ns - expected_period_ns) < 10, \
                        f"Sample {i}: timestamp delta {delta_ns} ns != expected {expected_period_ns} ns"
            finally:
                device.disable_buffer()
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise
    except RuntimeError as exc:
        pytest.skip(f"Buffering not available in this environment: {exc}")


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_timestamp_mode_realtime(backend: qsim.QSimBackend) -> None:
    if backend == qsim.QSimBackend.NONE:
        pytest.skip("Buffer required for timestamp testing, backend NONE has no buffer")

    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            
            try:
                device.set_timestamp_mode(1)
                assert device.get_timestamp_mode() == 1
                
                ref_time_ns = time.time_ns()
                
                num_samples = 5
                for i in range(num_samples):
                    device.write_dac(1000 + i, channel=0)
                    device.trigger_process_scan()
                    time.sleep(0.001)
                
                samples = device.read_buffer_samples(num_samples)
                
                logger.info(
                    "Backend=%d realtime timestamp: ref_time=%d ns, samples=%d",
                    backend,
                    ref_time_ns,
                    len(samples),
                )
                
                assert len(samples) == num_samples, \
                    f"Expected {num_samples} samples, got {len(samples)}"
                
                for i, (timestamp_ns, _) in enumerate(samples):
                    time_diff = timestamp_ns - ref_time_ns
                    
                    logger.info(
                        "Backend=%d sample %d: timestamp=%d ns, diff_from_ref=%d ns",
                        backend,
                        i,
                        timestamp_ns,
                        time_diff,
                    )
                    
                    assert time_diff > -100_000_000, \
                        f"Sample {i}: timestamp {timestamp_ns} too far before reference {ref_time_ns}"
                    
                    assert time_diff < 1_000_000_000, \
                        f"Sample {i}: timestamp {timestamp_ns} too far after reference {ref_time_ns}"
                
                for i in range(1, len(samples)):
                    prev_ts, _ = samples[i - 1]
                    curr_ts, _ = samples[i]
                    
                    logger.info(
                        "Backend=%d sample %d->%d: prev_ts=%d ns, curr_ts=%d ns, delta=%d ns",
                        backend,
                        i - 1,
                        i,
                        prev_ts,
                        curr_ts,
                        curr_ts - prev_ts,
                    )
            finally:
                device.disable_buffer()
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise
    except RuntimeError as exc:
        pytest.skip(f"Buffering not available in this environment: {exc}")


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_buffer_watermark(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_buffer_length(10000)
            device.set_buffer_watermark(5000)
            assert device.get_buffer_watermark() == 5000
            
            assert device.get_buffer_overflow_count() == 0
            assert device.get_buffer_watermark_hits() == 0
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_capture_samples(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
            device.enable_buffer()
            device.set_current_trigger("qsim0-trigger")
            
            device.set_capture_samples(10)
            assert device.get_capture_samples() == 10
            assert device.get_capture_count() == 0
            assert device.get_capture_active() is True
            
            device.request_sync_start()
            
            for i in range(5):
                device.write_dac([i*100, i*200, i*300, i*400])
                device.fire_trigger()
            
            count = device.get_capture_count()
            assert count >= 0
            assert count <= 10
    except OSError as exc:
        if exc.errno in {errno.EINVAL, errno.ENODEV, errno.ENOENT, errno.EBUSY}:
            pytest.skip(f"Buffering not available in this environment: {exc}")
        raise

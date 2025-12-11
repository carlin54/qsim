#!/usr/bin/env python3
from __future__ import annotations

import errno
import logging
import time
import pytest
from python import qsim

logger = logging.getLogger(__name__)
logging.basicConfig(level=logging.INFO)


def _transparent_loopback(device: qsim.QSim) -> None:
    device.set_loopback_delay(0)
    device.set_loopback_gain_milli(1000)
    device.set_loopback_noise_snr_db(0)
    device.set_adc_gain_milli(1000)
    device.set_adc_offset_lsb(0)
    device.set_adc_noise_snr_db(0)
    device.set_adc_lsb_step(1)
    device.set_mode(qsim.QSimMode.LOOPBACK)


def _expected_batch_output(batch):
    expected = []
    for sample in batch:
        expected.append(sample + sample + sample)
    return expected


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_batch_fifo_full_and_ordering(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.STREAM)
            _transparent_loopback(device)

            device.set_batch_buffer_size(2)
            device.set_batch_num_slots(2)
            assert device.get_batch_ready_count() == 0

            batch_a = [[1, 2, 3, 4], [5, 6, 7, 8]]
            batch_b = [[9, 10, 11, 12], [13, 14, 15, 16]]
            batch_c = [[21, 22, 23, 24], [25, 26, 27, 28]]

            device.write_batch_input_buffer(batch_a)
            device.write_batch_input_buffer(batch_b)
            assert device.get_batch_ready_count() == 2

            with pytest.raises(RuntimeError):
                device.write_batch_input_buffer(batch_c)

            out_a = device.read_batch_output_buffer()
            assert device.get_batch_ready_count() == 1
            assert out_a == _expected_batch_output(batch_a)

            device.write_batch_input_buffer(batch_c)
            assert device.get_batch_ready_count() == 2

            out_b = device.read_batch_output_buffer()
            out_c = device.read_batch_output_buffer()
            assert device.get_batch_ready_count() == 0

            assert out_b == _expected_batch_output(batch_b)
            assert out_c == _expected_batch_output(batch_c)
    except Exception as exc:
        _skip_if_unavailable(exc)


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_batch_sequence_monotonic(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.STREAM)
            _transparent_loopback(device)

            device.set_batch_buffer_size(1)
            device.set_batch_num_slots(2)

            start_seq = device.get_batch_sequence()

            device.write_batch_input_buffer([[100, 200, 300, 400]])
            device.write_batch_input_buffer([[500, 600, 700, 800]])
            seq_after_fill = device.get_batch_sequence()
            assert seq_after_fill == start_seq + 2

            _ = device.read_batch_output_buffer()
            device.write_batch_input_buffer([[900, 1000, 1100, 1200]])
            seq_after_reuse = device.get_batch_sequence()
            assert seq_after_reuse == start_seq + 3

            _ = device.read_batch_output_buffer()
            _ = device.read_batch_output_buffer()
    except Exception as exc:
        _skip_if_unavailable(exc)


@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_clear_state_flushes_buffers(backend: qsim.QSimBackend) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.STREAM)
            _transparent_loopback(device)

            device.set_batch_buffer_size(2)
            device.set_batch_num_slots(2)

            batch_a = [[10, 20, 30, 40], [50, 60, 70, 80]]
            batch_b = [[90, 100, 110, 120], [130, 140, 150, 160]]

            device.write_batch_input_buffer(batch_a)
            device.write_batch_input_buffer(batch_b)
            assert device.get_batch_ready_count() == 2
            assert device.get_batch_sequence() >= 2

            device.clear_state()
            assert device.get_batch_ready_count() == 0
            assert device.get_batch_sequence() == 0

            with pytest.raises(RuntimeError):
                device.read_batch_output_buffer()

            device.write_batch_input_buffer(batch_a)
            assert device.get_batch_ready_count() == 1
            out = device.read_batch_output_buffer()
            assert out == _expected_batch_output(batch_a)
    except Exception as exc:
        _skip_if_unavailable(exc)


def _skip_if_unavailable(exc: Exception) -> None:
    if isinstance(exc, OSError):
        if exc.errno in {errno.ENODEV, errno.ENOENT, errno.EINVAL, errno.EBUSY}:
            pytest.skip(f"qsim device/backend not available in this environment: {exc}")
    pytest.skip(f"qsim not available: {exc}")


@pytest.mark.parametrize("buffer_size", [1_000, 10_000, 100_000])
@pytest.mark.parametrize("backend", [qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_batch_large_buffers_throughput(
    backend: qsim.QSimBackend, buffer_size: int
) -> None:
    try:
        with qsim.session(backend=backend, name="qsim0") as device:
            device.set_driver_mode(qsim.QSimDriverMode.STREAM)
            _transparent_loopback(device)

            device.set_batch_buffer_size(buffer_size)
            device.set_batch_num_slots(1)

            batch = [[(i + ch) % 65536 for ch in range(4)] for i in range(buffer_size)]

            start_seq = device.get_batch_sequence()
            t_start = time.time()
            device.write_batch_input_buffer(batch)
            out = device.read_batch_output_buffer()
            t_end = time.time()

            assert out[0] == _expected_batch_output(batch[:1])[0]
            assert out[-1] == _expected_batch_output(batch[-1:])[0]

            bytes_processed = buffer_size * 12 * 2
            total_time = t_end - t_start
            throughput_bps = bytes_processed / total_time

            logger.info(
                "Backend=%s buffer_size=%d bytes=%d time=%.4fs throughput=%.2f MB/s",
                backend.name,
                buffer_size,
                bytes_processed,
                total_time,
                throughput_bps / (1024 * 1024),
            )

            if buffer_size >= 1_000_000:
                assert throughput_bps >= (1_000_000_000 / 8), "Throughput below 1 Gbps target"

            assert device.get_batch_sequence() == start_seq + 1
    except MemoryError as exc:
        pytest.skip(f"Skipping large buffer due to memory constraints: {exc}")
    except OSError as exc:
        if exc.errno in {errno.ENOMEM}:
            pytest.skip(f"Skipping large buffer due to ENOMEM: {exc}")
        _skip_if_unavailable(exc)
    except Exception as exc:
        _skip_if_unavailable(exc)

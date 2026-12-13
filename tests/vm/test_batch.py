"""STREAM mode: the batch slot ring behind batch_input_buffer / batch_output_buffer."""

from __future__ import annotations

import errno
import logging
import os
import time

import numpy as np
import pytest

from pyqsim import DriverMode, QSim, QSimError
from pyqsim.model import ChainModel

logger = logging.getLogger(__name__)


@pytest.fixture
def stream(transparent: QSim) -> QSim:
    transparent.set_driver_mode(DriverMode.STREAM)
    return transparent


def _expected(block: list[list[int]]) -> np.ndarray:
    """In a transparent chain each output row is the input repeated three times."""
    return np.array([row * 3 for row in block], dtype=np.uint16)


def test_fifo_full_and_ordering(stream: QSim) -> None:
    stream.set_batch_buffer_size(2)
    stream.set_batch_num_slots(2)
    a = [[1, 2, 3, 4], [5, 6, 7, 8]]
    b = [[9, 10, 11, 12], [13, 14, 15, 16]]
    c = [[21, 22, 23, 24], [25, 26, 27, 28]]

    stream.write_batch_input_buffer(a)
    stream.write_batch_input_buffer(b)
    assert stream.get_batch_ready_count() == 2
    with pytest.raises(QSimError, match="unread"):
        stream.write_batch_input_buffer(c)

    assert np.array_equal(stream.read_batch_output_buffer(), _expected(a))
    stream.write_batch_input_buffer(c)
    assert np.array_equal(stream.read_batch_output_buffer(), _expected(b))
    assert np.array_equal(stream.read_batch_output_buffer(), _expected(c))
    assert stream.get_batch_ready_count() == 0
    with pytest.raises(QSimError, match="no processed batch"):
        stream.read_batch_output_buffer()


def test_sequence_numbers(stream: QSim) -> None:
    stream.set_batch_buffer_size(1)
    stream.set_batch_num_slots(2)
    start = stream.get_batch_sequence()
    stream.write_batch_input_buffer([[100, 200, 300, 400]])
    stream.write_batch_input_buffer([[500, 600, 700, 800]])
    assert stream.get_batch_sequence() == start + 2
    stream.read_batch_output_buffer()
    stream.write_batch_input_buffer([[900, 1000, 1100, 1200]])
    assert stream.get_batch_sequence() == start + 3


def test_clear_state_flushes_queue(stream: QSim) -> None:
    stream.set_batch_buffer_size(2)
    stream.set_batch_num_slots(2)
    a = [[10, 20, 30, 40], [50, 60, 70, 80]]
    stream.write_batch_input_buffer(a)
    stream.write_batch_input_buffer(a)
    stream.clear_state()
    assert stream.get_batch_ready_count() == 0
    assert stream.get_batch_sequence() == 0
    with pytest.raises(QSimError):
        stream.read_batch_output_buffer()
    stream.write_batch_input_buffer(a)
    assert np.array_equal(stream.read_batch_output_buffer(), _expected(a))


def test_geometry_change_refused_while_data_queued(stream: QSim) -> None:
    stream.set_batch_buffer_size(4)
    stream.write_batch_input_buffer([[1, 1, 1, 1]] * 4)
    with pytest.raises(QSimError, match="Device or resource busy"):
        stream.set_batch_buffer_size(8)
    stream.read_batch_output_buffer()
    stream.set_batch_buffer_size(8)


def test_batch_requires_stream_mode(transparent: QSim) -> None:
    transparent.set_batch_buffer_size(1)
    with pytest.raises(QSimError, match="STREAM"):
        transparent.write_batch_input_buffer([[1, 2, 3, 4]])


def test_wrong_size_rejected(stream: QSim) -> None:
    stream.set_batch_buffer_size(4)
    path = stream.sysfs_path / "batch_input_buffer"
    fd = os.open(path, os.O_WRONLY)
    try:
        with pytest.raises(OSError) as exc:
            os.write(fd, b"\0" * (4 * 8 + 2))  # one sample too many
        assert exc.value.errno == errno.EINVAL
    finally:
        os.close(fd)
    assert stream.get_batch_ready_count() == 0


def test_abandoned_partial_write_is_discarded(stream: QSim) -> None:
    stream.set_batch_buffer_size(1024)  # 8 KiB: written in several chunks
    fd = os.open(stream.sysfs_path / "batch_input_buffer", os.O_WRONLY)
    os.write(fd, b"\x01\x00" * 1000)  # 2000 of 8192 bytes, then give up
    os.close(fd)
    assert stream.get_batch_ready_count() == 0

    block = np.full((1024, 4), 7)
    stream.write_batch_input_buffer(block)
    out = stream.read_batch_output_buffer()
    assert np.all(out == 7)


def test_partial_read_is_resumed(stream: QSim) -> None:
    """A reader that stops half way and reopens gets the same block from the start."""
    stream.set_batch_buffer_size(512)  # 12 KiB of output
    block = np.arange(512 * 4).reshape(512, 4) % 4096
    stream.write_batch_input_buffer(block)
    with open(stream.sysfs_path / "batch_output_buffer", "rb", buffering=0) as f:
        f.read(4096)
    assert stream.get_batch_ready_count() == 1
    out = stream.read_batch_output_buffer()
    assert np.array_equal(out[:, :4], block)
    assert stream.get_batch_ready_count() == 0


@pytest.mark.parametrize("size", [170, 171, 512, 513, 1000, 10_000, 100_000])
def test_block_sizes_beyond_one_page(stream: QSim, size: int) -> None:
    """Sizes the original driver overflowed (171-512) or could not handle (>512)."""
    stream.set_batch_buffer_size(size)
    stream.set_batch_num_slots(1)
    rng = np.random.default_rng(size)
    block = rng.integers(0, 4096, size=(size, 4))

    t0 = time.perf_counter()
    stream.write_batch_input_buffer(block)
    out = stream.read_batch_output_buffer()
    elapsed = time.perf_counter() - t0

    assert out.shape == (size, 12)
    assert np.array_equal(out, ChainModel().run(block))
    logger.info("batch of %d samples: %.1f ms, %.1f Msamples/s", size, elapsed * 1e3, size / elapsed / 1e6)


def test_process_block_pipelines_any_length(transparent: QSim) -> None:
    transparent.set_batch_buffer_size(100)
    frames = np.random.default_rng(7).integers(0, 4096, size=(1234, 4))
    out = transparent.process_block(frames)
    assert out.shape == (1234, 12)
    assert np.array_equal(out[:, 8:], frames)

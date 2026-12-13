"""Userspace access to one qsim instance through sysfs and /dev/iio:deviceN."""

from __future__ import annotations

import errno
import logging
import os
import select
import time
from collections.abc import Callable
from enum import IntEnum, StrEnum
from pathlib import Path

import numpy as np

logger = logging.getLogger("pyqsim")

IIO_SYSFS = Path("/sys/bus/iio/devices")
NUM_CHANNELS = 4
SCAN_WORDS = 3 * NUM_CHANNELS  # DAC, loopback and ADC value per channel
SCAN_BYTES = SCAN_WORDS * 2 + 8  # 12 x u16, then an 8-byte aligned s64 timestamp
FULL_SCALE = 4095


class QSimError(RuntimeError):
    """The driver rejected an operation."""


class Backend(IntEnum):
    """``backend=`` module parameter."""

    NONE = 0  # sysfs only: no IIO buffer, no triggers
    KFIFO = 1  # triggered kfifo buffer readable from /dev/iio:deviceN


class DriverMode(IntEnum):
    """How DAC writes advance the signal chain (``driver_mode``)."""

    SINGLE = 0  # writes latch; trigger_process_scan() clocks one sample
    STREAM = 1  # sample blocks go through the batch interface
    AUTO = 2  # every DAC write clocks the chain immediately


class Mode(StrEnum):
    """Per-channel ADC signal source (``in_voltageN_adc_mode``)."""

    LOOPBACK = "loopback"
    RAMP = "ramp"
    SINE = "sine"
    QUANTUM = "quantum"
    PATTERN = "pattern"
    QUANTUM_RESP = "quantum_resp"


def _find_iio_device(name: str) -> Path | None:
    for dev in sorted(IIO_SYSFS.glob("iio:device*")):
        try:
            if (dev / "name").read_text().strip() == name:
                return dev
        except OSError:
            continue
    return None


def _int_knob(
    attr: str,
    *,
    minimum: int | None = None,
    maximum: int | None = None,
) -> tuple[Callable[[QSim], int], Callable[[QSim, int], None]]:
    """Build a get_/set_ method pair for an integer sysfs attribute."""

    def getter(self: QSim) -> int:
        return int(self._read(attr))

    def setter(self: QSim, value: int) -> None:
        value = int(value)
        if minimum is not None and value < minimum:
            raise ValueError(f"{attr} must be >= {minimum}, got {value}")
        if maximum is not None and value > maximum:
            raise ValueError(f"{attr} must be <= {maximum}, got {value}")
        self._write(attr, value)

    getter.__doc__ = f"Read ``{attr}``."
    setter.__doc__ = f"Write ``{attr}``."
    return getter, setter


def _bool_knob(attr: str) -> tuple[Callable[[QSim], bool], Callable[[QSim, bool], None]]:
    def getter(self: QSim) -> bool:
        return int(self._read(attr)) != 0

    def setter(self: QSim, enable: bool) -> None:
        self._write(attr, 1 if enable else 0)

    return getter, setter


class QSim:
    """One qsim instance: the ``<name>`` ADC device and ``<name>-dac`` DAC device."""

    def __init__(self, name: str = "qsim0", backend: Backend | None = None) -> None:
        adc = _find_iio_device(name)
        if adc is None:
            raise QSimError(f"no IIO device named {name!r}; is the qsim instance created?")
        self.name = name
        self.sysfs_path = adc
        self._dac = _find_iio_device(f"{name}-dac") or adc
        self.backend = Backend(backend) if backend is not None else self._detect_backend()

    def __repr__(self) -> str:
        return f"QSim({self.name!r}, sysfs={str(self.sysfs_path)!r}, backend={self.backend.name})"

    def _detect_backend(self) -> Backend:
        return Backend.KFIFO if (self.sysfs_path / "buffer").is_dir() else Backend.NONE

    # -- raw sysfs access --------------------------------------------------

    def _read(self, attr: str, base: Path | None = None) -> str:
        return ((base or self.sysfs_path) / attr).read_text().strip()

    def _write(self, attr: str, value: object, base: Path | None = None) -> None:
        path = (base or self.sysfs_path) / attr
        try:
            path.write_text(f"{value}\n")
        except OSError as exc:
            raise QSimError(f"writing {value!r} to {attr} failed: {exc.strerror}") from exc

    # -- configuration knobs -----------------------------------------------

    get_loopback_delay, set_loopback_delay = _int_knob("loopback_delay_samples", minimum=0)
    get_loopback_gain_milli, set_loopback_gain_milli = _int_knob("loopback_gain_milli", minimum=1)
    get_loopback_noise_snr_db, set_loopback_noise_snr_db = _int_knob("loopback_noise_snr_db", minimum=0)
    get_loopback_distortion_ppm, set_loopback_distortion_ppm = _int_knob("loopback_distortion_ppm", minimum=0)
    get_adc_sample_rate, set_adc_sample_rate = _int_knob("adc_sample_rate_hz", minimum=0)
    get_resample_mode, set_resample_mode = _int_knob("resample_mode", minimum=0, maximum=1)
    get_ramp_freq, set_ramp_freq = _int_knob("ramp_freq_hz", minimum=0)
    get_sine_freq, set_sine_freq = _int_knob("sine_freq_hz", minimum=0)
    get_adc_gain_milli, set_adc_gain_milli = _int_knob("adc_gain_milli", minimum=1)
    get_adc_offset_lsb, set_adc_offset_lsb = _int_knob("adc_offset_lsb")
    get_adc_noise_snr_db, set_adc_noise_snr_db = _int_knob("adc_noise_snr_db", minimum=0)
    get_adc_lsb_step, set_adc_lsb_step = _int_knob("adc_lsb_step", minimum=1)
    get_timestamp_mode, set_timestamp_mode = _int_knob("timestamp_mode", minimum=0, maximum=1)
    get_pattern_length, set_pattern_length = _int_knob("pattern_length", minimum=0)
    get_pattern_repeat, set_pattern_repeat = _int_knob("pattern_repeat", minimum=0)
    get_quantum_decay_time_ns, set_quantum_decay_time_ns = _int_knob("quantum_decay_time_ns", minimum=0)
    get_quantum_noise_level, set_quantum_noise_level = _int_knob(
        "quantum_noise_level", minimum=0, maximum=FULL_SCALE
    )
    get_capture_samples, set_capture_samples = _int_knob("capture_samples", minimum=0)
    get_timer_period_ns, set_timer_period_ns = _int_knob("timer_period_ns", minimum=1)
    get_timer_enable, set_timer_enable = _bool_knob("timer_enable")
    get_ext_trigger_enable, set_ext_trigger_enable = _bool_knob("ext_trigger_enable")

    def get_capture_count(self) -> int:
        return int(self._read("capture_count"))

    def get_capture_active(self) -> bool:
        return int(self._read("capture_active")) != 0

    def get_ext_trigger_count(self) -> int:
        return int(self._read("ext_trigger_count"))

    def get_buffer_overflow_count(self) -> int:
        return int(self._read("buffer_overflow_count"))

    def get_sample_index(self) -> int:
        return int(self._read("sample_index"))

    def read_timestamp(self) -> int:
        """Timestamp of the most recent scan, in ns."""
        return int(self._read("timestamp"))

    def set_sample_rate(self, hz: int) -> None:
        if hz <= 0:
            raise ValueError("sample rate must be positive")
        self._write("in_sampling_frequency", int(hz))

    def get_sample_rate(self) -> int:
        return int(self._read("in_sampling_frequency"))

    def set_driver_mode(self, mode: DriverMode) -> None:
        self._write("driver_mode", int(DriverMode(mode)))

    def get_driver_mode(self) -> DriverMode:
        return DriverMode(int(self._read("driver_mode")))

    def set_mode(self, mode: Mode, channel: int | None = None) -> None:
        """Select the ADC source for one channel, or for all of them."""
        mode = Mode(mode)
        for ch in self._channels(channel):
            self._write(f"in_voltage{ch}_adc_mode", mode.value)

    def get_mode(self, channel: int = 0) -> Mode:
        (ch,) = self._channels(channel)
        return Mode(self._read(f"in_voltage{ch}_adc_mode"))

    def configure_transparent(self) -> None:
        """Unity gain, no delay, no noise, no offset: ADC == DAC."""
        self.set_loopback_delay(0)
        self.set_loopback_gain_milli(1000)
        self.set_loopback_noise_snr_db(0)
        self.set_loopback_distortion_ppm(0)
        self.set_adc_gain_milli(1000)
        self.set_adc_offset_lsb(0)
        self.set_adc_noise_snr_db(0)
        self.set_adc_lsb_step(1)
        self.set_mode(Mode.LOOPBACK)

    # -- single-sample path ----------------------------------------------

    @staticmethod
    def _channels(channel: int | None) -> range:
        if channel is None:
            return range(NUM_CHANNELS)
        if not 0 <= channel < NUM_CHANNELS:
            raise ValueError(f"channel must be 0-{NUM_CHANNELS - 1}, got {channel}")
        return range(channel, channel + 1)

    def write_dac(self, value: int | list[int] | np.ndarray, channel: int | None = None) -> None:
        """Write DAC codes.

        ``value`` is a single code (written to ``channel``, or to every
        channel if ``channel`` is None) or a sequence of four codes.
        """
        arr = np.asarray(value)
        if arr.ndim == 0:
            for ch in self._channels(channel):
                self._write(f"out_voltage{ch}_dac_raw", int(arr), base=self._dac)
            return
        if channel is not None:
            raise ValueError("channel cannot be combined with a per-channel array")
        if arr.shape != (NUM_CHANNELS,):
            raise ValueError(f"expected {NUM_CHANNELS} codes, got shape {arr.shape}")
        for ch, code in enumerate(arr):
            self._write(f"out_voltage{ch}_dac_raw", int(code), base=self._dac)

    def _read_raw(self, kind: str, channel: int | None) -> np.ndarray | float:
        values = [float(self._read(f"in_voltage{ch}_{kind}_raw")) for ch in self._channels(channel)]
        return values[0] if channel is not None else np.array(values)

    def read_dac(self, channel: int | None = None) -> np.ndarray | float:
        return self._read_raw("dac", channel)

    def read_loopback(self, channel: int | None = None) -> np.ndarray | float:
        return self._read_raw("loopback", channel)

    def read_adc(self, channel: int | None = None) -> np.ndarray | float:
        return self._read_raw("adc", channel)

    def trigger_process_scan(self) -> None:
        """Clock the chain by one sample (SINGLE mode)."""
        self._write("trigger_process_scan", 1)

    def clear_state(self) -> None:
        """Zero the chain state (delay lines, sample index, timestamps, batch queue)."""
        self._write("clear_state", 1)

    def process_samples(self, samples: np.ndarray) -> np.ndarray:
        """Push samples through one at a time; returns an (N, 12) array.

        Uses the SINGLE-mode sysfs path, so it is slow (several syscalls
        per sample) but works with every backend. :meth:`process_block` is
        the fast path.
        """
        samples = self._as_frames(samples)
        self.set_driver_mode(DriverMode.SINGLE)
        out = np.empty((len(samples), SCAN_WORDS), dtype=np.uint16)
        for i, frame in enumerate(samples):
            self.write_dac(frame)
            self.trigger_process_scan()
            out[i, 0:4] = self.read_dac()
            out[i, 4:8] = self.read_loopback()
            out[i, 8:12] = self.read_adc()
        return out

    # -- batch (STREAM mode) path ----------------------------------------

    get_batch_buffer_size, set_batch_buffer_size = _int_knob("batch_buffer_size", minimum=1)
    get_batch_num_slots, set_batch_num_slots = _int_knob("batch_num_slots", minimum=1)

    def get_batch_ready_count(self) -> int:
        return int(self._read("batch_ready_count"))

    def get_batch_sequence(self) -> int:
        return int(self._read("batch_sequence"))

    @staticmethod
    def _as_frames(samples: object) -> np.ndarray:
        arr = np.asarray(samples)
        if arr.ndim == 1:
            arr = arr[:, None]
        if arr.ndim != 2 or arr.shape[1] not in (1, NUM_CHANNELS):
            raise ValueError(f"samples must have shape (N, 4) or (N, 1), got {arr.shape}")
        if arr.size and (arr.min() < 0 or arr.max() > 0xFFFF):
            raise ValueError("DAC codes must fit in a u16")
        return np.broadcast_to(arr, (arr.shape[0], NUM_CHANNELS)).astype("<u2")

    def write_batch_input_buffer(self, data: object) -> None:
        """Queue one block of ``batch_buffer_size`` x 4 DAC codes."""
        frames = self._as_frames(data)
        size = self.get_batch_buffer_size()
        if len(frames) != size:
            raise ValueError(f"block must have exactly {size} samples, got {len(frames)}")
        payload = memoryview(np.ascontiguousarray(frames).tobytes())
        try:
            # os.write, not an unbuffered file object: FileIO.write() reports
            # EAGAIN by returning None instead of raising, which would make
            # this loop spin forever on a full slot ring.
            fd = os.open(self.sysfs_path / "batch_input_buffer", os.O_WRONLY)
            try:
                offset = 0
                while offset < len(payload):
                    offset += os.pwrite(fd, payload[offset:], offset)
            finally:
                os.close(fd)
        except OSError as exc:
            if exc.errno == errno.EAGAIN:
                raise QSimError("all batch slots hold unread output; read some first") from exc
            if exc.errno == errno.EBUSY:
                raise QSimError("batch interface requires DriverMode.STREAM") from exc
            raise QSimError(f"batch write failed: {exc.strerror}") from exc

    def read_batch_output_buffer(self) -> np.ndarray:
        """Dequeue the oldest processed block as a (batch_size, 12) uint16 array.

        Columns are DAC0-3, loopback0-3, ADC0-3.
        """
        expected = self.get_batch_buffer_size() * SCAN_WORDS * 2
        try:
            # os.read for the same reason as in write_batch_input_buffer().
            fd = os.open(self.sysfs_path / "batch_output_buffer", os.O_RDONLY)
            try:
                chunks = []
                remaining = expected
                while remaining:
                    chunk = os.read(fd, remaining)
                    if not chunk:
                        break
                    chunks.append(chunk)
                    remaining -= len(chunk)
            finally:
                os.close(fd)
        except OSError as exc:
            if exc.errno == errno.EAGAIN:
                raise QSimError("no processed batch is ready") from exc
            raise QSimError(f"batch read failed: {exc.strerror}") from exc
        data = b"".join(chunks)
        if len(data) != expected:
            raise QSimError(f"short batch read: {len(data)} of {expected} bytes")
        return np.frombuffer(data, dtype="<u2").reshape(-1, SCAN_WORDS)

    def process_block(self, samples: object) -> np.ndarray:
        """Stream any number of samples through the chain; returns (N, 12).

        Switches to STREAM mode and pipelines the input through the batch
        slot ring. This is the fast path: two syscalls per block instead of
        ~13 per sample.
        """
        frames = self._as_frames(samples)
        self.set_driver_mode(DriverMode.STREAM)
        size = self.get_batch_buffer_size()
        n = len(frames)
        padded = np.zeros((-(-n // size) * size, NUM_CHANNELS), dtype="<u2")
        padded[:n] = frames
        blocks = padded.reshape(-1, size, NUM_CHANNELS)
        out = []
        for block in blocks:
            self.write_batch_input_buffer(block)
            out.append(self.read_batch_output_buffer())
        return np.concatenate(out)[:n] if out else np.empty((0, SCAN_WORDS), np.uint16)

    # -- buffered capture through /dev/iio:deviceN -------------------------

    @property
    def devnode(self) -> Path:
        return Path("/dev") / self.sysfs_path.name

    def _require_buffer(self) -> None:
        if self.backend is not Backend.KFIFO:
            raise QSimError("buffered capture needs the module loaded with backend=1")

    def set_current_trigger(self, trigger_name: str | None) -> None:
        self._require_buffer()
        self._write("trigger/current_trigger", trigger_name or "")

    def get_current_trigger(self) -> str:
        return self._read("trigger/current_trigger")

    def set_buffer_length(self, samples: int) -> None:
        self._write("buffer/length", int(samples))

    def get_buffer_length(self) -> int:
        return int(self._read("buffer/length"))

    def set_buffer_watermark(self, samples: int) -> None:
        self._write("buffer/watermark", int(samples))

    def get_buffer_watermark(self) -> int:
        return int(self._read("buffer/watermark"))

    def enable_buffer(self, enable: bool = True) -> None:
        """Enable every scan element (12 channels + timestamp) and start the buffer."""
        self._require_buffer()
        if enable:
            for en in (self.sysfs_path / "scan_elements").glob("*_en"):
                en.write_text("1\n")
        self._write("buffer/enable", 1 if enable else 0)

    def disable_buffer(self) -> None:
        self.enable_buffer(False)

    def fire_trigger(self) -> None:
        """Fire the ``<name>-trigger`` software trigger once."""
        self._write("trigger_fire", 1)

    def fire_ext_trigger(self) -> None:
        """Simulate an edge on the external trigger input."""
        self._write("ext_trigger_fire", 1)

    def request_sync_start(self) -> None:
        self._write("sync_start", 1)

    def upload_pattern(self, pattern: object) -> None:
        """Upload a (pattern_length, 4) table of codes for Mode.PATTERN."""
        data = pattern if isinstance(pattern, (bytes, bytearray)) else self._as_frames(pattern).tobytes()
        with open(self.sysfs_path / "pattern_upload", "wb", buffering=0) as f:
            view = memoryview(data)
            while view:
                view = view[f.write(view) :]

    def read_buffer(self, frames: int, timeout: float = 2.0) -> tuple[np.ndarray, np.ndarray]:
        """Read ``frames`` scans; returns ((frames, 12) uint16, (frames,) int64 ns)."""
        if frames <= 0:
            raise ValueError("frames must be positive")
        raw = self._read_devnode(frames * SCAN_BYTES, timeout)
        rec = np.frombuffer(raw, dtype=np.dtype([("data", "<u2", SCAN_WORDS), ("ts", "<i8")]))
        return rec["data"].copy(), rec["ts"].copy()

    def read_buffer_samples(self, num_samples: int = 1, timeout: float = 2.0) -> list[tuple[int, list[int]]]:
        """Like :meth:`read_buffer`, as a list of ``(timestamp_ns, [12 values])``."""
        data, ts = self.read_buffer(num_samples, timeout)
        return [(int(t), [int(v) for v in row]) for t, row in zip(ts, data, strict=True)]

    def _read_devnode(self, nbytes: int, timeout: float) -> bytes:
        fd = os.open(self.devnode, os.O_RDONLY | os.O_NONBLOCK)
        try:
            poller = select.poll()
            poller.register(fd, select.POLLIN)
            deadline = time.monotonic() + timeout
            buf = bytearray()
            while len(buf) < nbytes:
                left = deadline - time.monotonic()
                if left <= 0 or not poller.poll(left * 1000):
                    raise QSimError(f"timed out: read {len(buf)} of {nbytes} buffer bytes")
                try:
                    buf += os.read(fd, nbytes - len(buf))
                except BlockingIOError:
                    continue
            return bytes(buf)
        finally:
            os.close(fd)

    def drain_buffer(self) -> int:
        """Discard whatever is queued in the IIO buffer; returns bytes dropped."""
        fd = os.open(self.devnode, os.O_RDONLY | os.O_NONBLOCK)
        dropped = 0
        try:
            while True:
                try:
                    chunk = os.read(fd, 1 << 16)
                except BlockingIOError:
                    return dropped
                if not chunk:
                    return dropped
                dropped += len(chunk)
        finally:
            os.close(fd)

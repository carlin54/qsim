#!/usr/bin/env python3
from __future__ import annotations
from typing import Iterable, List, Sequence, Union
from enum import Enum
import math
import contextlib
import logging
import subprocess
import pathlib
import time
import numpy as np

logger = logging.getLogger("QSim")

CONFIGFS_ROOT = pathlib.Path("/sys/kernel/config")
QSIM_CFG_DIR = CONFIGFS_ROOT / "iio" / "devices" / "qsim" / "qsim0"


class QSimMode(Enum):
    LOOPBACK = "loopback"
    RAMP = "ramp"
    SINE = "sine"
    QUANTUM = "quantum"
    PATTERN = "pattern"
    QUANTUM_RESP = "quantum_resp"


class QSimDriverMode(Enum):
    SINGLE = 0
    STREAM = 1
    DMA = 2


class QSimBackend(Enum):
    NONE = 0
    KFIFO = 1
    DMA = 2

class QSim:

    def __init__(self, name: str = "qsim0", backend: QSimBackend | None = None) -> None:
        self._adc_dev = self._find_device(name)
        self._dac_dev = self._find_device(f"{name}-dac", required=False)
        self._dev = self._adc_dev
        self._name = name
        self._backend = backend.value if isinstance(backend, QSimBackend) else None
        self._buffer_enabled = False
        logger.info(
            "Initialised QSim for %s at adc=%s dac=%s (backend=%s)",
            name,
            self._adc_dev,
            self._dac_dev,
            self._backend,
        )

    @property
    def sysfs_path(self) -> pathlib.Path:
        return self._dev

    @property
    def name(self) -> str:
        return self._name

    @property
    def _devnode(self) -> pathlib.Path:
        return pathlib.Path("/dev") / self._dev.name

    @staticmethod
    def _find_device(name: str, required: bool = True) -> pathlib.Path | None:
        base = pathlib.Path("/sys/bus/iio/devices")
        for dev in base.glob("iio:device*"):
            try:
                dev_name = (dev / "name").read_text().strip()
            except FileNotFoundError:
                continue
            if dev_name == name:
                logger.info("Found IIO device %s at %s", name, dev)
                return dev
        if required:
            logger.error("Could not find IIO device with name %s", name)
            raise RuntimeError("Could not find IIO device with name {!r}".format(name))
        return None

    @staticmethod
    def _write_attr(path: pathlib.Path, value: str) -> None:
        logger.debug("Writing %s to %s", value, path)
        path.write_text("{}\n".format(value))

    @staticmethod
    def _read_attr(path: pathlib.Path) -> str:
        value = path.read_text().strip()
        logger.debug("Read %s from %s", value, path)
        return value

    def set_sample_rate(self, hz: int) -> None:
        if hz <= 0:
            raise ValueError("Sample rate must be positive.")
        path = self._dev / "in_sampling_frequency"
        self._write_attr(path, str(hz))

    def set_adc_sample_rate(self, hz: int) -> None:
        if hz <= 0:
            raise ValueError("ADC sample rate must be positive.")
        self._write_attr(self._dev / "adc_sample_rate_hz", str(hz))

    def get_sample_rate(self) -> int:
        path = self._dev / "in_sampling_frequency"
        return int(self._read_attr(path))

    def set_loopback_delay(self, delay_samples: int) -> None:
        if delay_samples < 0:
            raise ValueError("delay_samples must be non-negative.")
        self._write_attr(
            self._dev / "loopback_delay_samples",
            str(delay_samples),
            )

    def get_loopback_delay(self) -> int:
        raw = self._read_attr(self._dev / "loopback_delay_samples")
        return int(raw)

    def set_loopback_gain_milli(self, gain_milli: int) -> None:
        if gain_milli <= 0:
            raise ValueError("gain_milli must be positive.")
        self._write_attr(
            self._dev / "loopback_gain_milli",
            str(gain_milli),
            )

    def get_loopback_gain_milli(self) -> int:
        raw = self._read_attr(self._dev / "loopback_gain_milli")
        return int(raw)

    def set_loopback_noise_snr_db(self, noise_snr_db: int) -> None:
        if noise_snr_db < 0:
            raise ValueError("noise_snr_db must be non-negative.")
        self._write_attr(
            self._dev / "loopback_noise_snr_db",
            str(noise_snr_db),
            )

    def set_loopback_distortion_ppm(self, distortion_ppm: int) -> None:
        if distortion_ppm < 0:
            raise ValueError("distortion_ppm must be non-negative.")
        self._write_attr(
            self._dev / "loopback_distortion_ppm",
            str(distortion_ppm),
        )

    def get_loopback_noise_snr_db(self) -> int:
        raw = self._read_attr(self._dev / "loopback_noise_snr_db")
        return int(raw)

    def set_ramp_freq(self, freq_hz: int) -> None:
        if freq_hz < 0:
            raise ValueError("ramp_freq_hz must be non-negative.")
        self._write_attr(
            self._dev / "ramp_freq_hz",
            str(freq_hz),
        )

    def get_ramp_freq(self) -> int:
        raw = self._read_attr(self._dev / "ramp_freq_hz")
        return int(raw)

    def set_sine_freq(self, freq_hz: int) -> None:
        if freq_hz < 0:
            raise ValueError("sine_freq_hz must be non-negative.")
        self._write_attr(
            self._dev / "sine_freq_hz",
            str(freq_hz),
        )

    def get_sine_freq(self) -> int:
        raw = self._read_attr(self._dev / "sine_freq_hz")
        return int(raw)

    def set_adc_gain_milli(self, gain_milli: int) -> None:
        if gain_milli <= 0:
            raise ValueError("adc_gain_milli must be positive.")
        self._write_attr(
            self._dev / "adc_gain_milli",
            str(gain_milli),
        )

    def get_adc_gain_milli(self) -> int:
        raw = self._read_attr(self._dev / "adc_gain_milli")
        return int(raw)

    def set_adc_offset_lsb(self, offset_lsb: int) -> None:
        self._write_attr(
            self._dev / "adc_offset_lsb",
            str(offset_lsb),
        )

    def get_adc_offset_lsb(self) -> int:
        raw = self._read_attr(self._dev / "adc_offset_lsb")
        return int(raw)

    def set_adc_noise_snr_db(self, noise_snr_db: int) -> None:
        if noise_snr_db < 0:
            raise ValueError("adc_noise_snr_db must be non-negative.")
        self._write_attr(
            self._dev / "adc_noise_snr_db",
            str(noise_snr_db),
        )

    def get_adc_noise_snr_db(self) -> int:
        raw = self._read_attr(self._dev / "adc_noise_snr_db")
        return int(raw)

    def set_adc_lsb_step(self, lsb_step: int) -> None:
        if lsb_step < 1:
            raise ValueError("adc_lsb_step must be >= 1.")
        self._write_attr(
            self._dev / "adc_lsb_step",
            str(lsb_step),
        )

    def get_adc_lsb_step(self) -> int:
        raw = self._read_attr(self._dev / "adc_lsb_step")
        return int(raw)

    def set_mode(self, mode: QSimMode, channel: int | None = None) -> None:
        if not isinstance(mode, QSimMode):
            raise TypeError(f"mode must be QSimMode enum, got {type(mode).__name__}")
        
        if channel is None:
            for ch in range(4):
                self._write_attr(
                    self._dev / f"in_voltage{ch}_adc_mode",
                    mode.value,
                )
        else:
            if channel < 0 or channel >= 4:
                raise ValueError(f"channel must be 0-3, got {channel}")
            self._write_attr(
                self._dev / f"in_voltage{channel}_adc_mode",
                mode.value,
            )

    def get_mode(self, channel: int = 0) -> QSimMode:
        if channel < 0 or channel >= 4:
            raise ValueError(f"channel must be 0-3, got {channel}")
        raw = self._read_attr(self._dev / f"in_voltage{channel}_adc_mode")
        mode_str = raw.strip()
        return QSimMode(mode_str)

    def set_timestamp_mode(self, mode: int) -> None:
        if mode not in [0, 1]:
            raise ValueError(f"timestamp_mode must be 0 (virtual) or 1 (realtime), got {mode}")
        self._write_attr(
            self._dev / "timestamp_mode",
            str(mode),
        )

    def get_timestamp_mode(self) -> int:
        raw = self._read_attr(self._dev / "timestamp_mode")
        return int(raw.strip())

    def enable_buffer(self) -> None:
        self._write_attr(self._dev / "buffer" / "enable", "1")
        self._buffer_enabled = True
        time.sleep(0.1)

    def disable_buffer(self) -> None:
        self._write_attr(self._dev / "buffer" / "enable", "0")
        self._buffer_enabled = False

    def set_current_trigger(self, trigger_name: str) -> None:
        self._write_attr(self._dev / "trigger" / "current_trigger", trigger_name)

    def get_current_trigger(self) -> str:
        return self._read_attr(self._dev / "trigger" / "current_trigger")

    def _get_buffer_device(self) -> pathlib.Path:
        device_num = self._dev.name.replace("iio:device", "")
        return pathlib.Path(f"/dev/iio:device{device_num}")

    def read_buffer_samples(self, num_samples: int = 1) -> List[tuple]:
        buffer_dev = self._get_buffer_device()
        if not buffer_dev.exists():
            raise RuntimeError(f"Buffer device {buffer_dev} does not exist. Is buffer enabled?")
        
        samples = []
        
        with open(buffer_dev, "rb") as f:
            for _ in range(num_samples):
                scan_data = f.read(12 * 2)
                if len(scan_data) != 12 * 2:
                    raise RuntimeError(f"Failed to read complete scan, got {len(scan_data)} bytes")
                
                timestamp_bytes = f.read(8)
                if len(timestamp_bytes) != 8:
                    raise RuntimeError(f"Failed to read timestamp, got {len(timestamp_bytes)} bytes")
                
                timestamp_s64 = int.from_bytes(timestamp_bytes, byteorder='little', signed=True)
                if timestamp_s64 < 0:
                    timestamp_ns = timestamp_s64 & 0x7FFFFFFFFFFFFFFF
                else:
                    timestamp_ns = timestamp_s64
                
                values = []
                for i in range(12):
                    offset = i * 2
                    value = int.from_bytes(scan_data[offset:offset+2], byteorder='little', signed=False)
                    values.append(value)
                
                samples.append((timestamp_ns, values))
        
        return samples

    def set_driver_mode(self, mode: QSimDriverMode) -> None:
        if not isinstance(mode, QSimDriverMode):
            raise TypeError(f"mode must be QSimDriverMode enum, got {type(mode).__name__}")
        self._write_attr(
            self._dev / "driver_mode",
            str(mode.value),
        )

    def get_driver_mode(self) -> QSimDriverMode:
        raw = self._read_attr(self._dev / "driver_mode")
        mode_value = int(raw.strip())
        for mode in QSimDriverMode:
            if mode.value == mode_value:
                return mode
        raise ValueError(f"Unknown driver mode value: {mode_value}")

    def trigger_process_scan(self) -> None:
        current_mode = self.get_driver_mode()
        if current_mode != QSimDriverMode.SINGLE:
            raise RuntimeError(
                f"trigger_process_scan requires SINGLE mode, but driver is in {current_mode.name} mode"
            )
        self._write_attr(
            self._dev / "trigger_process_scan",
            "1",
        )

    def clear_state(self) -> None:
        self._write_attr(
            self._dev / "clear_state",
            "1",
        )

    def set_batch_buffer_size(self, size: int) -> None:
        if size <= 0:
            raise ValueError("batch_buffer_size must be > 0")
        self._write_attr(
            self._dev / "batch_buffer_size",
            str(size),
        )

    def get_batch_buffer_size(self) -> int:
        raw = self._read_attr(self._dev / "batch_buffer_size")
        return int(raw.strip())

    def set_batch_num_slots(self, num_slots: int) -> None:
        if num_slots <= 0:
            raise ValueError("batch_num_slots must be > 0")
        self._write_attr(
            self._dev / "batch_num_slots",
            str(num_slots),
        )

    def get_batch_num_slots(self) -> int:
        raw = self._read_attr(self._dev / "batch_num_slots")
        return int(raw.strip())

    def get_batch_ready_count(self) -> int:
        raw = self._read_attr(self._dev / "batch_ready_count")
        return int(raw.strip())

    def get_batch_sequence(self) -> int:
        raw = self._read_attr(self._dev / "batch_sequence")
        return int(raw.strip())

    def write_batch_input_buffer(self, data: List[List[int]]) -> None:
        current_mode = self.get_driver_mode()
        if current_mode != QSimDriverMode.STREAM:
            raise RuntimeError(
                f"write_batch_input_buffer requires STREAM mode, but driver is in {current_mode.name} mode"
            )
        
        buffer_size = self.get_batch_buffer_size()
        if len(data) != buffer_size:
            raise ValueError(
                f"Data must contain exactly {buffer_size} samples, got {len(data)}"
            )
        
        flattened = []
        for i, sample in enumerate(data):
            if len(sample) != 4:
                raise ValueError(f"Sample {i} must have 4 channel values, got {len(sample)}")
            for ch, value in enumerate(sample):
                if not isinstance(value, int) or value < 0 or value > 65535:
                    raise ValueError(
                        f"Sample {i}, channel {ch}: value must be u16 (0-65535), got {value}"
                    )
                flattened.extend([value & 0xFF, (value >> 8) & 0xFF])
        
        buffer_path = self._dev / "batch_input_buffer"
        try:
            with open(buffer_path, "wb") as f:
                f.write(bytes(flattened))
        except OSError as e:
            if e.errno == 11:
                raise RuntimeError(
                    "All buffer slots are full. Read some buffers first or increase batch_num_slots."
                ) from e
            elif e.errno == 22:
                raise ValueError(
                    "Invalid buffer data or driver not in correct mode"
                ) from e
            else:
                raise RuntimeError(f"Failed to write batch input buffer: {e}") from e

    def read_batch_output_buffer(self) -> List[List[int]]:
        current_mode = self.get_driver_mode()
        if current_mode != QSimDriverMode.STREAM:
            raise RuntimeError(
                f"read_batch_output_buffer requires STREAM mode, but driver is in {current_mode.name} mode"
            )
        
        buffer_size = self.get_batch_buffer_size()
        expected_bytes = buffer_size * 12 * 2
        
        buffer_path = self._dev / "batch_output_buffer"
        try:
            with open(buffer_path, "rb") as f:
                data = f.read(expected_bytes)
        except OSError as e:
            if e.errno == 11:
                raise RuntimeError(
                    "No buffers are ready to read. Write some buffers first."
                ) from e
            elif e.errno == 22:
                raise RuntimeError(
                    "Invalid buffer state or driver not in correct mode"
                ) from e
            else:
                raise RuntimeError(f"Failed to read batch output buffer: {e}") from e
        
        if len(data) != expected_bytes:
            raise RuntimeError(
                f"Expected {expected_bytes} bytes, got {len(data)}"
            )
        
        samples = []
        for i in range(buffer_size):
            sample = []
            for j in range(12):
                offset = (i * 12 + j) * 2
                value = int.from_bytes(data[offset:offset+2], byteorder='little', signed=False)
                sample.append(value)
            samples.append(sample)
        
        return samples

    def _out_attr(self, chan: int) -> pathlib.Path:
        target = self._dac_dev or self._dev
        return target / "out_voltage{}_dac_raw".format(chan)

    def _adc_attr(self, chan: int) -> pathlib.Path:
        return self._dev / "in_voltage{}_adc_raw".format(chan)

    def _loopback_attr(self, chan: int) -> pathlib.Path:
        return self._dev / "in_voltage{}_loopback_raw".format(chan)

    def write_dac(
        self,
        value: int | List[int] | np.ndarray,
        channel: int | None = None,
    ) -> None:
        if isinstance(value, (list, tuple)):
            value = np.array(value, dtype=np.int32)
        
        if isinstance(value, np.ndarray):
            value = np.asarray(value, dtype=np.int32)
            
            if value.ndim == 0:
                value = int(value.item())
            elif value.ndim == 1:
                if len(value) != 4:
                    raise ValueError(f"value array must have exactly 4 elements, got {len(value)}")
                if channel is not None:
                    raise ValueError("channel parameter cannot be used when value is an array")
                for ch, val in enumerate(value):
                    self._write_attr(self._out_attr(ch), str(int(val)))
                return
            elif value.ndim == 2:
                if value.shape[1] != 4:
                    raise ValueError(f"value array must have 4 columns, got {value.shape[1]}")
                if channel is not None:
                    raise ValueError("channel parameter cannot be used when value is a 2D array")
                for frame in value:
                    for ch, val in enumerate(frame):
                        self._write_attr(self._out_attr(ch), str(int(val)))
                return
            else:
                raise ValueError(f"value array must be 1D (shape 4,) or 2D (N, 4), got shape {value.shape}")
        
        if isinstance(value, int):
            if channel is None:
                for ch in range(4):
                    self._write_attr(self._out_attr(ch), str(value))
            else:
                if channel < 0 or channel >= 4:
                    raise ValueError(f"channel must be 0-3, got {channel}")
                self._write_attr(self._out_attr(channel), str(value))
        else:
            raise TypeError(f"value must be int, List[int], or np.ndarray, got {type(value).__name__}")

    def read_timestamp(self) -> int:
        raw = self._read_attr(self._dev / "timestamp")
        return int(raw.strip())

    def read_dac(self, channel: int | None = None, include_timestamp: bool = False) -> float | np.ndarray | tuple:
        timestamp_ns = None
        if include_timestamp:
            timestamp_ns = self.read_timestamp()
        
        if channel is None:
            values = [float(int(self._read_attr(self._out_attr(ch)))) for ch in range(4)]
            result = np.array(values, dtype=np.float64)
        else:
            if channel < 0 or channel >= 4:
                raise ValueError(f"channel must be 0-3, got {channel}")
            raw = self._read_attr(self._out_attr(channel))
            result = float(int(raw))
        
        if include_timestamp:
            return (result, float(timestamp_ns))
        return result

    def read_adc(self, channel: int | None = None, include_timestamp: bool = False) -> float | np.ndarray | tuple:
        timestamp_ns = None
        if include_timestamp:
            timestamp_ns = self.read_timestamp()
        
        if channel is None:
            values = [float(int(self._read_attr(self._adc_attr(ch)))) for ch in range(4)]
            result = np.array(values, dtype=np.float64)
        else:
            if channel < 0 or channel >= 4:
                raise ValueError(f"channel must be 0-3, got {channel}")
            raw = self._read_attr(self._adc_attr(channel))
            result = float(int(raw))
        
        if include_timestamp:
            return (result, float(timestamp_ns))
        return result

    def read_loopback(self, channel: int | None = None, include_timestamp: bool = False) -> float | np.ndarray | tuple:
        timestamp_ns = None
        if include_timestamp:
            timestamp_ns = self.read_timestamp()
        
        if channel is None:
            values = [float(int(self._read_attr(self._loopback_attr(ch)))) for ch in range(4)]
            result = np.array(values, dtype=np.float64)
        else:
            if channel < 0 or channel >= 4:
                raise ValueError(f"channel must be 0-3, got {channel}")
            raw = self._read_attr(self._loopback_attr(channel))
            result = float(int(raw))
        
        if include_timestamp:
            return (result, float(timestamp_ns))
        return result

    def set_buffer_length(self, samples: int) -> None:
        if samples <= 0:
            raise ValueError("samples must be positive")
        self._write_attr(self._dev / "buffer_len_samples", str(samples))

    def get_buffer_length(self) -> int:
        raw = self._read_attr(self._dev / "buffer_len_samples")
        return int(raw.strip())

    def get_buffer_overflow_count(self) -> int:
        raw = self._read_attr(self._dev / "buffer_overflow_count")
        return int(raw.strip())

    def set_buffer_watermark(self, samples: int) -> None:
        if samples < 0:
            raise ValueError("watermark must be non-negative")
        self._write_attr(self._dev / "buffer_watermark", str(samples))

    def get_buffer_watermark(self) -> int:
        raw = self._read_attr(self._dev / "buffer_watermark")
        return int(raw.strip())

    def get_buffer_watermark_hits(self) -> int:
        raw = self._read_attr(self._dev / "buffer_watermark_hits")
        return int(raw.strip())

    def set_resample_mode(self, mode: int) -> None:
        if mode not in [0, 1]:
            raise ValueError(f"resample_mode must be 0 (hold) or 1 (linear), got {mode}")
        self._write_attr(self._dev / "resample_mode", str(mode))

    def get_resample_mode(self) -> int:
        raw = self._read_attr(self._dev / "resample_mode")
        return int(raw.strip())

    def set_timer_period_ns(self, period_ns: int) -> None:
        if period_ns <= 0:
            raise ValueError("period_ns must be positive")
        self._write_attr(self._dev / "timer_period_ns", str(period_ns))

    def get_timer_period_ns(self) -> int:
        raw = self._read_attr(self._dev / "timer_period_ns")
        return int(raw.strip())

    def set_timer_enable(self, enable: bool) -> None:
        val = "1" if enable else "0"
        self._write_attr(self._dev / "timer_enable", val)

    def get_timer_enable(self) -> bool:
        raw = self._read_attr(self._dev / "timer_enable")
        return int(raw.strip()) != 0

    def set_ext_trigger_enable(self, enable: bool) -> None:
        val = "1" if enable else "0"
        self._write_attr(self._dev / "ext_trigger_enable", val)

    def get_ext_trigger_enable(self) -> bool:
        raw = self._read_attr(self._dev / "ext_trigger_enable")
        return int(raw.strip()) != 0

    def fire_ext_trigger(self) -> None:
        self._write_attr(self._dev / "ext_trigger_fire", "1")

    def set_pattern_length(self, length: int) -> None:
        if length < 0:
            raise ValueError("pattern_length must be non-negative")
        self._write_attr(self._dev / "pattern_length", str(length))

    def get_pattern_length(self) -> int:
        raw = self._read_attr(self._dev / "pattern_length")
        return int(raw.strip())

    def set_pattern_repeat(self, repeat: int) -> None:
        if repeat < 0:
            raise ValueError("pattern_repeat must be non-negative")
        self._write_attr(self._dev / "pattern_repeat", str(repeat))

    def get_pattern_repeat(self) -> int:
        raw = self._read_attr(self._dev / "pattern_repeat")
        return int(raw.strip())

    def upload_pattern(self, pattern_data: bytes) -> None:
        self._write_attr_binary(self._dev / "pattern_upload", pattern_data)

    def set_quantum_decay_time_ns(self, decay_ns: int) -> None:
        if decay_ns < 0:
            raise ValueError("decay_ns must be non-negative")
        self._write_attr(self._dev / "quantum_decay_time_ns", str(decay_ns))

    def get_quantum_decay_time_ns(self) -> int:
        raw = self._read_attr(self._dev / "quantum_decay_time_ns")
        return int(raw.strip())

    def set_quantum_noise_level(self, level: int) -> None:
        if level < 0 or level > 4095:
            raise ValueError("quantum_noise_level must be 0-4095")
        self._write_attr(self._dev / "quantum_noise_level", str(level))

    def get_quantum_noise_level(self) -> int:
        raw = self._read_attr(self._dev / "quantum_noise_level")
        return int(raw.strip())

    def request_sync_start(self) -> None:
        self._write_attr(self._dev / "sync_start", "1")

    def set_capture_samples(self, samples: int) -> None:
        if samples < 0:
            raise ValueError("capture_samples must be non-negative")
        self._write_attr(self._dev / "capture_samples", str(samples))

    def get_capture_samples(self) -> int:
        raw = self._read_attr(self._dev / "capture_samples")
        return int(raw.strip())

    def get_capture_count(self) -> int:
        raw = self._read_attr(self._dev / "capture_count")
        return int(raw.strip())

    def get_capture_active(self) -> bool:
        raw = self._read_attr(self._dev / "capture_active")
        return int(raw.strip()) != 0

    @staticmethod
    def _write_attr_binary(path: pathlib.Path, data: bytes) -> None:
        logger.debug("Writing %d bytes to %s", len(data), path)
        with open(path, "wb") as f:
            f.write(data)

    def enable_buffer(self, enable: bool = True) -> None:
        val = "1" if enable else "0"
        self._write_attr(self._dev / "buffer" / "enable", val)
        self._buffer_enabled = enable

    def set_current_trigger(self, trigger_name: str | None) -> None:
        name = trigger_name if trigger_name is not None else ""
        self._write_attr(self._dev / "trigger" / "current_trigger", name)

    def fire_trigger(self) -> None:
        self._write_attr(self._dev / "trigger_fire", "1")

    def read_buffer(self, frames: int) -> tuple[np.ndarray, np.ndarray]:
        if frames <= 0:
            raise ValueError("frames must be positive")

        scan_bytes = (12 * 2) + 8
        total = frames * scan_bytes
        try:
            with open(self._devnode, "rb") as f:
                raw = np.fromfile(f, dtype=np.uint8, count=total)
        except FileNotFoundError:
            raise RuntimeError(
                f"Buffer device {self._devnode} not found. "
                "Is buffer enabled? Try enable_buffer() first."
            )
        if raw.size != total:
            raise RuntimeError(f"short read from buffer (got {raw.size} bytes, expected {total})")
        raw = raw.reshape((frames, scan_bytes))
        data = raw[:, :24].view(np.uint16).reshape((frames, 12))
        ts = raw[:, 24:].view(np.uint64).reshape((frames,))
        return data, ts

    def _process_samples_single(
        self,
        samples: np.ndarray,
        include_dac: bool = True,
        include_loopback: bool = True,
        include_adc: bool = True,
        include_timestamp: bool = True,
    ) -> np.ndarray:
        if not (include_dac or include_loopback or include_adc or include_timestamp):
            raise ValueError(
                "At least one of include_dac, include_loopback, include_adc, or include_timestamp must be True"
            )
        
        current_mode = self.get_driver_mode()
        if current_mode != QSimDriverMode.SINGLE:
            raise RuntimeError(
                f"process_samples_single requires SINGLE mode, but driver is in {current_mode.name} mode"
            )
        
        samples = np.asarray(samples, dtype=np.int32)
        
        if samples.ndim != 2:
            raise ValueError(f"samples must be 2D array (N, 4) or (N, 1), got shape {samples.shape}")
        if samples.shape[1] == 1:
            samples = np.broadcast_to(samples, (samples.shape[0], 4))
        elif samples.shape[1] != 4:
            raise ValueError(f"samples must have 1 or 4 columns (channels), got {samples.shape[1]}")
        
        num_samples = samples.shape[0]
        
        num_columns = 0
        if include_dac:
            num_columns += 4
        if include_loopback:
            num_columns += 4
        if include_adc:
            num_columns += 4
        if include_timestamp:
            num_columns += 1
        
        results = np.zeros((num_samples, num_columns), dtype=np.float64)
        
        for i in range(num_samples):
            self.write_dac(samples[i, :])
            self.trigger_process_scan()
            
            col_idx = 0
            
            if include_dac:
                dac_read = self.read_dac()
                results[i, col_idx:col_idx+4] = dac_read.astype(results.dtype)
                col_idx += 4
            
            if include_loopback:
                loopback_read = self.read_loopback()
                results[i, col_idx:col_idx+4] = loopback_read.astype(results.dtype)
                col_idx += 4
            
            if include_adc:
                adc_read = self.read_adc()
                results[i, col_idx:col_idx+4] = adc_read.astype(results.dtype)
                col_idx += 4
            
            if include_timestamp:
                timestamp_ns = self.read_timestamp()
                results[i, col_idx] = float(timestamp_ns)
                col_idx += 1
        
        return results

    def _process_samples_buffered(
        self,
        samples: np.ndarray,
        include_dac: bool = True,
        include_loopback: bool = True,
        include_adc: bool = True,
        include_timestamp: bool = True,
    ) -> np.ndarray:
        if not (include_dac or include_loopback or include_adc or include_timestamp):
            raise ValueError(
                "At least one of include_dac, include_loopback, include_adc, or include_timestamp must be True"
            )
        
        samples = np.asarray(samples, dtype=np.int32)
        
        if samples.ndim != 2:
            raise ValueError(f"samples must be 2D array (N, 4) or (N, 1), got shape {samples.shape}")
        if samples.shape[1] == 1:
            samples = np.broadcast_to(samples, (samples.shape[0], 4))
        elif samples.shape[1] != 4:
            raise ValueError(f"samples must have 1 or 4 columns (channels), got {samples.shape[1]}")
        
        num_samples = samples.shape[0]
        
        buffer_was_enabled = self._buffer_enabled
        try:
            if not buffer_was_enabled:
                self.enable_buffer()
            
            for i in range(num_samples):
                self.write_dac(samples[i, :])
                current_mode = self.get_driver_mode()
                if current_mode == QSimDriverMode.SINGLE:
                    self.trigger_process_scan()
            
            buffer_samples = self.read_buffer_samples(num_samples)
            
            num_columns = 0
            if include_dac:
                num_columns += 4
            if include_loopback:
                num_columns += 4
            if include_adc:
                num_columns += 4
            if include_timestamp:
                num_columns += 1
            
            results = np.zeros((num_samples, num_columns), dtype=np.float64)
            
            for i, (timestamp_ns, values) in enumerate(buffer_samples):
                if len(values) != 12:
                    raise RuntimeError(f"Buffer sample {i} has {len(values)} values, expected 12")
                
                col_idx = 0
                
                if include_dac:
                    results[i, col_idx:col_idx+4] = np.array(values[0:4], dtype=np.float64)
                    col_idx += 4
                
                if include_loopback:
                    results[i, col_idx:col_idx+4] = np.array(values[4:8], dtype=np.float64)
                    col_idx += 4
                
                if include_adc:
                    results[i, col_idx:col_idx+4] = np.array(values[8:12], dtype=np.float64)
                    col_idx += 4
                
                if include_timestamp:
                    results[i, col_idx] = float(timestamp_ns)
                    col_idx += 1
            
            return results
            
        finally:
            if not buffer_was_enabled:
                self.disable_buffer()

    def process_samples(
        self,
        samples: np.ndarray,
        include_dac: bool = True,
        include_loopback: bool = True,
        include_adc: bool = True,
        include_timestamp: bool = True,
        **kwargs,
    ) -> np.ndarray:
        params = dict(
            include_dac=include_dac,
            include_loopback=include_loopback,
            include_adc=include_adc,
            include_timestamp=include_timestamp,
        )
        params.update(kwargs)

        is_buffer_backend = (
            self._backend == QSimBackend.KFIFO
            or self._backend == QSimBackend.KFIFO.value
            or self._backend == QSimBackend.DMA
            or self._backend == QSimBackend.DMA.value
        )

        if is_buffer_backend:
            return self._process_samples_buffered(samples, **params)
        return self._process_samples_single(samples, **params)

    def run_loopback_sequence(
            self,
            samples: Iterable[int],
            chan: int = 0,
    ) -> List[int]:
        results: List[int] = []
        out_attr = self._out_attr(chan)
        in_attr = self._adc_attr(chan)

        for idx, value in enumerate(samples):
            self._write_attr(out_attr, str(value))
            raw = self._read_attr(in_attr)
            try:
                out_val = int(raw)
            except ValueError as exc:
                logger.error(
                    "Failed to parse ADC value %r at index %d: %s",
                    raw,
                    idx,
                    exc,
                )
                raise
            results.append(out_val)

        logger.info(
            "Loopback wrote %d samples on channel %d",
            len(results),
            chan,
        )
        return results

    def run_multichannel_loopback(
            self,
            channel_samples: Sequence[Sequence[int]],
    ) -> List[List[int]]:
        nch = len(channel_samples)
        if nch == 0:
            raise ValueError("Need at least one channel.")

        nsamples = len(channel_samples[0])
        for ch, seq in enumerate(channel_samples):
            if len(seq) != nsamples:
                raise ValueError(
                    "Channel {} length mismatch: {} != {}".format(
                        ch,
                        len(seq),
                        nsamples,
                    )
                )

        out_attrs = [self._out_attr(ch) for ch in range(nch)]
        in_attrs = [self._adc_attr(ch) for ch in range(nch)]

        outputs: List[List[int]] = [[] for _ in range(nch)]

        for i in range(nsamples):
            for ch in range(nch):
                self._write_attr(out_attrs[ch], str(channel_samples[ch][i]))
            for ch in range(nch):
                raw = self._read_attr(in_attrs[ch])
                try:
                    val = int(raw)
                except ValueError as exc:
                    logger.error(
                        "Failed to parse ADC value %r at sample %d ch %d: %s",
                        raw,
                        i,
                        ch,
                        exc,
                    )
                    raise
                outputs[ch].append(val)

        logger.info(
            "Multichannel loopback wrote %d samples on %d channels",
            nsamples,
            nch,
        )
        return outputs

def module_loaded() -> bool:
    return pathlib.Path("/sys/module/qsim").is_dir()


def device_loaded(name: str = "qsim0") -> bool:
    base = pathlib.Path("/sys/bus/iio/devices")
    for dev in base.glob("iio:device*"):
        try:
            dev_name = (dev / "name").read_text().strip()
        except FileNotFoundError:
            continue
        if dev_name == name:
            return True
    return False


def load_module(backend: QSimBackend = QSimBackend.KFIFO) -> None:
    if module_loaded():
        logger.info("qsim module already loaded; verifying configfs type exists")
        max_wait = 2.0
        wait_interval = 0.1
        waited = 0.0
        while not QSIM_TYPE_ROOT.exists() and waited < max_wait:
            time.sleep(wait_interval)
            waited += wait_interval
        if not QSIM_TYPE_ROOT.exists():
            logger.warning(
                "qsim module loaded but configfs type not found, reloading module"
            )
            unload_module()
            time.sleep(0.1)
        else:
            return
    
    cmd = ["sudo", "modprobe", "qsim", f"backend={backend.value}"]
    logger.info("Loading qsim module: %s", " ".join(cmd))
    subprocess.run(cmd, check=True)
    max_wait = 3.0
    wait_interval = 0.1
    waited = 0.0
    while not QSIM_TYPE_ROOT.exists() and waited < max_wait:
        time.sleep(wait_interval)
        waited += wait_interval
    
    if not QSIM_TYPE_ROOT.exists():
        raise RuntimeError(
            f"qsim configfs type not found at {QSIM_TYPE_ROOT} after loading module. "
            "Module may have failed to register properly."
        )


def unload_module() -> None:
    cmd = ["sudo", "modprobe", "-r", "qsim"]
    logger.info("Unloading qsim module: %s", " ".join(cmd))
    subprocess.run(cmd, check=False, capture_output=True)
    subprocess.run(["sudo", "dmesg", "-C"], check=False, capture_output=True)

def _ensure_configfs_mounted() -> None:
    if not CONFIGFS_ROOT.exists():
        logger.warning("configfs root %s does not exist", CONFIGFS_ROOT)
        return

    result = subprocess.run(
        ["mountpoint", "-q", str(CONFIGFS_ROOT)],
        check=False,
    )
    if result.returncode != 0:
        logger.info("Mounting configfs at %s", CONFIGFS_ROOT)
        subprocess.run(
            ["mount", "-t", "configfs", "configfs", str(CONFIGFS_ROOT)],
            check=False,
        )


def _reset_qsim_configfs_instances() -> None:
    if not QSIM_TYPE_ROOT.is_dir():
        return

    for inst in QSIM_TYPE_ROOT.iterdir():
        if not inst.is_dir():
            continue

        try:
            subprocess.run(
                ["sudo", "rmdir", str(inst)],
                check=False,
                capture_output=True,
            )
        except Exception as exc:
            logger.warning(
                "Failed to remove configfs instance %s: %s",
                inst,
                exc,
            )

CONFIGFS_ROOT = pathlib.Path("/sys/kernel/config")
QSIM_TYPE_ROOT = CONFIGFS_ROOT / "iio" / "devices" / "qsim"

def _create_qsim_instance(name: str = "qsim0") -> None:
    _ensure_configfs_mounted()

    iio_root = CONFIGFS_ROOT / "iio" / "devices"
    if not iio_root.exists():
        raise RuntimeError("configfs IIO support not available (CONFIG_IIO_CONFIGFS missing)")

    qsim_type_dir = QSIM_TYPE_ROOT
    max_wait = 3.0
    wait_interval = 0.1
    waited = 0.0
    while not qsim_type_dir.exists() and waited < max_wait:
        time.sleep(wait_interval)
        waited += wait_interval
        if not module_loaded():
            raise RuntimeError(
                f"qsim module is not loaded. Cannot create configfs instance. "
                "Try: sudo modprobe qsim"
            )
    
    if not qsim_type_dir.exists():
        module_status = "loaded" if module_loaded() else "not loaded"
        configfs_mounted = CONFIGFS_ROOT.exists() and CONFIGFS_ROOT.is_dir()
        iio_devices_exists = (CONFIGFS_ROOT / "iio" / "devices").exists()
        raise RuntimeError(
            f"qsim configfs type not found at {qsim_type_dir} after {waited}s. "
            f"Module status: {module_status}, "
            f"Configfs mounted: {configfs_mounted}, "
            f"IIO devices dir exists: {iio_devices_exists}. "
            "Try: sudo modprobe qsim"
        )

    cfg_dir = qsim_type_dir / name
    
    if cfg_dir.exists():
        logger.info("qsim instance %s already exists", name)
    else:
        max_retries = 3
        retry_delay = 0.2
        last_exc = None
        
        for attempt in range(max_retries):
            if not qsim_type_dir.exists():
                logger.warning(
                    "qsim type directory disappeared before mkdir attempt %d/%d, waiting for it to reappear...",
                    attempt + 1,
                    max_retries,
                )
                parent_wait_max = 2.0
                parent_wait_interval = 0.1
                parent_waited = 0.0
                while not qsim_type_dir.exists() and parent_waited < parent_wait_max:
                    time.sleep(parent_wait_interval)
                    parent_waited += parent_wait_interval
                    if not module_loaded():
                        raise RuntimeError(
                            "qsim module was unloaded while creating instance. "
                            "Cannot create configfs instance."
                        )
                
                if not qsim_type_dir.exists():
                    logger.error(
                        "qsim type directory did not reappear after %fs",
                        parent_waited,
                    )
                    time.sleep(retry_delay)
                    continue
            
            try:
                result = subprocess.run(
                    ["sudo", "mkdir", str(cfg_dir)],
                    check=True,
                    capture_output=True,
                    text=True,
                )
                logger.info("Created qsim instance %s", name)
                break
            except subprocess.CalledProcessError as exc:
                last_exc = exc
                error_msg = exc.stderr if exc.stderr else str(exc)
                if cfg_dir.exists():
                    logger.info("qsim instance %s exists (created despite error)", name)
                    break
                
                if attempt < max_retries - 1:
                    logger.warning(
                        "Failed to create qsim instance (attempt %d/%d): %s, retrying...",
                        attempt + 1,
                        max_retries,
                        error_msg,
                    )
                    time.sleep(retry_delay)
                else:
                    logger.error(
                        "Failed to create qsim instance dir %s after %d attempts: %s (stdout: %s)",
                        cfg_dir,
                        max_retries,
                        error_msg,
                        exc.stdout if exc.stdout else "",
                    )
        
        if not cfg_dir.exists() and last_exc is not None:
            error_msg = last_exc.stderr if last_exc.stderr else str(last_exc)
            raise RuntimeError(f"Failed to create qsim instance after {max_retries} attempts: {error_msg}") from last_exc

    max_wait = 2.0
    wait_interval = 0.1
    waited = 0.0
    device_found = False
    
    base = pathlib.Path("/sys/bus/iio/devices")
    while waited < max_wait:
        for dev in base.glob("iio:device*"):
            if dev.is_dir():
                try:
                    if (dev / "name").exists():
                        dev_name = (dev / "name").read_text().strip()
                        if dev_name == name:
                            logger.info("Verified qsim instance %s at %s", name, dev)
                            device_found = True
                            break
                except (FileNotFoundError, OSError):
                    continue
        if device_found:
            break
        time.sleep(wait_interval)
        waited += wait_interval
    
    if not device_found:
        devices = list(base.glob("iio:device*"))
        device_names = []
        for dev in devices:
            try:
                if (dev / "name").exists():
                    device_names.append((dev / "name").read_text().strip())
            except (FileNotFoundError, OSError):
                pass
        logger.warning(
            "Device '%s' not found after %fs. Available devices: %s (names: %s)",
            name,
            waited,
            devices,
            device_names,
        )
        raise RuntimeError(
            f"qsim instance '{name}' device not found in /sys/bus/iio/devices after {waited}s. "
            f"Available device names: {device_names}"
        )

def reload_qsim(backend: QSimBackend = QSimBackend.KFIFO, instance_name: str = "qsim0") -> None:
    _reset_qsim_configfs_instances()
    unload_module()
    time.sleep(0.1)
    load_module(backend=backend)
    _create_qsim_instance(instance_name)

    
@contextlib.contextmanager
def session(backend: QSimBackend = QSimBackend.KFIFO, name: str = "qsim0"):
    _ensure_configfs_mounted()
    _reset_qsim_configfs_instances()

    if module_loaded():
        unload_module()
        time.sleep(0.1)
    load_module(backend=backend)
    _create_qsim_instance(name)

    qsim = QSim(name=name, backend=backend)
    try:
        yield qsim
    finally:
        try:
            _reset_qsim_configfs_instances()
        except Exception as exc:
            logger.warning("Failed to reset configfs instances in cleanup: %s", exc)
        try:
            if module_loaded():
                unload_module()
        except Exception as exc:
            logger.warning("Failed to unload qsim module in cleanup: %s", exc)

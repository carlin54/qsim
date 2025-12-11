#!/usr/bin/env python3
from __future__ import annotations

import logging
import pytest
from python import qsim

logger = logging.getLogger(__name__)
logging.basicConfig(level=logging.INFO)


def test_qsim_sample_rate_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for target_hz in [1, 10, 100, 1_000, 10_000, 100_000, 1_000_000]:
            device.set_sample_rate(target_hz)
            read_back = device.get_sample_rate()

            logger.info(
                "Sample rate round-trip: set=%d Hz read_back=%d Hz",
                target_hz,
                read_back,
            )
            assert read_back == target_hz


def test_qsim_loopback_delay_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for delay in [0, 1, 8, 16, 32, 64]:
            device.set_loopback_delay(delay)
            read_back = device.get_loopback_delay()

            logger.info(
                "Loopback delay round-trip: set=%d samples read_back=%d samples",
                delay,
                read_back,
            )
            assert read_back == delay


def test_qsim_loopback_gain_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for gain_milli in [500, 1000, 1500, 2000]:
            device.set_loopback_gain_milli(gain_milli)
            read_back = device.get_loopback_gain_milli()

            logger.info(
                "Loopback gain round-trip: set=%d milli read_back=%d milli",
                gain_milli,
                read_back,
            )
            assert read_back == gain_milli


def test_qsim_loopback_noise_snr_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for snr_db in [0, 6, 12, 24, 48, 96]:
            device.set_loopback_noise_snr_db(snr_db)
            read_back = device.get_loopback_noise_snr_db()

            logger.info(
                "Loopback noise SNR round-trip: set=%d dB read_back=%d dB",
                snr_db,
                read_back,
            )
            assert read_back == snr_db


def test_qsim_ramp_freq_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for freq_hz in [0, 1, 10, 100, 1_000, 10_000, 100_000]:
            device.set_ramp_freq(freq_hz)
            read_back = device.get_ramp_freq()

            logger.info(
                "Ramp frequency round-trip: set=%d Hz read_back=%d Hz",
                freq_hz,
                read_back,
            )
            assert read_back == freq_hz


def test_qsim_sine_freq_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for freq_hz in [0, 1, 10, 100, 1_000, 10_000, 100_000]:
            device.set_sine_freq(freq_hz)
            read_back = device.get_sine_freq()

            logger.info(
                "Sine frequency round-trip: set=%d Hz read_back=%d Hz",
                freq_hz,
                read_back,
            )
            assert read_back == freq_hz


def test_qsim_adc_gain_milli_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for gain_milli in [500, 1000, 1500, 2000]:
            device.set_adc_gain_milli(gain_milli)
            read_back = device.get_adc_gain_milli()

            logger.info(
                "ADC gain round-trip: set=%d milli read_back=%d milli",
                gain_milli,
                read_back,
            )
            assert read_back == gain_milli


def test_qsim_adc_offset_lsb_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for offset_lsb in [-100, -50, 0, 50, 100]:
            device.set_adc_offset_lsb(offset_lsb)
            read_back = device.get_adc_offset_lsb()

            logger.info(
                "ADC offset round-trip: set=%d LSB read_back=%d LSB",
                offset_lsb,
                read_back,
            )
            assert read_back == offset_lsb


def test_qsim_adc_noise_snr_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for snr_db in [0, 6, 12, 24, 48, 96]:
            device.set_adc_noise_snr_db(snr_db)
            read_back = device.get_adc_noise_snr_db()

            logger.info(
                "ADC noise SNR round-trip: set=%d dB read_back=%d dB",
                snr_db,
                read_back,
            )
            assert read_back == snr_db


def test_qsim_adc_lsb_step_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for lsb_step in [1, 2, 4, 8, 16, 32]:
            device.set_adc_lsb_step(lsb_step)
            read_back = device.get_adc_lsb_step()

            logger.info(
                "ADC LSB step round-trip: set=%d LSB read_back=%d LSB",
                lsb_step,
                read_back,
            )
            assert read_back == lsb_step


def test_qsim_mode_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for mode in [qsim.QSimMode.LOOPBACK, qsim.QSimMode.RAMP, 
                     qsim.QSimMode.SINE, qsim.QSimMode.QUANTUM,
                     qsim.QSimMode.PATTERN, qsim.QSimMode.QUANTUM_RESP]:
            device.set_mode(mode, channel=0)
            read_back = device.get_mode(channel=0)

            logger.info(
                "Mode round-trip channel=0: set=%s read_back=%s",
                mode,
                read_back,
            )
            assert read_back == mode
        
        device.set_mode(qsim.QSimMode.LOOPBACK, channel=0)
        device.set_mode(qsim.QSimMode.RAMP, channel=1)
        device.set_mode(qsim.QSimMode.SINE, channel=2)
        device.set_mode(qsim.QSimMode.QUANTUM, channel=3)
        
        assert device.get_mode(channel=0) == qsim.QSimMode.LOOPBACK
        assert device.get_mode(channel=1) == qsim.QSimMode.RAMP
        assert device.get_mode(channel=2) == qsim.QSimMode.SINE
        assert device.get_mode(channel=3) == qsim.QSimMode.QUANTUM
        
        logger.info(
            "Per-channel mode independence verified: ch0=%s ch1=%s ch2=%s ch3=%s",
            device.get_mode(channel=0),
            device.get_mode(channel=1),
            device.get_mode(channel=2),
            device.get_mode(channel=3),
        )


def test_qsim_timestamp_mode_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for mode in [0, 1]:
            device.set_timestamp_mode(mode)
            read_back = device.get_timestamp_mode()

            logger.info(
                "Timestamp mode round-trip: set=%d read_back=%d",
                mode,
                read_back,
            )
            assert read_back == mode


def test_qsim_driver_mode_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for mode in [qsim.QSimDriverMode.SINGLE, qsim.QSimDriverMode.STREAM, qsim.QSimDriverMode.DMA]:
            device.set_driver_mode(mode)
            read_back = device.get_driver_mode()

            logger.info(
                "Driver mode round-trip: set=%s (%d) read_back=%s (%d)",
                mode.name,
                mode.value,
                read_back.name,
                read_back.value,
            )
            assert read_back == mode
            assert read_back.value == mode.value


def test_qsim_batch_buffer_size_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.STREAM)
        
        for size in [100, 500, 1000, 2000, 5000]:
            device.set_batch_buffer_size(size)
            read_back = device.get_batch_buffer_size()

            logger.info(
                "Batch buffer size round-trip: set=%d read_back=%d",
                size,
                read_back,
            )
            assert read_back == size


def test_qsim_batch_num_slots_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.STREAM)
        
        device.set_batch_buffer_size(100)
        
        for num_slots in [1, 2, 4, 8, 16, 8, 4, 2, 1]:
            device.set_batch_num_slots(num_slots)
            read_back = device.get_batch_num_slots()

            logger.info(
                "Batch num slots round-trip: set=%d read_back=%d",
                num_slots,
                read_back,
            )
            assert read_back == num_slots


def test_qsim_batch_ready_count_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.STREAM)
        
        count = device.get_batch_ready_count()
        logger.info("Batch ready count: %d", count)
        assert isinstance(count, int)
        assert count >= 0


def test_qsim_batch_sequence_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.STREAM)
        
        sequence = device.get_batch_sequence()
        logger.info("Batch sequence: %d", sequence)
        assert isinstance(sequence, int)
        assert sequence >= 0


def test_qsim_resample_mode_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_sample_rate(1000000)
        device.set_adc_sample_rate(500000)
        
        for mode in [0, 1]:
            device.set_resample_mode(mode)
            read_back = device.get_resample_mode()
            
            logger.info(
                "Resample mode round-trip: set=%d read_back=%d",
                mode,
                read_back,
            )
            assert read_back == mode


def test_qsim_timer_period_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for period_ns in [1000, 10000, 100000, 1000000, 10000000]:
            device.set_timer_period_ns(period_ns)
            read_back = device.get_timer_period_ns()
            
            logger.info(
                "Timer period round-trip: set=%d ns read_back=%d ns",
                period_ns,
                read_back,
            )
            assert read_back == period_ns


def test_qsim_timer_enable_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for enable in [True, False, True]:
            device.set_timer_enable(enable)
            read_back = device.get_timer_enable()
            
            logger.info(
                "Timer enable round-trip: set=%s read_back=%s",
                enable,
                read_back,
            )
            assert read_back == enable


def test_qsim_ext_trigger_enable_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for enable in [True, False, True]:
            device.set_ext_trigger_enable(enable)
            read_back = device.get_ext_trigger_enable()
            
            logger.info(
                "External trigger enable round-trip: set=%s read_back=%s",
                enable,
                read_back,
            )
            assert read_back == enable


def test_qsim_buffer_watermark_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_buffer_length(10000)
        for watermark in [0, 1000, 5000, 9000]:
            device.set_buffer_watermark(watermark)
            read_back = device.get_buffer_watermark()
            
            logger.info(
                "Buffer watermark round-trip: set=%d read_back=%d",
                watermark,
                read_back,
            )
            assert read_back == watermark


def test_qsim_buffer_overflow_count_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        count = device.get_buffer_overflow_count()
        logger.info("Buffer overflow count: %d", count)
        assert isinstance(count, int)
        assert count >= 0


def test_qsim_buffer_watermark_hits_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        hits = device.get_buffer_watermark_hits()
        logger.info("Buffer watermark hits: %d", hits)
        assert isinstance(hits, int)
        assert hits >= 0


def test_qsim_pattern_length_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for length in [0, 10, 100, 1000]:
            device.set_pattern_length(length)
            read_back = device.get_pattern_length()
            
            logger.info(
                "Pattern length round-trip: set=%d read_back=%d",
                length,
                read_back,
            )
            assert read_back == length


def test_qsim_pattern_repeat_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for repeat in [0, 1, 2, 10, 100]:
            device.set_pattern_repeat(repeat)
            read_back = device.get_pattern_repeat()
            
            logger.info(
                "Pattern repeat round-trip: set=%d read_back=%d",
                repeat,
                read_back,
            )
            assert read_back == repeat


def test_qsim_quantum_decay_time_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for decay_ns in [0, 1000, 1000000, 1000000000]:
            device.set_quantum_decay_time_ns(decay_ns)
            read_back = device.get_quantum_decay_time_ns()
            
            logger.info(
                "Quantum decay time round-trip: set=%d ns read_back=%d ns",
                decay_ns,
                read_back,
            )
            assert read_back == decay_ns


def test_qsim_quantum_noise_level_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for level in [0, 100, 1000, 2048, 4095]:
            device.set_quantum_noise_level(level)
            read_back = device.get_quantum_noise_level()
            
            logger.info(
                "Quantum noise level round-trip: set=%d read_back=%d",
                level,
                read_back,
            )
            assert read_back == level


def test_qsim_capture_samples_roundtrip() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        for samples in [0, 10, 100, 1000, 10000]:
            device.set_capture_samples(samples)
            read_back = device.get_capture_samples()
            
            logger.info(
                "Capture samples round-trip: set=%d read_back=%d",
                samples,
                read_back,
            )
            assert read_back == samples


def test_qsim_capture_count_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        count = device.get_capture_count()
        logger.info("Capture count: %d", count)
        assert isinstance(count, int)
        assert count >= 0


def test_qsim_capture_active_readable() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        active = device.get_capture_active()
        logger.info("Capture active: %s", active)
        assert isinstance(active, bool)

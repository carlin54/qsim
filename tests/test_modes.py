#!/usr/bin/env python3
from __future__ import annotations

import logging
import pytest
import numpy as np
from python import qsim

logger = logging.getLogger(__name__)
logging.basicConfig(level=logging.INFO)


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_mode_set_get(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_mode(qsim.QSimMode.LOOPBACK, channel=0)
        device.set_mode(qsim.QSimMode.RAMP, channel=1)
        device.set_mode(qsim.QSimMode.SINE, channel=2)
        device.set_mode(qsim.QSimMode.QUANTUM, channel=3)
        
        assert device.get_mode(channel=0) == qsim.QSimMode.LOOPBACK
        assert device.get_mode(channel=1) == qsim.QSimMode.RAMP
        assert device.get_mode(channel=2) == qsim.QSimMode.SINE
        assert device.get_mode(channel=3) == qsim.QSimMode.QUANTUM
        
        device.set_mode(qsim.QSimMode.PATTERN, channel=0)
        assert device.get_mode(channel=0) == qsim.QSimMode.PATTERN
        
        device.set_mode(qsim.QSimMode.QUANTUM_RESP, channel=1)
        assert device.get_mode(channel=1) == qsim.QSimMode.QUANTUM_RESP
        
        logger.info(
            "Backend=%d per-channel modes verified: ch0=%s ch1=%s ch2=%s ch3=%s",
            backend,
            device.get_mode(channel=0),
            device.get_mode(channel=1),
            device.get_mode(channel=2),
            device.get_mode(channel=3),
        )

        device.set_mode(qsim.QSimMode.SINE, channel=0)
        assert device.get_mode(channel=0) == qsim.QSimMode.SINE
        
        device.set_mode(qsim.QSimMode.QUANTUM, channel=0)
        assert device.get_mode(channel=0) == qsim.QSimMode.QUANTUM


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_mode_loopback_output(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)

        device.set_mode(qsim.QSimMode.LOOPBACK, channel=0)
        device.write_dac(2000, channel=0)
        device.trigger_process_scan()
        adc_loopback = device.read_adc(channel=0)
        logger.info(
            "Backend=%d mode=loopback ch=0: DAC=2000 ADC=%d",
            backend,
            adc_loopback,
        )
        assert abs(adc_loopback - 2000) < 10, \
            f"Loopback mode: ADC should track DAC, got {adc_loopback}"


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_mode_ramp_output(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_sample_rate(10000)
        device.set_ramp_freq(1000)

        device.set_mode(qsim.QSimMode.RAMP, channel=0)
        ramp_samples = []
        for i in range(10):
            device.write_dac(0, channel=0)
            device.trigger_process_scan()
            ramp_samples.append(device.read_adc(channel=0))
        logger.info(
            "Backend=%d mode=ramp ch=0: samples=%s",
            backend,
            ramp_samples,
        )
        assert len(set(ramp_samples)) > 1, \
            f"Ramp mode should generate varying values, got {ramp_samples}"
        assert max(ramp_samples) > 0, \
            f"Ramp mode should generate non-zero values, got {ramp_samples}"


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_mode_sine_output(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_sample_rate(10000)
        device.set_sine_freq(1000)

        device.set_mode(qsim.QSimMode.SINE, channel=0)
        sine_samples = []
        for i in range(10):
            device.write_dac(0, channel=0)
            device.trigger_process_scan()
            sine_samples.append(device.read_adc(channel=0))
        logger.info(
            "Backend=%d mode=sine ch=0: samples=%s",
            backend,
            sine_samples,
        )
        assert len(set(sine_samples)) > 1, \
            f"Sine mode should generate varying values, got {sine_samples}"
        assert max(sine_samples) > 0, \
            f"Sine mode should generate non-zero values, got {sine_samples}"


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO, qsim.QSimBackend.DMA])
def test_qsim_mode_quantum_output(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)

        device.set_mode(qsim.QSimMode.QUANTUM, channel=0)
        quantum_samples = []
        for _ in range(8):
            device.write_dac(2000, channel=0)
            device.trigger_process_scan()
            quantum_samples.append(device.read_adc(channel=0))
        logger.info(
            "Backend=%d mode=quantum ch=0: samples=%s",
            backend,
            quantum_samples,
        )
        assert len(set(quantum_samples)) > 1, \
            f"Quantum mode should show variation across multiple writes, got {quantum_samples}"
        for sample in quantum_samples:
            assert abs(sample - 2000) < 50, \
                f"Quantum mode values should be close to input (2000), got {sample}"


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO])
def test_qsim_mode_pattern(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        
        pattern_len = 10
        device.set_pattern_length(pattern_len)
        assert device.get_pattern_length() == pattern_len
        
        device.set_pattern_repeat(2)
        assert device.get_pattern_repeat() == 2
        
        pattern_data = np.zeros((pattern_len, 4), dtype=np.uint16)
        for i in range(pattern_len):
            pattern_data[i, :] = [i * 100, i * 200, i * 300, i * 400]
        
        device.upload_pattern(pattern_data.tobytes())
        
        device.set_mode(qsim.QSimMode.PATTERN, channel=0)
        assert device.get_mode(channel=0) == qsim.QSimMode.PATTERN
        
        logger.info(
            "Backend=%d mode=pattern ch=0: pattern_length=%d pattern_repeat=%d",
            backend,
            pattern_len,
            2,
        )


@pytest.mark.parametrize("backend", [qsim.QSimBackend.NONE, qsim.QSimBackend.KFIFO])
def test_qsim_mode_quantum_response(backend: qsim.QSimBackend) -> None:
    with qsim.session(backend=backend, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        
        device.set_quantum_decay_time_ns(1000000)
        assert device.get_quantum_decay_time_ns() == 1000000
        
        device.set_quantum_noise_level(100)
        assert device.get_quantum_noise_level() == 100
        
        device.set_mode(qsim.QSimMode.QUANTUM_RESP, channel=0)
        assert device.get_mode(channel=0) == qsim.QSimMode.QUANTUM_RESP
        
        logger.info(
            "Backend=%d mode=quantum_resp ch=0: decay_time=%d ns noise_level=%d",
            backend,
            1000000,
            100,
        )

#!/usr/bin/env python3
from __future__ import annotations

import logging
import pytest
from python import qsim

logger = logging.getLogger(__name__)
logging.basicConfig(level=logging.INFO)


def test_qsim_adc_tracks_dac_lockstep() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)
        device.set_mode(qsim.QSimMode.LOOPBACK)

        test_vectors = [
            [0, 0, 0, 0],
            [1, 100, 1000, 4095],
            [123, 456, 789, 2048],
            [4095, 2048, 1024, 512],
        ]

        for dac_values in test_vectors:
            device.write_dac(dac_values)
            device.trigger_process_scan()
            adc_values = device.read_adc()

            logger.info(
                "Backend=1 lockstep: DAC=%s ADC=%s",
                dac_values,
                adc_values,
            )

            for ch in range(4):
                assert adc_values[ch] == dac_values[ch], \
                    f"Channel {ch} mismatch: DAC={dac_values[ch]} ADC={adc_values[ch]}"


def test_qsim_loopback_delay_behavior_lockstep() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(2)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)
        device.set_mode(qsim.QSimMode.LOOPBACK)
        
        device.write_dac(0)
        device.trigger_process_scan()
        device.write_dac(0)
        device.trigger_process_scan()

        test_vectors = [
            [10, 20, 30, 40],
            [50, 60, 70, 80],
            [90, 100, 110, 120],
            [130, 140, 150, 160],
        ]

        for i, dac_values in enumerate(test_vectors):
            device.write_dac(dac_values)
            device.trigger_process_scan()
            adc_values = device.read_adc()

            if i < 2:
                expected = [0, 0, 0, 0]
            else:
                expected = test_vectors[i - 2]

            logger.info(
                "Backend=1 delay=2 step=%d: DAC=%s ADC=%s expected=%s",
                i,
                dac_values,
                adc_values,
                expected,
            )

            for ch in range(4):
                assert adc_values[ch] == expected[ch], \
                    f"Channel {ch} mismatch at step {i}: DAC={dac_values[ch]} " \
                    f"ADC={adc_values[ch]} expected={expected[ch]}"


def test_qsim_loopback_gain_behavior_lockstep() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1500)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)
        device.set_mode(qsim.QSimMode.LOOPBACK)

        dac_values = [500, 1000, 2000, 3000]
        device.write_dac(dac_values)
        device.trigger_process_scan()

        adc_values = device.read_adc()
        expected = [min(4095, (val * 1500 + 500) // 1000) for val in dac_values]

        logger.info(
            "Backend=1 gain=1500 lockstep: DAC=%s ADC=%s expected=%s",
            dac_values,
            adc_values,
            expected,
        )

        for ch in range(4):
            assert adc_values[ch] == expected[ch], \
                f"Channel {ch} mismatch: DAC={dac_values[ch]} " \
                f"ADC={adc_values[ch]} expected={expected[ch]}"


def test_qsim_loopback_noise_behavior_lockstep() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(6)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)
        device.set_mode(qsim.QSimMode.LOOPBACK)

        dac_value = 2000
        device.write_dac(dac_value)

        all_samples = []
        for _ in range(8):
            device.write_dac(dac_value)
            device.trigger_process_scan()
            sample = device.read_adc()
            all_samples.append(sample)

        for ch in range(4):
            channel_samples = [s[ch] for s in all_samples]
            logger.info(
                "Backend=1 Channel=%d noise samples=%s min=%d max=%d",
                ch,
                channel_samples,
                min(channel_samples),
                max(channel_samples),
            )
            assert max(channel_samples) != min(channel_samples), \
                f"Channel {ch} shows no noise variation"


def test_qsim_all_channels_lockstep_comprehensive() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)
        device.set_mode(qsim.QSimMode.LOOPBACK)

        test_values = [100, 1000, 2000, 3000]
        device.write_dac(test_values)
        device.trigger_process_scan()

        loopback_values = device.read_loopback()
        adc_values = device.read_adc()

        logger.info(
            "Backend=1 lockstep comprehensive: DAC=%s Loopback=%s ADC=%s",
            test_values,
            loopback_values,
            adc_values,
        )

        for ch in range(4):
            assert loopback_values[ch] == test_values[ch], \
                f"Channel {ch} loopback mismatch: expected={test_values[ch]} got={loopback_values[ch]}"
            assert adc_values[ch] == test_values[ch], \
                f"Channel {ch} ADC mismatch: expected={test_values[ch]} got={adc_values[ch]}"


def test_qsim_adc_gain_behavior() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)

        device.set_adc_gain_milli(1500)
        dac_value = 1000
        device.write_dac(dac_value, channel=0)
        device.trigger_process_scan()
        adc_value = device.read_adc(channel=0)
        expected = min(4095, (dac_value * 1500 + 500) // 1000)

        logger.info(
            "Backend=1 ADC gain=1500: DAC=%d ADC=%d expected=%d",
            dac_value,
            adc_value,
            expected,
        )
        assert adc_value == expected, \
            f"ADC gain not applied correctly: expected={expected} got={adc_value}"


def test_qsim_adc_offset_behavior() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_noise_snr_db(0)
        device.set_adc_lsb_step(1)

        device.set_adc_offset_lsb(50)
        dac_value = 1000
        device.write_dac(dac_value, channel=0)
        device.trigger_process_scan()
        adc_value = device.read_adc(channel=0)
        expected = min(4095, dac_value + 50)

        logger.info(
            "Backend=1 ADC offset=50: DAC=%d ADC=%d expected=%d",
            dac_value,
            adc_value,
            expected,
        )
        assert adc_value == expected, \
            f"ADC offset not applied correctly: expected={expected} got={adc_value}"

        device.set_adc_offset_lsb(-50)
        device.write_dac(dac_value, channel=0)
        device.trigger_process_scan()
        adc_value = device.read_adc(channel=0)
        expected = max(0, dac_value - 50)

        logger.info(
            "Backend=1 ADC offset=-50: DAC=%d ADC=%d expected=%d",
            dac_value,
            adc_value,
            expected,
        )
        assert adc_value == expected, \
            f"ADC negative offset not applied correctly: expected={expected} got={adc_value}"


def test_qsim_adc_lsb_step_quantization() -> None:
    with qsim.session(backend=qsim.QSimBackend.KFIFO, name="qsim0") as device:
        device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
        device.set_loopback_delay(0)
        device.set_loopback_gain_milli(1000)
        device.set_loopback_noise_snr_db(0)
        device.set_adc_gain_milli(1000)
        device.set_adc_offset_lsb(0)
        device.set_adc_noise_snr_db(0)

        device.set_adc_lsb_step(4)
        dac_value = 1001
        device.write_dac(dac_value, channel=0)
        device.trigger_process_scan()
        adc_value = device.read_adc(channel=0)

        expected = ((dac_value + 2) // 4) * 4

        logger.info(
            "Backend=1 ADC lsb_step=4: DAC=%d ADC=%d expected=%d",
            dac_value,
            adc_value,
            expected,
        )
        assert adc_value == expected, \
            f"ADC quantization not applied correctly: expected={expected} got={adc_value}"
        assert adc_value % 4 == 0, \
            f"ADC value should be multiple of 4, got {adc_value}"

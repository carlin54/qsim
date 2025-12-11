#!/usr/bin/env python3
"""
QSim IIO Driver Example Plots

This script generates example plots demonstrating the QSim IIO driver.
Run with: sudo python3 examples/generate_plots.py

The script assumes the qsim module is loaded and device exists.
"""

import os
import sys
from pathlib import Path

# Ensure repo root is importable
REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT))

import numpy as np
import matplotlib.pyplot as plt
from python import qsim

# Plot styling (matching simulate_dac_adc.py)
plt.rcParams["figure.figsize"] = (12, 5)
plt.rcParams["axes.grid"] = True
plt.rcParams["font.size"] = 11

# Color scheme from simulate_dac_adc.py
COLORS = {
    'digital': '#2E86AB',
    'reconstructed': '#F18F01',
    'loopback': '#C73E1D',
    'adc': '#3A7D44',
    'reference': '#A23B72',
}

# Output directory
OUTPUT_DIR = Path(__file__).parent / 'rendered' / 'README_files'
OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

# Device configuration
DEVICE_NAME = "qsim0"
BACKEND = qsim.QSimBackend.NONE


def get_device():
    """Get a QSim device instance."""
    return qsim.QSim(name=DEVICE_NAME, backend=BACKEND)


def configure_unity_loopback(device):
    """Configure device for transparent unity-gain loopback."""
    device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
    device.set_loopback_delay(0)
    device.set_loopback_gain_milli(1000)
    device.set_loopback_noise_snr_db(0)
    device.set_adc_gain_milli(1000)
    device.set_adc_offset_lsb(0)
    device.set_adc_noise_snr_db(0)
    device.set_adc_lsb_step(1)
    device.set_mode(qsim.QSimMode.LOOPBACK)


def plot_basic_loopback():
    """Plot 1: Basic loopback DAC → ADC."""
    print("Generating: Basic Loopback...")
    
    device = get_device()
    configure_unity_loopback(device)
    
    dac_values = np.linspace(0, 4000, 50, dtype=int)
    adc_values = []
    
    for dac_val in dac_values:
        device.write_dac(int(dac_val), channel=0)
        device.trigger_process_scan()
        adc_values.append(device.read_adc(channel=0))
    
    adc_values = np.array(adc_values)
    
    fig, axes = plt.subplots(1, 2, figsize=(14, 5))
    fig.suptitle('Basic Loopback: DAC → ADC Signal Path', fontsize=14, fontweight='bold')
    
    axes[0].stem(range(len(dac_values)), dac_values, linefmt=COLORS['digital'], 
                 markerfmt='o', basefmt='k-', label='DAC Input')
    axes[0].plot(adc_values, color=COLORS['adc'], linewidth=2, linestyle='--', 
                 label='ADC Output', alpha=0.8)
    axes[0].set_xlabel('Sample Index')
    axes[0].set_ylabel('Value (LSB)')
    axes[0].set_title('DAC Input vs ADC Output')
    axes[0].legend(loc='upper left')
    axes[0].grid(True, alpha=0.3)
    
    error = adc_values - dac_values
    axes[1].stem(range(len(error)), error, linefmt=COLORS['loopback'], 
                 markerfmt='o', basefmt='k-')
    axes[1].set_xlabel('Sample Index')
    axes[1].set_ylabel('Error (ADC - DAC) [LSB]')
    axes[1].set_title('Loopback Error (Unity Gain)')
    axes[1].axhline(y=0, color='k', linestyle='-', linewidth=0.5)
    axes[1].grid(True, alpha=0.3)
    axes[1].set_ylim(-5, 5)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'loopback_basic.png', dpi=150, bbox_inches='tight')
    plt.close()
    print(f"  ✓ Saved loopback_basic.png (max error: {np.max(np.abs(error))} LSB)")


def plot_loopback_gain():
    """Plot 2: Loopback gain effect with CONSTANT input."""
    print("Generating: Loopback Gain...")
    
    gains_milli = [500, 1000, 1500, 2000]  # 0.5x, 1.0x, 1.5x, 2.0x
    constant_dac_input = 2000  # Fixed input value
    results = {}
    
    device = get_device()
    
    for gain in gains_milli:
        configure_unity_loopback(device)
        device.set_loopback_gain_milli(gain)
        
        # Write the same constant value
        device.write_dac(constant_dac_input, channel=0)
        device.trigger_process_scan()
        adc_out = device.read_adc(channel=0)
        
        results[gain] = adc_out
        expected = min(4095, constant_dac_input * gain // 1000)
        print(f"    Gain {gain/1000:.1f}x: DAC={constant_dac_input} → ADC={adc_out} (expected: {expected})")
    
    # Plot as bar chart
    fig, ax = plt.subplots(figsize=(10, 6))
    fig.suptitle(f'Loopback Gain Effect (Constant DAC Input = {constant_dac_input} LSB)', 
                 fontsize=14, fontweight='bold')
    
    colors = [COLORS['digital'], COLORS['adc'], COLORS['reconstructed'], COLORS['loopback']]
    gain_labels = [f'{g/1000:.1f}x' for g in gains_milli]
    adc_values = list(results.values())
    
    bars = ax.bar(gain_labels, adc_values, color=colors, edgecolor='black', linewidth=1.5)
    
    # Add value labels on bars
    for bar, val in zip(bars, adc_values):
        ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 50, 
                f'{val}', ha='center', va='bottom', fontsize=12, fontweight='bold')
    
    # Reference lines
    ax.axhline(y=constant_dac_input, color='black', linestyle='--', linewidth=2, 
               label=f'DAC Input ({constant_dac_input})')
    ax.axhline(y=4095, color='gray', linestyle=':', linewidth=1.5, label='12-bit Max (4095)')
    
    ax.set_xlabel('Loopback Gain')
    ax.set_ylabel('ADC Output (LSB)')
    ax.legend(loc='upper left')
    ax.set_ylim(0, 4500)
    ax.grid(True, alpha=0.3, axis='y')
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'loopback_gain.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved loopback_gain.png")


def plot_adc_offset():
    """Plot 3: ADC offset effect."""
    print("Generating: ADC Offset...")
    
    offsets = [-200, 0, 200, 500]
    dac_input = np.linspace(100, 3500, 40, dtype=int)
    results = {}
    
    device = get_device()
    
    for offset in offsets:
        configure_unity_loopback(device)
        device.set_adc_offset_lsb(offset)
        
        adc_out = []
        for val in dac_input:
            device.write_dac(int(val), channel=0)
            device.trigger_process_scan()
            adc_out.append(device.read_adc(channel=0))
        
        results[offset] = np.array(adc_out)
    
    fig, ax = plt.subplots(figsize=(12, 6))
    fig.suptitle('ADC Offset Effect on Output Values', fontsize=14, fontweight='bold')
    
    colors = [COLORS['loopback'], COLORS['adc'], COLORS['digital'], COLORS['reference']]
    
    ax.plot(dac_input, dac_input, 'k--', linewidth=1.5, label='DAC Input (reference)', alpha=0.7)
    for (offset, adc_out), color in zip(results.items(), colors):
        ax.plot(dac_input, adc_out, linewidth=2, color=color,
                label=f'ADC Output (offset={offset:+d} LSB)')
    
    ax.set_xlabel('DAC Input (LSB)')
    ax.set_ylabel('ADC Output (LSB)')
    ax.legend(loc='upper left')
    ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'adc_offset.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved adc_offset.png")


def plot_multichannel():
    """Plot 4: Multi-channel operation."""
    print("Generating: Multi-Channel...")
    
    device = get_device()
    configure_unity_loopback(device)
    
    n_samples = 50
    t = np.linspace(0, 2*np.pi, n_samples)
    
    ch0_dac = (np.sin(t) * 1500 + 2000).astype(int)
    ch1_dac = (np.cos(t) * 1500 + 2000).astype(int)
    ch2_dac = np.linspace(500, 3500, n_samples).astype(int)
    ch3_dac = np.linspace(3500, 500, n_samples).astype(int)
    
    ch0_adc, ch1_adc, ch2_adc, ch3_adc = [], [], [], []
    
    for i in range(n_samples):
        device.write_dac([int(ch0_dac[i]), int(ch1_dac[i]), int(ch2_dac[i]), int(ch3_dac[i])])
        device.trigger_process_scan()
        
        adc_vals = device.read_adc()
        ch0_adc.append(adc_vals[0])
        ch1_adc.append(adc_vals[1])
        ch2_adc.append(adc_vals[2])
        ch3_adc.append(adc_vals[3])
    
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    fig.suptitle('Multi-Channel Operation: 4 Independent DAC/ADC Channels', fontsize=14, fontweight='bold')
    
    channels = [
        (ch0_dac, ch0_adc, 'Channel 0: Sine Wave', COLORS['digital']),
        (ch1_dac, ch1_adc, 'Channel 1: Cosine Wave', COLORS['reconstructed']),
        (ch2_dac, ch2_adc, 'Channel 2: Ramp Up', COLORS['adc']),
        (ch3_dac, ch3_adc, 'Channel 3: Ramp Down', COLORS['loopback']),
    ]
    
    for ax, (dac, adc, title, color) in zip(axes.flat, channels):
        ax.stem(range(len(dac)), dac, linefmt=color, markerfmt='o', basefmt='k-', 
                label='DAC Input')
        ax.plot(adc, 's--', markersize=4, linewidth=1.5, color='black', alpha=0.7, 
                label='ADC Output')
        ax.set_xlabel('Sample Index')
        ax.set_ylabel('Value (LSB)')
        ax.set_title(title)
        ax.legend(loc='best', fontsize=9)
        ax.set_ylim(0, 4200)
        ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'multichannel.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved multichannel.png")


def plot_loopback_delay():
    """Plot 5: Loopback delay effect."""
    print("Generating: Loopback Delay...")
    
    delay_samples = 3
    
    device = get_device()
    configure_unity_loopback(device)
    device.set_loopback_delay(delay_samples)
    
    # Prime the delay buffer
    for _ in range(delay_samples):
        device.write_dac(0, channel=0)
        device.trigger_process_scan()
    
    n_samples = 20
    dac_values = np.array([0]*5 + [2000]*15)
    adc_values = []
    
    for val in dac_values:
        device.write_dac(int(val), channel=0)
        device.trigger_process_scan()
        adc_values.append(device.read_adc(channel=0))
    
    adc_values = np.array(adc_values)
    
    fig, ax = plt.subplots(figsize=(12, 6))
    fig.suptitle(f'Loopback Delay Effect ({delay_samples} Sample Delay)', fontsize=14, fontweight='bold')
    
    ax.step(range(len(dac_values)), dac_values, where='mid', linewidth=2.5, 
            color=COLORS['digital'], label='DAC Input')
    ax.step(range(len(adc_values)), adc_values, where='mid', linewidth=2.5, 
            color=COLORS['loopback'], linestyle='--', label=f'ADC Output (delay={delay_samples} samples)')
    
    ax.axvspan(5, 5+delay_samples, alpha=0.2, color='yellow', label='Delay region')
    ax.annotate(f'{delay_samples} sample\ndelay', xy=(6.5, 1000), fontsize=11,
                ha='center', va='center', fontweight='bold')
    
    ax.set_xlabel('Sample Index')
    ax.set_ylabel('Value (LSB)')
    ax.legend(loc='right')
    ax.set_ylim(-100, 2500)
    ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'loopback_delay.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved loopback_delay.png")


def plot_quantization():
    """Plot 6: ADC quantization (LSB step)."""
    print("Generating: ADC Quantization...")
    
    lsb_steps = [1, 16, 64, 256]
    dac_input = np.linspace(0, 1000, 100, dtype=int)
    results = {}
    
    device = get_device()
    
    for step in lsb_steps:
        configure_unity_loopback(device)
        device.set_adc_lsb_step(step)
        
        adc_out = []
        for val in dac_input:
            device.write_dac(int(val), channel=0)
            device.trigger_process_scan()
            adc_out.append(device.read_adc(channel=0))
        
        results[step] = np.array(adc_out)
    
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    fig.suptitle('ADC Quantization: LSB Step Effect', fontsize=14, fontweight='bold')
    
    colors = [COLORS['adc'], COLORS['reconstructed'], COLORS['loopback'], COLORS['reference']]
    
    for ax, (step, adc_out), color in zip(axes.flat, results.items(), colors):
        ax.plot(dac_input, dac_input, 'k--', linewidth=1, alpha=0.5, label='Ideal')
        ax.step(dac_input, adc_out, where='mid', linewidth=2, color=color,
                label=f'ADC (step={step})')
        ax.set_xlabel('DAC Input (LSB)')
        ax.set_ylabel('ADC Output (LSB)')
        bits_equiv = int(np.log2(4096 / step)) if step > 0 else 12
        ax.set_title(f'Quantization: LSB Step = {step} (~{bits_equiv} effective bits)')
        ax.legend(loc='upper left', fontsize=9)
        ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'quantization.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved quantization.png")


def plot_modes():
    """Plot 7: Ramp and Sine modes."""
    print("Generating: Operating Modes...")
    
    n_samples = 128
    device = get_device()
    
    # Ramp mode
    device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
    device.set_sample_rate(10000)
    device.set_ramp_freq(1000)
    device.set_mode(qsim.QSimMode.RAMP, channel=0)
    
    ramp_samples = []
    for _ in range(n_samples):
        device.write_dac(0, channel=0)
        device.trigger_process_scan()
        ramp_samples.append(device.read_adc(channel=0))
    ramp_samples = np.array(ramp_samples)
    
    # Sine mode
    device.set_sample_rate(10000)
    device.set_sine_freq(1000)
    device.set_mode(qsim.QSimMode.SINE, channel=0)
    
    sine_samples = []
    for _ in range(n_samples):
        device.write_dac(0, channel=0)
        device.trigger_process_scan()
        sine_samples.append(device.read_adc(channel=0))
    sine_samples = np.array(sine_samples)
    
    fig, axes = plt.subplots(2, 1, figsize=(14, 8), sharex=True)
    fig.suptitle('Operating Modes: Ramp and Sine Waveform Generation', fontsize=14, fontweight='bold')
    
    axes[0].stem(range(n_samples), ramp_samples, linefmt=COLORS['reconstructed'], 
                 markerfmt='o', basefmt='k-')
    axes[0].set_ylabel('ADC Output (LSB)')
    axes[0].set_title('RAMP Mode (1 kHz @ 10 kSPS)')
    axes[0].grid(True, alpha=0.3)
    axes[0].set_ylim(0, 4200)
    
    axes[1].stem(range(n_samples), sine_samples, linefmt=COLORS['digital'], 
                 markerfmt='o', basefmt='k-')
    axes[1].set_xlabel('Sample Index')
    axes[1].set_ylabel('ADC Output (LSB)')
    axes[1].set_title('SINE Mode (1 kHz @ 10 kSPS)')
    axes[1].grid(True, alpha=0.3)
    axes[1].set_ylim(0, 4200)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'mode_ramp_sine.png', dpi=150, bbox_inches='tight')
    plt.close()
    print(f"  ✓ Saved mode_ramp_sine.png")


def plot_signal_chain():
    """Plot 8: Complete signal chain."""
    print("Generating: Signal Chain...")
    
    device = get_device()
    configure_unity_loopback(device)
    device.set_loopback_gain_milli(1200)  # 1.2x gain
    device.set_adc_offset_lsb(100)  # +100 LSB offset
    
    n_samples = 100
    t = np.linspace(0, 4*np.pi, n_samples)
    dac_values = (np.sin(t) * 1000 + 1500).astype(int)
    
    loopback_values = []
    adc_values = []
    
    for val in dac_values:
        device.write_dac(int(val), channel=0)
        device.trigger_process_scan()
        loopback_values.append(device.read_loopback(channel=0))
        adc_values.append(device.read_adc(channel=0))
    
    loopback_values = np.array(loopback_values)
    adc_values = np.array(adc_values)
    
    fig, axes = plt.subplots(3, 1, figsize=(14, 10), sharex=True)
    fig.suptitle('Complete Signal Chain: DAC → Loopback (1.2x) → ADC (+100 LSB)', 
                 fontsize=14, fontweight='bold')
    
    axes[0].stem(range(n_samples), dac_values, linefmt=COLORS['digital'], 
                 markerfmt='o', basefmt='k-', label='DAC Output')
    axes[0].set_ylabel('Value (LSB)')
    axes[0].set_title('Stage 1: DAC Output (Original Signal)')
    axes[0].legend(loc='upper right')
    axes[0].grid(True, alpha=0.3)
    axes[0].set_ylim(0, 4200)
    
    axes[1].plot(dac_values, color=COLORS['digital'], alpha=0.4, linewidth=1, 
                 label='DAC (reference)')
    axes[1].stem(range(n_samples), loopback_values, linefmt=COLORS['reconstructed'], 
                 markerfmt='o', basefmt='k-', label='After Loopback (1.2x gain)')
    axes[1].set_ylabel('Value (LSB)')
    axes[1].set_title('Stage 2: After Loopback Channel (1.2x Gain Applied)')
    axes[1].legend(loc='upper right')
    axes[1].grid(True, alpha=0.3)
    axes[1].set_ylim(0, 4200)
    
    axes[2].plot(loopback_values, color=COLORS['reconstructed'], alpha=0.4, linewidth=1, 
                 label='Loopback (reference)')
    axes[2].stem(range(n_samples), adc_values, linefmt=COLORS['adc'], 
                 markerfmt='o', basefmt='k-', label='ADC Output (+100 LSB offset)')
    axes[2].set_xlabel('Sample Index')
    axes[2].set_ylabel('Value (LSB)')
    axes[2].set_title('Stage 3: ADC Output (+100 LSB Offset Applied)')
    axes[2].legend(loc='upper right')
    axes[2].grid(True, alpha=0.3)
    axes[2].set_ylim(0, 4200)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / 'signal_chain.png', dpi=150, bbox_inches='tight')
    plt.close()
    print("  ✓ Saved signal_chain.png")


def main():
    print("=" * 60)
    print("QSim IIO Driver - Example Plot Generator")
    print("=" * 60)
    print(f"Output directory: {OUTPUT_DIR}")
    print(f"Device: {DEVICE_NAME}, Backend: {BACKEND}")
    print()
    
    try:
        plot_basic_loopback()
        plot_loopback_gain()
        plot_adc_offset()
        plot_multichannel()
        plot_loopback_delay()
        plot_quantization()
        plot_modes()
        plot_signal_chain()
        
        print()
        print("=" * 60)
        print("All plots generated successfully!")
        print(f"Output: {OUTPUT_DIR}")
        print("=" * 60)
        
    except Exception as e:
        print(f"\nERROR: {e}")
        print("\nMake sure the qsim module is loaded:")
        print("  sudo modprobe qsim backend=0")
        print("  sudo mkdir -p /sys/kernel/config/iio/devices/qsim/qsim0")
        raise


if __name__ == '__main__':
    main()

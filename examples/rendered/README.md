# QSim IIO Driver Examples


```python
import sys
from pathlib import Path
import numpy as np
import matplotlib.pyplot as plt

try:
    REPO_ROOT = Path(__file__).resolve().parent.parent
except NameError:
    REPO_ROOT = Path.cwd().parent if Path.cwd().name == 'examples' else Path.cwd()
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from python import qsim

plt.rcParams["figure.figsize"] = (12, 5)
plt.rcParams["axes.grid"] = True
plt.rcParams["font.size"] = 11

COLORS = {
    'digital': '#2E86AB',
    'reconstructed': '#F18F01',
    'loopback': '#C73E1D',
    'adc': '#3A7D44',
    'reference': '#A23B72',
}

OUTPUT_DIR = Path('rendered/README_files')
OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

DEVICE_NAME = "qsim0"
BACKEND = qsim.QSimBackend.NONE
```


```python
def get_device():
    return qsim.QSim(name=DEVICE_NAME, backend=BACKEND)

def configure_unity_loopback(device):
    device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
    device.set_loopback_delay(0)
    device.set_loopback_gain_milli(1000)
    device.set_loopback_noise_snr_db(0)
    device.set_adc_gain_milli(1000)
    device.set_adc_offset_lsb(0)
    device.set_adc_noise_snr_db(0)
    device.set_adc_lsb_step(1)
    device.set_mode(qsim.QSimMode.LOOPBACK)
```

## 1. DAC → Loopback → ADC Signal Flow


```python
device = get_device()
device.set_driver_mode(qsim.QSimDriverMode.SINGLE)
device.set_loopback_delay(0)
device.set_loopback_gain_milli(850)
device.set_loopback_noise_snr_db(40)
device.set_adc_gain_milli(1000)
device.set_adc_offset_lsb(0)
device.set_adc_noise_snr_db(60)
device.set_adc_lsb_step(1)
device.set_mode(qsim.QSimMode.LOOPBACK)

n_samples = 50
t = np.linspace(0, 4 * np.pi, n_samples)
dac_values = (0.7 * np.sin(t) + 0.2 * np.sin(2*t + np.pi/4) + 0.1 * np.sin(3*t))
dac_values = ((dac_values / np.max(np.abs(dac_values)) + 1) / 2 * 3500 + 300).astype(int)

loopback_values = []
adc_values = []

for val in dac_values:
    device.write_dac(int(val), channel=0)
    device.trigger_process_scan()
    loopback_values.append(device.read_loopback(channel=0))
    adc_values.append(device.read_adc(channel=0))

loopback_values = np.array(loopback_values)
adc_values = np.array(adc_values)

fig, axes = plt.subplots(4, 1, figsize=(14, 12), sharex=True)
fig.suptitle('DAC → Loopback → ADC Signal Flow', fontsize=14, fontweight='bold')

axes[0].stem(range(n_samples), dac_values, linefmt=COLORS['digital'], markerfmt='o', basefmt='k-')
axes[0].set_ylabel('Value (LSB)')
axes[0].set_title('1. Digital Input to DAC (12-bit)')
axes[0].grid(True, alpha=0.3)
axes[0].set_ylim(0, 4200)

axes[1].plot(range(n_samples), dac_values, '-', color=COLORS['reconstructed'], linewidth=2)
axes[1].scatter(range(n_samples), dac_values, c=COLORS['digital'], s=20, zorder=5)
axes[1].set_ylabel('Value (LSB)')
axes[1].set_title('2. DAC Output (Analog Reconstruction)')
axes[1].grid(True, alpha=0.3)
axes[1].set_ylim(0, 4200)

axes[2].plot(range(n_samples), dac_values, '-', color=COLORS['reconstructed'], alpha=0.4, linewidth=1, label='DAC (reference)')
axes[2].plot(range(n_samples), loopback_values, '-', color=COLORS['loopback'], linewidth=2, label='After Loopback (0.85x gain, noise)')
axes[2].set_ylabel('Value (LSB)')
axes[2].set_title('3. After Loopback Channel (Gain: 0.85x, SNR: 40 dB)')
axes[2].legend(loc='upper right')
axes[2].grid(True, alpha=0.3)
axes[2].set_ylim(0, 4200)

axes[3].plot(range(n_samples), loopback_values, '-', color=COLORS['loopback'], alpha=0.4, linewidth=1, label='Loopback input')
axes[3].stem(range(n_samples), adc_values, linefmt=COLORS['adc'], markerfmt='o', basefmt='k-', label='ADC samples (12-bit)')
axes[3].set_xlabel('Sample Index')
axes[3].set_ylabel('Value (LSB)')
axes[3].set_title('4. ADC Output (12-bit, Quantized)')
axes[3].legend(loc='upper right')
axes[3].grid(True, alpha=0.3)
axes[3].set_ylim(0, 4200)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'signal_flow.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_4_0.png)
    


## 2. Loopback Gain Effect

The loopback path has a configurable gain. Values are clamped to the 12-bit range (0-4095).


```python
gains_milli = [500, 1000, 1500, 2000]
dac_input = np.linspace(0, 2500, 40, dtype=int)
results = {}

device = get_device()

for gain in gains_milli:
    configure_unity_loopback(device)
    device.set_loopback_gain_milli(gain)
    
    adc_out = []
    for val in dac_input:
        device.write_dac(int(val), channel=0)
        device.trigger_process_scan()
        adc_out.append(device.read_adc(channel=0))
    
    results[gain] = np.array(adc_out)

fig, ax = plt.subplots(figsize=(12, 6))
fig.suptitle('Loopback Gain Effect on Signal Amplitude', fontsize=14, fontweight='bold')

colors = [COLORS['digital'], COLORS['adc'], COLORS['reconstructed'], COLORS['loopback']]

for (gain, adc_out), color in zip(results.items(), colors):
    ax.plot(dac_input, adc_out, '-', linewidth=2, color=color, 
            label=f'ADC Output (gain={gain/1000:.1f}x)')
ax.plot(dac_input, dac_input, 'k:', linewidth=2, label='DAC Input (reference)')

ax.axhline(y=4095, color='gray', linestyle=':', linewidth=1.5, label='12-bit Max (4095)')
ax.set_xlabel('DAC Input (LSB)')
ax.set_ylabel('ADC Output (LSB)')
ax.legend(loc='upper left')
ax.set_xlim(0, 2600)
ax.set_ylim(0, 4500)
ax.grid(True, alpha=0.3)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'loopback_gain.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_6_0.png)
    


## 3. ADC Offset Effect

The ADC stage has a configurable offset in LSBs. Positive offset shifts values up, negative offset shifts them down.


```python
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

for (offset, adc_out), color in zip(results.items(), colors):
    ax.plot(dac_input, adc_out, '-', linewidth=2, color=color,
            label=f'ADC Output (offset={offset:+d} LSB)')
ax.plot(dac_input, dac_input, 'k:', linewidth=2, label='DAC Input (reference)')

ax.set_xlabel('DAC Input (LSB)')
ax.set_ylabel('ADC Output (LSB)')
ax.legend(loc='upper left')
ax.grid(True, alpha=0.3)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'adc_offset.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_8_0.png)
    


## 4. Multi-Channel Operation

The QSim driver supports 4 independent DAC/ADC channels.


```python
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
    ax.plot(range(len(adc)), adc, '-', linewidth=2, color='black', label='ADC Output')
    ax.plot(range(len(dac)), dac, ':', color=color, linewidth=2, label='DAC Input')
    ax.set_xlabel('Sample Index')
    ax.set_ylabel('Value (LSB)')
    ax.set_title(title)
    ax.legend(loc='best', fontsize=9)
    ax.set_ylim(0, 4200)
    ax.grid(True, alpha=0.3)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'multichannel.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_10_0.png)
    


## 5. Loopback Delay Effect

The loopback path can introduce a configurable delay (in samples).


```python
delay_samples = 3

device = get_device()
configure_unity_loopback(device)
device.set_loopback_delay(delay_samples)

for _ in range(delay_samples):
    device.write_dac(0, channel=0)
    device.trigger_process_scan()

dac_values = np.array([0]*5 + [2000]*15)
adc_values = []

for val in dac_values:
    device.write_dac(int(val), channel=0)
    device.trigger_process_scan()
    adc_values.append(device.read_adc(channel=0))

adc_values = np.array(adc_values)

fig, ax = plt.subplots(figsize=(12, 6))
fig.suptitle(f'Loopback Delay Effect ({delay_samples} Sample Delay)', fontsize=14, fontweight='bold')

ax.step(range(len(adc_values)), adc_values, where='mid', linewidth=2.5, 
        color=COLORS['loopback'], label=f'ADC Output (delay={delay_samples} samples)')
ax.step(range(len(dac_values)), dac_values, where='mid', linewidth=2.5, 
        color=COLORS['digital'], linestyle=':', label='DAC Input')

ax.axvspan(4.5, 4.5+delay_samples, alpha=0.2, color='yellow', label='Delay region')
ax.annotate(f'{delay_samples} sample delay', xy=(6, 1000), fontsize=11,
            ha='center', va='center', fontweight='bold')

ax.set_xlabel('Sample Index')
ax.set_ylabel('Value (LSB)')
ax.legend(loc='right')
ax.set_ylim(-100, 2500)
ax.grid(True, alpha=0.3)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'loopback_delay.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_12_0.png)
    


## 6. ADC Quantization (LSB Step)

The ADC can simulate reduced resolution by quantizing to multiples of `lsb_step`.


```python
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
    ax.step(dac_input, adc_out, where='mid', linewidth=2, color=color, label=f'ADC (step={step})')
    ax.plot(dac_input, dac_input, 'k:', linewidth=2, label='Ideal')
    ax.set_xlabel('DAC Input (LSB)')
    ax.set_ylabel('ADC Output (LSB)')
    bits_equiv = int(np.log2(4096 / step)) if step > 0 else 12
    ax.set_title(f'Quantization: LSB Step = {step} (~{bits_equiv} effective bits)')
    ax.legend(loc='upper left', fontsize=9)
    ax.grid(True, alpha=0.3)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'quantization.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_14_0.png)
    


## 7. Operating Modes: Ramp and Sine

In RAMP and SINE modes, the ADC generates waveforms independently of the DAC input.


```python
n_samples = 128
device = get_device()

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

axes[0].plot(range(n_samples), ramp_samples, 'o', color=COLORS['reconstructed'], markersize=4)
axes[0].set_ylabel('ADC Output (LSB)')
axes[0].set_title('RAMP Mode (1 kHz @ 10 kSPS)')
axes[0].grid(True, alpha=0.3)
axes[0].set_ylim(0, 4200)

axes[1].plot(range(n_samples), sine_samples, 'o', color=COLORS['digital'], markersize=4)
axes[1].set_xlabel('Sample Index')
axes[1].set_ylabel('ADC Output (LSB)')
axes[1].set_title('SINE Mode (1 kHz @ 10 kSPS)')
axes[1].grid(True, alpha=0.3)
axes[1].set_ylim(0, 4200)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'mode_ramp_sine.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_16_0.png)
    


## 8. Complete Signal Chain

Visualizing all three stages: **DAC → Loopback (1.2x gain) → ADC (+100 LSB offset)**


```python
device = get_device()
configure_unity_loopback(device)
device.set_loopback_gain_milli(1200)
device.set_adc_offset_lsb(100)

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

axes[0].plot(range(n_samples), dac_values, ':', color=COLORS['digital'], 
             linewidth=2, label='DAC Output')
axes[0].set_ylabel('Value (LSB)')
axes[0].set_title('Stage 1: DAC Output (Original Signal)')
axes[0].legend(loc='upper right')
axes[0].grid(True, alpha=0.3)
axes[0].set_ylim(0, 4200)

axes[1].plot(range(n_samples), loopback_values, '-', color=COLORS['reconstructed'], 
             linewidth=2, label='After Loopback (1.2x gain)')
axes[1].plot(range(n_samples), dac_values, ':', color=COLORS['digital'], 
             linewidth=2, alpha=0.7, label='DAC (reference)')
axes[1].set_ylabel('Value (LSB)')
axes[1].set_title('Stage 2: After Loopback Channel (1.2x Gain Applied)')
axes[1].legend(loc='upper right')
axes[1].grid(True, alpha=0.3)
axes[1].set_ylim(0, 4200)

axes[2].plot(range(n_samples), adc_values, '-', color=COLORS['adc'], 
             linewidth=2, label='ADC Output (+100 LSB offset)')
axes[2].plot(range(n_samples), loopback_values, ':', color=COLORS['reconstructed'], 
             linewidth=2, alpha=0.7, label='Loopback (reference)')
axes[2].set_xlabel('Sample Index')
axes[2].set_ylabel('Value (LSB)')
axes[2].set_title('Stage 3: ADC Output (+100 LSB Offset Applied)')
axes[2].legend(loc='upper right')
axes[2].grid(True, alpha=0.3)
axes[2].set_ylim(0, 4200)

plt.tight_layout()
plt.savefig(OUTPUT_DIR / 'signal_chain.png', dpi=150, bbox_inches='tight')
plt.show()
```


    
![png](README_files/README_18_0.png)
    


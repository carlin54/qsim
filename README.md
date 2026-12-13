# qsim

**A simulated DAC → analog channel → ADC signal chain, written as a Linux
kernel driver for the Industrial I/O (IIO) subsystem.**

qsim lets you develop and test IIO userspace (capture pipelines, DSP code,
calibration routines, `libiio` tools) without hardware. Each instance is a
pair of real IIO devices: you write codes to a DAC, they pass through a
configurable analog channel (delay, gain, noise, distortion) and come back
through an ADC model (resampling, gain, offset, noise, quantisation). You
read the result through sysfs, a triggered kfifo buffer on `/dev/iio:deviceN`,
or a block-streaming interface fast enough for large test vectors.

![One block through the signal chain](docs/img/signal_chain.png)

<sub>Every figure in this README is data read back from the kernel module,
captured in the test VM by `make plots`.</sub>

## Highlights

- **A real IIO driver**: configfs-instantiated software devices, three IIO
  triggers (software, `hrtimer` periodic, simulated external input), a
  triggered kfifo buffer with timestamps, and sysfs binary attributes for
  block streaming. Builds warning-free with `W=1` on Linux 6.18 LTS and
  7.3 stable.
- **Integer-only signal model**: gain in milli-units, distortion in ppm,
  fixed-point resampling, because the kernel has no floating point.
- **Bit-exact reference model**: `pyqsim.model` reimplements the chain in
  Python, and the tests check the driver against it sample for sample.
- **Tested the way kernel code should be**: about 250 tests run inside a
  throwaway QEMU VM on a debug kernel with KASAN, lockdep, UBSAN and
  atomic-sleep checks. Any kernel splat during a test fails that test, even
  if its assertions passed.
- **Crash-proof development loop**: the module is never loaded into the
  machine you develop on. See [Why a VM?](#why-a-vm)

## Architecture

```mermaid
flowchart LR
    subgraph User["userspace"]
        py["pyqsim / libiio / shell"]
    end
    subgraph Kernel["qsim.ko"]
        direction LR
        dacdev["qsim0-dac<br/>out_voltageN_dac_raw"]
        dac["DAC<br/>clamp"]
        chan["analog channel<br/>delay · gain · noise · distortion"]
        adc["ADC<br/>resample · gain · offset · noise · quantise"]
        src{{"per-channel source<br/>loopback · ramp · sine · pattern · 1st-order"}}
        adcdev["qsim0<br/>in_voltageN_{dac,loopback,adc}_raw"]
        trig["triggers<br/>software · hrtimer · external"]
        fifo[("kfifo buffer<br/>12 ch + timestamp")]
        batch[("batch slot ring<br/>STREAM mode")]
    end
    py -- "configfs mkdir" --> Kernel
    py --> dacdev --> dac --> chan --> src --> adc --> adcdev --> py
    trig -- "clock one scan" --> adc
    adc --> fifo -- "/dev/iio:deviceN" --> py
    py -- "batch_input_buffer" --> batch -- "batch_output_buffer" --> py
```

One instance (`mkdir /sys/kernel/config/iio/devices/qsim/qsim0`) registers
two IIO devices that share one state:

| device | role |
| --- | --- |
| `qsim0-dac` | the DAC: `out_voltage[0-3]_dac_raw` |
| `qsim0` | the ADC side: DAC mirror, loopback and ADC channels for 4 channels, every simulation knob, the triggers and the buffer |

How a DAC write advances the chain depends on `driver_mode`:

| mode | behaviour |
| --- | --- |
| `0` SINGLE | DAC writes latch a code; the chain is clocked by `trigger_process_scan` or any qsim trigger |
| `1` STREAM | per-sample writes are refused; whole blocks go through `batch_input_buffer` / `batch_output_buffer` |
| `2` AUTO | every DAC write clocks the chain and pushes a scan |

The source code is small and split by concern: [`main.c`](qsim/main.c)
(instance lifecycle), [`signal.c`](qsim/signal.c) (the model),
[`trigger.c`](qsim/trigger.c) (triggers and the buffered path),
[`batch.c`](qsim/batch.c) (block streaming), [`attrs.c`](qsim/attrs.c)
(sysfs knobs).

## Quickstart

You need Linux (WSL2 works), QEMU with KVM, and
[virtme-ng](https://github.com/arighi/virtme-ng). On Ubuntu 26.04:

```sh
sudo apt install build-essential bc bison flex libelf-dev libssl-dev \
    qemu-system-x86 virtme-ng python3-venv
sudo usermod -aG kvm "$USER"      # then log in again

git clone https://github.com/carlin54/qsim && cd qsim
make test        # first run builds the debug kernel (~10 min), then runs the suite in a VM
```

`make test` boots the VM, loads the module there, and runs every test;
nothing touches your own kernel. Other targets:

| target | what it does |
| --- | --- |
| `make shell` | boot the VM with this repo mounted, as root, for poking at sysfs by hand |
| `make unit` | host-only tests of the Python reference model (no kernel needed) |
| `make plots` | regenerate the figures in `docs/img/` from the driver, in the VM |
| `make lint` | `checkpatch.pl --strict` on the C, `ruff` on the Python |
| `make test KVER=7.3.8` | the same suite on another kernel version |

### Using it from Python

```python
import numpy as np
import pyqsim

with pyqsim.session(backend=pyqsim.Backend.KFIFO) as dev:   # loads qsim, creates qsim0
    dev.configure_transparent()
    dev.set_loopback_delay(12)            # samples
    dev.set_loopback_gain_milli(800)      # 0.8x
    dev.set_adc_lsb_step(64)              # coarse quantiser

    t = np.arange(1000)
    dac = (2048 + 1500 * np.sin(2 * np.pi * t / 100)).astype(np.uint16)
    out = dev.process_block(dac)          # (1000, 12): DAC, loopback, ADC x 4 channels
    adc = out[:, 8]
```

`process_block()` uses the batch interface: two syscalls per block of up to
a million samples. For hardware-like capture, attach a trigger and read the
buffer:

```python
    dev.set_current_trigger("qsim0-timer")
    dev.set_timer_period_ns(100_000)      # 10 kHz
    dev.enable_buffer()
    dev.set_timer_enable(True)
    scans, timestamps = dev.read_buffer(500)
```

### Using it from the shell

```sh
modprobe qsim backend=1
mkdir /sys/kernel/config/iio/devices/qsim/qsim0
cd /sys/bus/iio/devices/iio:device0            # qsim0
echo 1500 > loopback_gain_milli
echo 1000 > ../iio:device1/out_voltage0_dac_raw  # qsim0-dac
echo 1 > trigger_process_scan
cat in_voltage0_adc_raw                          # 1500
```

## What it simulates

![Loopback gain sweep](docs/img/gain_sweep.png)

| stage | knobs |
| --- | --- |
| DAC | 12-bit codes, clamped to full scale |
| analog channel | `loopback_delay_samples` (0-4096), `loopback_gain_milli` (0-2000), `loopback_noise_snr_db`, `loopback_distortion_ppm` (cubic, expansive) |
| ADC | `adc_sample_rate_hz` with hold or linear resampling, `adc_gain_milli`, `adc_offset_lsb`, `adc_noise_snr_db`, `adc_lsb_step` |
| sources | per channel `in_voltageN_adc_mode`: `loopback`, `ramp`, `sine`, `pattern` (uploaded table, optional repeat), `quantum` (noise), `quantum_resp` (first-order response to the DAC) |
| timing | `in_sampling_frequency`, virtual (exactly 1/fs per scan) or realtime timestamps, `capture_samples` windows, `sync_start` |

![ADC sources](docs/img/sources.png)

## Why a VM?

A kernel module runs with full privileges inside the kernel. When it has a
bug, the whole machine goes down with it, which is exactly what happened
while this driver was first being written under WSL. So qsim's tooling never
loads the module into the kernel you develop on:

1. `make kernel` builds a small kernel (6.18 LTS by default) with virtme-ng's
   minimal config plus [`scripts/qsim-vm.config`](scripts/qsim-vm.config):
   IIO, KASAN, lockdep, UBSAN, `DEBUG_ATOMIC_SLEEP`, and `panic_on_oops`.
2. `make test` boots it in QEMU with the repository mounted, loads and
   unloads `qsim.ko` around every test, and checks `dmesg` after each one.
3. If the driver crashes, the VM dies and the test run fails. Your machine
   does not notice.

## Bugs found and fixed

The original driver hard-locked or panicked the WSL kernel. Running it on
the debug kernel found the causes, and each one has a regression test.
The suite passes on Linux 6.18.67 LTS and 7.3.8 stable.

| bug | effect | fix |
| --- | --- | --- |
| The `hrtimer` callback ran trigger consumers directly with `iio_trigger_poll_nested()`, which takes a mutex | sleeping in hard-IRQ context: lockdep splat, then a hang or panic as soon as the timer trigger was used | use `iio_trigger_poll()`, which defers the consumers to their IRQ threads ([`trigger.c`](qsim/trigger.c)) |
| Whole batch blocks were `memcpy`'d into the one-page sysfs buffer | heap overflow for blocks of 171-512 samples; larger blocks could not be written at all | binary sysfs attributes with a per-slot chunked transfer state machine ([`batch.c`](qsim/batch.c)) |
| The scan was a 24-byte `u16[12]` on the stack, but `iio_push_to_buffers_with_timestamp()` writes an 8-byte timestamp after the channel data | stack buffer overflow on every buffered scan with all channels enabled | `struct qsim_scan` with an aligned `s64` tail |
| The configfs group embedded in `iio_sw_device` was freed in `->remove()` | use-after-free when configfs dropped its last reference on `rmdir` | free it from the config item's `release` hook ([`main.c`](qsim/main.c)) |
| SINE mode used `fixp_sin32_rad()`, which divides by `twopi / 360` | divide error (kernel crash) for any period under 360 samples, `BUG_ON` for periods over 2^18 | interpolate the sine table in millidegrees, valid for any period ([`signal.c`](qsim/signal.c)) |
| SINE scaling passed a 33-bit divisor to `div_s64()`, which takes an `s32` | garbage output codes | `div64_u64()` |
| The kfifo was left at the IIO default length of 2 scans | bursts of triggers silently lost all but two scans | default length of 16384 scans, still adjustable through `buffer/length` |
| `hrtimer_init()` and the old buffer API | does not build on current kernels | `hrtimer_setup()`, `iio_push_to_buffers_with_ts()` |

To confirm the first one, putting the old line back and starting the timer
trigger in the VM gives this report:

```
BUG: sleeping function called from invalid context at kernel/irq/chip.c:577
in_atomic(): 1, irqs_disabled(): 1, non_block: 0, pid: 173, name: python
Call Trace:
 <IRQ>
  __might_resched.cold+0x1a7/0x259
  handle_nested_irq+0x30/0x350
  iio_trigger_poll_nested+0x133/0x230
  qsim_timer_trigger_callback+0x75/0xf0 [qsim]
  __hrtimer_run_queues+0x4e3/0x930
```

## Tests

```
tests/
├── unit/   the Python reference model, runs anywhere
└── vm/     the driver: attributes, modes, signal chain vs. model,
            triggers and buffer, batch streaming, load/unload lifecycle
```

The VM tests skip themselves outside the VM. CI
([`.github/workflows/ci.yml`](.github/workflows/ci.yml)) builds the module
against 6.18 LTS and 7.3 stable, lints, and runs the full VM suite with KVM
on GitHub's Linux runners.

## Repository layout

```
qsim/          the kernel module
pyqsim/        Python bindings (device.py, session.py) and reference model (model.py)
tests/         pytest suites (unit/ on the host, vm/ in the VM)
scripts/       kernel build, VM runner, debug kernel config
examples/      plots.py, which draws the README figures from the driver
docs/img/      generated figures
```

## License

GPL-2.0-only, like the kernel it runs in. See [LICENSE](LICENSE).

# Bit-level CAN PoC - Testing and Reproduction

This directory contains functional tests, timer and profiling
tests, VCD verification tools, reproducible PICSimLab workspaces
and CPU performance measurement scripts for the CAN proof of
concept.

References: Issue #17 and draft PR #20.

## 1. Scope

The PoC supports:

- Two virtual CAN nodes.
- Wired-AND bus behaviour.
- Standard 11-bit CAN identifiers.
- CAN frame encoding and reception.
- CRC-15 and bit stuffing.
- Acknowledgement and arbitration.
- Event-driven bit timing.
- 125 kbit/s and 500 kbit/s operation.
- Self-test, Continuous and Disabled modes.

Continuous mode generates one frame per simulated millisecond,
alternating between the two virtual nodes.

The PoC does not implement inter-instance CAN communication,
extended identifiers, RTR frames or complete CAN fault confinement.

## 2. C++ unit tests

From the repository root on Linux or WSL:

```bash
(
    set -e

    for source in tests/can_poc/test_*.cc; do
        name=$(basename "$source" .cc)

        echo "========== $name =========="

        g++ -std=c++14 -O2 -Wall -Wextra -pedantic \
            -Isrc/devices "$source" -o "/tmp/$name"

        "/tmp/$name"
    done
)
```

All 12 C++ test suites should pass.

## 3. Reproducible workspaces

The `workspaces/` directory contains:

| Workspace | Board and MCU | CAN timer clock | Initial mode |
|---|---|---:|---|
| uno_continuous.pzw | Arduino Uno, ATmega328P | 16 MHz | Continuous |
| uno_500k_continuous.pzw | Arduino Uno, ATmega328P | 16 MHz | Continuous |
| uno_selftest.pzw | Arduino Uno, ATmega328P | 16 MHz | Self-test |
| pic18_continuous.pzw | PICGenios, PIC18F4520 | 5 MHz | Continuous |
| pic16f877a_continuous.pzw | PICGenios, PIC16F877A | 1 MHz | Continuous |
| esp32_continuous.pzw | ESP32-DevKitC, ESP32 | 4 MHz | Continuous |

All workspaces use 125 kbit/s as the initial bitrate,
except uno_500k_continuous.pzw, which uses 500 kbit/s.

Use File -> Load Workspace in PICSimLab to open a workspace.

The continuous workspaces contain the CAN PoC part without
active waveform recording.

The Uno self-test workspace also contains VCD Dump configured
for CAN_A_TX, CAN_B_TX and CAN_BUS.

## 4. Functional verification

Open the CAN PoC properties and select Self-test mode.

For a supported clock and bitrate, the following three tests
should pass:

1. Node A to Node B communication.
2. Node B to Node A communication.
3. Simultaneous transmission and arbitration.

The console log should report:

```
[CAN PoC] All three tests passed
```

In Continuous mode, allow traffic to run and then select Disabled.

Check the log for completed frames, acknowledged frames,
errors and profiling counters.

For a successful fixed-configuration run, completed frames
should be acknowledged and the reported error count should be zero.
A frame may remain incomplete when traffic is stopped.

On Windows, the console logs are normally available under:

```
%APPDATA%\picsimlab\
```

## 5. VCD waveform verification

Load `uno_selftest.pzw`.

1. Set CAN PoC to Disabled.
2. Confirm the three CAN signals in VCD Dump properties.
3. Start VCD recording.
4. Select the desired CAN bitrate and Self-test mode.
5. Wait for all three tests to complete.
6. Stop VCD recording.
7. Copy the resulting VCD file to a permanent location.
8. Open it using GTKWave.

Expected bit durations:

| Bitrate | Bit duration |
|---|---:|
| 125 kbit/s | 8 us |
| 500 kbit/s | 2 us |

The same procedure can be used with Continuous mode
to record long traffic captures.

Record at least one second of simulated continuous traffic
at each bitrate for extended waveform validation.

## 6. Automated VCD verification

Run:

```bash
python3 tests/can_poc/check_vcd.py recording.vcd
```

Multiple recordings can be checked together:

```bash
python3 tests/can_poc/check_vcd.py \
    recording_125k.vcd recording_500k.vcd
```

The checker verifies:

- Wired-AND behaviour at fully defined signal timestamps.
- Timestamp ordering.
- Unknown states after initialization.
- Signal transition counts.
- Transitions before, at and after initialization.

Initially undefined VCD signal states are excluded from
wired-AND verification until all three signals are defined.

The checker must report zero wired-AND violations and zero
unknown state groups after initialization.

A transmitter transition does not necessarily produce a bus
transition, particularly during arbitration.

### Regression tests

Run:

```bash
python3 -B tests/can_poc/test_check_vcd.py
```

The six regression tests cover valid recordings, corrupted bus
values, repeated timestamps, backward timestamps, delayed
initialization and unknown states after initialization.

## 7. Timer clock requirements

Tested configurations:

| Board | Clock setting | CAN timer clock | 125 kbit/s | 500 kbit/s |
|---|---:|---:|---|---|
| Arduino Uno | 16 MHz | 16 MHz | Supported | Supported |
| PIC18F4520 | 20 MHz oscillator | 5 MHz | Supported | Supported |
| PIC16F877A | 4 MHz oscillator | 1 MHz | Supported | Rejected |
| ESP32 | 1 MHz I/O | 1 MHz | Supported | Rejected |
| ESP32 | 2 MHz I/O | 2 MHz | Not separately tested | Rejected |
| ESP32 | 4 MHz I/O | 4 MHz | Supported | Supported |

For ESP32, the minimum tested supported I/O clock is:

- 1 MHz for 125 kbit/s.
- 4 MHz for 500 kbit/s.

The timer initialization failure message does not include
the attempted clock frequency.

### Clock changes

Always set CAN PoC to Disabled before changing the board
clock or ESP32 I/O clock.

Changing the ESP32 I/O clock while continuous traffic was
active produced a continuous-mode failure indication after
179,677 successfully acknowledged frames.

A subsequent fixed-clock retest at 4 MHz I/O and 125 kbit/s
completed 246,659 acknowledged frames with zero errors.

## 8. CPU performance benchmarks

The PowerShell script `benchmark_cpu.ps1` measures Windows
PICSimLab process CPU consumption.

Before benchmarking:

- Use AC power.
- Keep the same host power plan.
- Close unnecessary applications.
- Disable VCD recording.
- Close the oscilloscope.
- Keep the MCU firmware and clock unchanged across comparisons.
- Manually select the appropriate CAN mode and bitrate.
- Record the displayed simulation speed.

Run the following commands from the repository root
in Windows PowerShell.

### Single instance

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
    -File ".\tests\can_poc\benchmark_cpu.ps1" `
    -Configuration "Uno-CAN125" `
    -ExpectedInstances 1 `
    -Runs 5 `
    -DurationSeconds 60 `
    -WarmupSeconds 20
```

### Three simultaneous instances

Start three PICSimLab instances, load the Uno continuous
workspace into each and select the same CAN bitrate.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
    -File ".\tests\can_poc\benchmark_cpu.ps1" `
    -Configuration "Uno-3Instances-CAN125" `
    -ExpectedInstances 3 `
    -Runs 3 `
    -DurationSeconds 60 `
    -WarmupSeconds 20
```

The configuration argument is a descriptive label.
It does not automatically configure PICSimLab.

The script generates raw and per-instance summary CSV files
under:

```
%USERPROFILE%\can_poc_benchmark_results\
```

The output includes:

- Process CPU time.
- Measurement wall time.
- CPU seconds per wall second.
- Single-core-equivalent CPU percentage.
- CPU percentage normalized by logical processor count.
- End-of-run working-set memory.
- Mean, minimum, maximum and sample standard deviation.

The displayed simulation speed must be recorded manually.

Direct CAN callback profiling and whole-process CPU
measurements are distinct metrics and should be reported
separately.

Callback profiling measures elapsed callback execution time,
not isolated thread CPU time.

### Automated multi-instance benchmarking

The launcher starts independent PICSimLab instances using
uno_500k_continuous.pzw and verifies continuous CAN operation
through the corresponding console logs.

Before launching a fresh test:

- Close existing PICSimLab instances.
- Archive previous picsimlab_log*.txt files from the PICSimLab
  application data directory.
- Ensure the Windows executable has been built.
- Use a consistent host power plan and processor affinity.

From the repository root in Windows PowerShell:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
    -File ".\tests\can_poc\launch_can_instances.ps1" `
    -Target 3
```

The launcher uses the repository's picsimlab_win64 executable
by default. A different executable can be supplied through
the ExecutablePath parameter.

Measure the log-derived simulation speed:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
    -File ".\tests\can_poc\measure_can_speed.ps1" `
    -Target 3 `
    -DurationSeconds 75 `
    -Bitrate 500000
```

Measure process CPU consumption:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
    -File ".\tests\can_poc\benchmark_cpu.ps1" `
    -Configuration "Uno-3Instances-CAN500" `
    -ExpectedInstances 3 `
    -Runs 2 `
    -DurationSeconds 30 `
    -WarmupSeconds 20
```

The speed measurement script checks frame counter progression,
acknowledgements and reported CAN errors.

Simulation speed is estimated from frame counter progression,
assuming one frame per simulated millisecond in Continuous mode.
This is an approximate log-based measurement.

The method showed approximately 0.91x even in a three-instance
configuration for which the GUI displayed 1.00x.
Therefore, the absolute values should be interpreted with this
known measurement offset.

### Sample benchmark results

The results/ directory contains a representative dataset
from the 18-instance Arduino Uno test at 500 kbit/s:

- Raw process CPU measurements.
- Per-instance CPU summary statistics.
- Log-derived simulation speed measurements.

The CPU measurements used two 30-second runs after a
20-second warm-up.

The CPU and speed measurements were collected in separate
measurement windows during the same 18-instance session.

The maximum tested configuration was 18 instances.
Further scaling was stopped due to host thermal concerns.
The maximum sustainable instance count was not established.

The direct in-engine CAN callback profiling is the primary
performance evidence. Whole-process CPU measurements are
supporting evidence and include the simulator workload.

## 9. Limitations

The workspaces contain two internal virtual CAN nodes.

Running multiple PICSimLab instances measures host performance
and concurrent simulation capacity, but does not demonstrate
communication between independent PICSimLab instances.

Shared-clock architecture, receiver error recovery and additional
CAN protocol features are deferred to the design and subsequent
implementation milestones.
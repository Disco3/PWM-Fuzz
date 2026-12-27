# PWM-Fuzz

A guitar fuzz effect for the Daisy Seed3 Pedal Dev Kit, inspired by Tim Escobedo's analogue PWM fuzz circuit. The firmware models an LM386 amplifier, two CD40106 Schmitt-trigger inverters and an RC pulse-width network, with a controllable clean/fuzz mix.

**Current production firmware: V1.0.0.**
Public release pending final third-party runtime notices.

This independent project is not an official Daisy product. The circuit is a simplified behavioural model; it has not been directly tone-matched against the original analogue circuit.

## Quick start

1. Connect a standard **9 V DC, centre-negative** pedal supply to the Dev Kit barrel jack. USB alone can power the Seed3 and controls but does not provide the analogue supply needed for normal guitar audio.
2. Connect the guitar to **IN LEFT** and the amplifier to **OUT LEFT** or **OUT RIGHT**.
3. Allow the two-second startup mute and 250 ms fade-in to finish. The pedal starts in digital bypass.
4. Press FSW1 to engage the effect. Start with the six knobs near halfway, then adjust to taste.

The default firmware processes the left input and sends identical audio to both outputs. Right input is unused in mono mode.

## Controls

| Control | Function | Range / behaviour |
| --- | --- | --- |
| VR1 | PWM width | Virtual RC resistance 1–500 kΩ; changes pulse duration and texture. The low end can produce very little wet signal. |
| VR2 | PWM level | 0–100% wet-path amplitude before mixing |
| VR3 | Blend | Fully dry to fully wet |
| VR4 | LM386 gain | 20–200× virtual amplifier gain |
| VR5 | Hysteresis | 0.5–3.5 V switching hysteresis of the first virtual CD40106 stage |
| VR6 | Master | 0–2× effect-path gain; does not alter steady-state bypass level |
| FSW1 | Bypass | Toggle between clean digital bypass and effect |
| FSW2 | DFU gesture | Hold with FSW1; no separate effect function |

LED1 indicates effect engagement. The red channel of RGB LED2 indicates **intentional virtual LM386 clipping**, with approximately 150 ms peak hold; it is not a digital output overload indicator. This indication is suppressed in bypass. The Seed3 onboard status LED flashes as a main-loop heartbeat. The other toggles, tactile buttons, expression and MIDI are not assigned effect functions in this firmware.

## Signal path

```mermaid
flowchart TD
    I[Left input] --> D[Dry alignment delay]
    I --> U[8x interpolation]
    U --> L[Virtual LM386]
    L --> S[CD40106 inverter]
    S --> R[4.7 nF RC network]
    R --> T[Second CD40106 inverter]
    T --> F[FIR decimation and DC block]
    F --> P[PWM level VR2]
    P --> M[Wet/dry blend VR3]
    D --> M
    M --> G[Master VR6]
    D --> B[Digital bypass crossfade]
    G --> B
    B --> A[Startup mute and fade]
    A --> O[Left and right outputs]
```

The simplified LM386 model is biased at 4.5 V on a virtual 9 V supply and clips at 0.8 V and 8.2 V. The Schmitt-trigger models retain state between thresholds. The RC model uses exponential decay and input clamping. These are behavioural models, not transistor-level circuit simulations.

## Technical configuration

| Setting | Stable default |
| --- | --- |
| Hardware audio rate | 48 kHz (measured on the Dev Kit) |
| Oversampling | 8×, 384 kHz internal |
| Decimation | 193-tap Blackman-windowed FIR, nominal 18 kHz cutoff |
| Dry/bypass alignment | 12 hardware-rate samples (0.25 ms at 48 kHz); not total pedal latency |
| Wet DC blocking | 10 Hz nominal cutoff |
| Startup mute / fade | 2 s / 250 ms |
| Channel mode | Mono input, dual-mono output |
| Compiler | -O2; debug symbols enabled |
| USB diagnostics / CPU monitoring | Both disabled in stable firmware |

### Development measurements

The V0.9.1-dev10 hardware tests recorded a 22.681% peak audio-callback CPU load in CPU-only reporting and 29.187% peak with full diagnostics in the audio test. The headroom test reached approximately 44% of digital full-scale output (about 7.1 dB remaining). These are observed development-build measurements, not guaranteed worst-case limits or whole-processor utilization. Different inputs and control settings may yield different results.

USB disconnect/reconnect while powered by 9 V, serial monitor reconnection, standalone 9 V startup followed by USB connection, guitar audio and the dual-footswitch DFU gesture were verified on the Dev Kit. Production-configuration acceptance testing was subsequently reported successful.

## Build from source

Follow the [official Daisy Seed3 Pedal Dev Kit setup guide](https://github.com/daisyaudio/Seed3-DevKit-Pedal) to install the Arm GNU toolchain and Daisy libraries. The project expects the following sibling directories:

```text
DaisyExamples/
  libDaisy/
  DaisySP/
  PWM-Fuzz/
```

From the DaisyExamples directory:

```sh
git clone https://github.com/Disco3/PWM-Fuzz.git
cd PWM-Fuzz
cat dependencies.txt
```

The known working library revisions and compiler are recorded in [dependencies.txt](dependencies.txt). In a dedicated development checkout, the following commands restore the recorded library revisions (detached HEAD). Do not run them over uncommitted library changes. The revisions must be available in the local Git repositories; fetch them if necessary.

```sh
git -C ../libDaisy checkout 03fa8c517bb8e81d2f4a26245b28b822d0197afd
git -C ../libDaisy submodule update --init --recursive
git -C ../DaisySP checkout 599511b740f8f3a9b8db72a0642aa45b8a23c3a3
git -C ../DaisySP submodule update --init --recursive
make -C ../libDaisy clean && make -C ../libDaisy
make -C ../DaisySP clean && make -C ../DaisySP
make clean && make
```

The application output is `build/PWM-Fuzz.bin`. The Makefile includes the patched STM32 CDC header directory required by the optional USB logger. Other library revisions may require adjustments. These instructions reflect the recorded working setup; a fresh-machine rebuild has not been independently verified.

## Programming

Connect the computer to the USB-C port **on the Seed3 module**, not the separate USB-C port on the Dev Kit. Turn the amplifier down before programming.

- From running PWM-Fuzz firmware: hold FSW2 first, then FSW1, for at least two seconds. The firmware stops audio, alternates LED1 and blue LED2 three times and enters STM32 DFU mode. Release both switches after the gesture.
- Manual recovery or first programming: hold the Seed3 BOOT button, press and release RESET, then release BOOT.

With the Seed3 in DFU mode, run:

```sh
make program-dfu
```

For an archived binary, use the [Daisy Web Programmer](https://flash.daisy.audio/) and select the required file from [firmware/](firmware/). The current stable binary is [PWM-Fuzz-V1.0.0.bin](firmware/PWM-Fuzz-V1.0.0.bin). Development binaries are retained for historical testing and rollback.

## Diagnostics

In `src/main.cpp`, enable `ENABLE_CPU_MONITOR` for CPU reporting and/or `ENABLE_DIAGNOSTICS` for detailed signal measurements. Rebuild and reflash. The normal release has both disabled. On macOS, find the Seed3 serial device with:

```sh
ls /dev/cu.usbmodem*
```

Open the matching device in a serial monitor, or run `cat /dev/cu.usbmodemXXXX | tee PWM-Fuzz-test.txt` using its actual device name. Close the monitor before entering DFU.

Full reports include dry, full wet, scaled wet and output peak/RMS in millionths of full scale (1,000,000 = full-scale amplitude), DC offset, virtual LM386 voltage/clipping, PWM duty and pulse timing, and CPU load if enabled.

The USB logger submits complete reports without an indefinite retry loop. Unavailable or busy USB can cause reports to be dropped; audio and DFU should remain operational. It depends on the tested STM32 CDC layout and must be called only in the main loop, not the audio callback. Do not initialize the standard libDaisy USB logger concurrently on the same peripheral.

## Source organization

| File | Purpose |
| --- | --- |
| `src/main.cpp` | Hardware integration, audio path, controls, reporting |
| `src/lm386.*` | Virtual amplifier |
| `src/cd40106.*` | Schmitt-trigger inverter |
| `src/rc_network.*` | RC network |
| `src/oversampling.h` | Interpolation, FIR decimation, dry delay |
| `src/diagnostics.h` | Audio-rate and internal-rate measurement |
| `src/dfu_bootloader.h` | Reusable debounced DFU gesture; update in audio callback, service in main loop |
| `src/startup_mute.h` | Reusable output envelope; advance once per hardware-rate frame |
| `src/usb_logger.h` | Reusable main-loop USB CDC report logger |
| `src/main.cpp.original` | Retained upstream Pedal Dev Kit template for reference |

## History and attribution

See [CHANGELOG.md](CHANGELOG.md) for release history and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for dependency and template provenance. The original analogue circuit inspiration is credited to Tim Escobedo. Daisy hardware and library names identify compatibility only.

Project licensing and the complete third-party notice inventory are being finalized for V1.0.0. Public access to this repository is not a substitute for a license grant; third-party components retain their respective licenses.

## License

Original PWM-Fuzz contributions are licensed under the
MIT License. See LICENSE.

Third-party components retain their respective licenses.
The compiled firmware incorporates third-party software
and is not licensed exclusively under MIT.

STM32 USB middleware is subject to STMicroelectronics
SLA0044 and its applicable restrictions.

See THIRD_PARTY_NOTICES.md and licenses/ for details.

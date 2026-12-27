# Changelog

Development history reconstructed from repository commits and hardware validation records. Firmware version identifiers are retained as originally used.

## V1.0.0 — Release preparation

- First fully validated production firmware.
- 8× oversampling at 384 kHz.
- Mono input with dual-mono output.
- Diagnostics and CPU monitoring disabled.
- All hardware acceptance tests passed.
- MIT license adopted for original project code.
- Firmware size: 88,092 bytes.
- SHA-256 checksum provided.
- No changes to DSP algorithms from V0.9.1.

### Historical binary correction

The archived V0.9.1 binary was identified as a
V0.9.1-dev10 diagnostic build.

V1.0.0 is the verified production build, with
diagnostic code removed by the compiler and linker,
reducing binary size by 15,512 bytes (14.97%).

## V0.9.1 — 2026-12-24

Stable checkpoint (commit `5877378d`).

- Default to mono input/dual-mono output, 8× oversampling, -O2 optimization, and diagnostics/CPU monitoring disabled.
- Master gain range of 0–2×; tested digital output headroom of approximately 7.1 dB in development diagnostics.
- Retain the two-second startup mute and 250 ms fade, dual-footswitch DFU, and optional non-blocking USB report logger.
- Hardware validation included normal guitar audio, USB hot-plug on 9 V, cold startup on 9 V before USB connection, and footswitch DFU.

### V0.9.1 development checkpoints

| Version | Changes |
| --- | --- |
| dev10 | Reusable non-blocking USB logger; CDC readiness checks and persistent buffers; required CDC include path; initial hardware validation |
| dev9 | Double master volume range; disable blocking USB logging pending a replacement |
| dev8 | Adopt -O2 compiler optimization |
| dev7 | Split audio-rate and oversampled diagnostics; independent CPU monitoring |
| dev6 | Reusable startup mute and fade-in |
| dev5 | Extract reusable DFU bootloader module |
| dev4 | Dual-footswitch STM32 DFU gesture |
| dev3 | 8× mono oversampling at 384 kHz |
| dev2 | Configurable mono/stereo DSP |
| dev1 | Avoid waiting for a USB host at diagnostic startup |

## V0.9

- 4× oversampling, FIR anti-aliasing/decimation, and dry-path delay alignment.

## V0.8

- Signal diagnostics and measured audio calibration.

## V0.7

- Adjustable CD40106 hysteresis.

## V0.6

- Virtual TL072 wet/dry mixer and PWM output calibration.

## V0.5

- Smoothed PWM output level control.

## V0.4

- RC pulse-width network and second CD40106 inverter.

## V0.3

- First CD40106 Schmitt-trigger inverter.

## V0.2.1

- LM386 input calibration and clipping indicator.

## V0.2

- Initial virtual LM386 amplifier.

## V0.1

- Initial Daisy Seed3 PWM-Fuzz project and firmware checkpoint.

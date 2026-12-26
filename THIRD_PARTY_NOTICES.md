# Third-party provenance and license review

This file records known origins and dependencies for release preparation. It is **not yet a complete redistribution notice package**.

## Circuit inspiration

Tim Escobedo's analogue PWM fuzz circuit inspired the behavioural DSP model. The project does not claim an exact tonal reproduction or ownership of the original circuit or documentation.

## Daisy software and template

- [libDaisy](https://github.com/daisyaudio/libDaisy), revision `03fa8c517bb8e81d2f4a26245b28b822d0197afd` (see dependencies.txt). Provides hardware support, USB and the Pedal Dev Kit template.
- [DaisySP](https://github.com/daisyaudio/DaisySP), revision `599511b740f8f3a9b8db72a0642aa45b8a23c3a3`. Listed as a build dependency.
- `src/main.cpp.original` is the retained upstream Pedal Dev Kit example; portions of project initialization and the Makefile originate from that template.
- [Official Seed3 Pedal Dev Kit repository](https://github.com/daisyaudio/Seed3-DevKit-Pedal) describes its hardware design license separately from software licenses.

The upstream libDaisy and DaisySP projects identify their main software licenses as MIT. Their original copyright and license notices must be preserved where applicable. This does not establish the licenses of every nested driver or middleware component.

## Firmware binaries

The repository retains firmware binaries under `firmware/`. Linked library code and startup/runtime components may carry additional terms. The current build configuration uses STM32 hardware support and USB device middleware and enables FatFs support. Actual linked components and their notices must be checked against the build and pinned library revisions.

## Before V1.0.0

- Confirm the license for original PWM-Fuzz contributions (MIT proposed).
- Obtain exact upstream copyright and license texts from the pinned library checkouts, including the Pedal Dev Kit template and applicable nested dependencies.
- Review the link map and historical binary provenance to identify notices and any redistribution obligations.
- Include applicable notices with source and binary distributions. Do not replace third-party licenses with the project's proposed license.

The complete license/notice package has not yet been finalized. This document does not grant additional rights to third-party materials.

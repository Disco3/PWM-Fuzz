# Third-party notices — PWM-Fuzz V1.0.0

## Scope

Original PWM-Fuzz contributions are licensed under MIT (see `LICENSE`). Third-party code retains its own licenses. The compiled firmware is a mixed-license distribution for the Daisy Seed3 Pedal Dev Kit (STM32); it is not licensed exclusively under MIT. The accompanying texts include notices for build dependencies as well as libraries identified in a development-build linker map. Inclusion of a notice does not establish that every component named in it is linked into the final binary.

## Attribution and pinned dependencies

- Tim Escobedo: inspiration from the original analogue PWM fuzz circuit. This project is an independent behavioural model, not a verified exact tonal reproduction.
- [libDaisy](https://github.com/daisyaudio/libDaisy), commit `03fa8c517bb8e81d2f4a26245b28b822d0197afd`: Copyright (c) 2019 Electrosmith. MIT. Includes the Pedal Dev Kit hardware support; the retained template `src/main.cpp.original`, application initialization and Makefile derive from the upstream example. PWM-Fuzz modifies the template for this application. See `licenses/libDaisy-MIT.txt`.
- [DaisySP](https://github.com/daisyaudio/DaisySP), commit `599511b740f8f3a9b8db72a0642aa45b8a23c3a3`: Copyright (c) 2020 Electrosmith, Corp.; includes notices for Plaits (2016 Emilie Gillet) and Soundpipe (2015 Paul Batchelor). MIT; see `licenses/DaisySP-MIT.txt`.
- STM32 HAL: Copyright 2017 STMicroelectronics. BSD 3-Clause; see `licenses/STM32-HAL-BSD-3-Clause.txt`.
- STM32 CMSIS Device: Copyright 2017 STMicroelectronics. Apache 2.0; see `licenses/STM32-CMSIS-Device-Apache-2.0.txt`.
- CMSIS 5 and CMSIS-DSP: Apache 2.0; see the corresponding files in `licenses/`.
- STM32 USB Host and USB Device middleware: copyright (c) 2015 STMicroelectronics, all rights reserved (as recorded in the inspected core/CDC source headers). USB Host references SLA0044 directly; the USB Device library refers to its root license, SLA0044 Rev5, February 2018. libDaisy's patched CDC file retains the ST copyright and refers to the component license. See `licenses/STM32-USB-Device-SLA0044.txt`. ST middleware is not relicensed under MIT; its use and execution are restricted to ST-manufactured or ST-authorized microcontrollers/processors under the applicable terms. The patched component's applicable terms and any additional file-level notices remain those of the respective copyright holders.
- FatFs R0.12c, Copyright (C) 2017, ChaN: permissive terms; see `licenses/FatFs-R0.12c-notice.txt` (from the installed source header).

## Compiler runtime

Built with Arm GNU Toolchain 15.3.rel2, GCC 15.3.1 (20260627). The inspected development linker map identifies libgcc, libstdc++_nano, libc_nano, libm, and libnosys (Newlib/Libgloss). The GCC Runtime Library Exception 3.1 provides additional permissions for covered runtime code under its specified conditions; it does not relicense independent third-party modules. Newlib and Libgloss contain multiple separately licensed contributions.

The following are verbatim, complete component sections extracted from the release's official EULA.txt (one of two identical copies of each section). They include some notices for components not necessarily used in PWM-Fuzz:

- `licenses/Arm-GNU-15.3.rel2-GCC-notices.txt`
- `licenses/Arm-GNU-15.3.rel2-Newlib-Libgloss-notices.txt`

Source manifest from the official [Arm GNU Toolchain 15.3.rel2 release](https://gitlab.arm.com/tooling/gnu-toolchains-for-arm/-/tree/releases/15.3.rel2):

| Component | Source revision |
| --- | --- |
| GCC | `7909a9f85f30b69c6313feae1d4e5872d8f1cdf1` |
| Newlib/Libgloss | `854594be786023d7e92c9352d8f54e64f9fb36eb` |

[Official source snapshot](https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain/15.3.rel2/arm-gnu-toolchain-src-snapshot-15.3.rel2.tar.xz). Individual source files can carry additional terms; their original notices remain applicable.

## Build and archive provenance

The previously supplied linker map was associated with the earlier V0.9.1-era build, not independently verified against the V1.0.0 production binary. It showed FatFs compiled but discarded, no DaisySP archive members retained, and no evidence of DaisySP-LGPL linkage. The final production map must be checked separately for its retained components; this notice inventory does not certify every linked source file or historical binary. Historical archives are not necessarily covered by the exact V1.0.0 build configuration. In particular, the historical V0.9.1 binary contains a V0.9.1-dev10 diagnostic header. V1.0.0 disables diagnostic reporting and CPU monitoring and is the verified 88,092-byte production build.

## Distribution

Keep `LICENSE`, this notice document, and the applicable license texts with distributed firmware. Do not apply the project MIT license to third-party code. This inventory is based on the supplied upstream license files, source headers, release EULA, manifest and prior linker map; it is not an independent legal certification of redistribution compliance.

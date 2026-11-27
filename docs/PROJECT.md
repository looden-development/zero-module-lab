# Zero Module Lab — Project plan

**Connect. Test. Explore.** Developed by **Looden Development**.
Target milestone: **v0.0.1 — Foundation**. Project mode: **FAST MODE**.

## Purpose and vision

ZML aims to become a practical portable hardware laboratory for the M5Stack
Cardputer Zero, extending beyond bus scanning to useful module-specific testing
and exploration. The initial focus is M5Stack Units and compatible accessories;
future extension to third-party and custom modules is part of the vision.

ZML is an independent, free and open-source community project under the
[MIT license](../LICENSE), not an official M5Stack product or an endorsed partnership.
Long-term goals include community contributions and possible collaboration with
M5Stack, including requesting hardware samples after a functional application has
been publicly demonstrated. These are aspirations, not current arrangements.

## Current scope and roadmap

The repository bootstrap contains documentation only. There is no application,
CMake project, dependency stack, CI workflow or hardware verification yet.
The milestone target is not a published release, and this phase authorizes no
physical hardware access. Stop after ZML-01 until further work is authorized.

| Phase | Scope | Status |
| --- | --- | --- |
| ZML-00: Connectivity Preflight | GitHub connectivity, including ZML-00B SSH and local tool checks | Completed |
| ZML-01: Repository Bootstrap | Six-file documentation baseline and initial commit | Ready for review |
| ZML-02: Build & Platform Foundation | Build foundation and early target environment verification | Planned |
| ZML-03: Application Shell | Keyboard navigation and lightweight graphical application shell | Planned |
| ZML-04: ENV-II Vertical Slice | First useful module flow, subject to compatibility verification | Planned |

ENV-II is the preferred first vertical slice. The remaining inventory is outside
the initial implementation milestone. Later phases require separate authorization.

## Provisional technical direction

- Native C++ application with a CMake build system.
- Linux-native hardware interfaces and an ARM64 target for M5Stack Cardputer Zero.
- x86-64 development and simulation environment.
- Native 320 × 170 display resolution and full keyboard navigation.
- Lightweight graphical interface with dark and light themes.
- Modular hardware drivers, a hardware abstraction layer and a mock hardware backend
  for development and automated testing.
- Low CPU and RAM use, no unnecessary background services, and extension points for
  future third-party and custom modules.

The proposed architecture is provisional. Do not freeze the C++ standard,
graphics library, dependency stack, SDK, BSP version or detailed driver architecture.
Provisional boundaries separate the application shell, module-specific behavior,
hardware abstraction and real/mock backends; add structure only when a vertical
slice requires it.

Previous Cardputer Zero projects encountered ARM cross-compilation and BSP
compatibility problems, according to the project owner. Early verification of the
target build environment and BSP compatibility is therefore a priority for ZML-02.
Local development tools or a successful x86-64 build alone do not validate the
ARM64 target environment.

## Planned application capabilities

- Module library, manual module selection and module compatibility information.
- Safe device detection and communication through validated module-specific operations.
- Module-specific interactive test screens, live sensor readings and real-time graphs.
- Input/output diagnostics and RGB LED controls where supported.
- Safe bus diagnostics, clear error messages and connection status.
- Optional CSV data export.

Universal automatic module identification is explicitly not an initial release
requirement. An I2C address alone is insufficient to identify arbitrary hardware.
Bus diagnostics must comply with [HARDWARE_SAFETY.md](HARDWARE_SAFETY.md).

## Preliminary hardware inventory

This table records the project owner's preliminary hardware collection and intended
functionality. It is not a verified compatibility list. Exact variants, electrical
compatibility, interfaces, protocols and capabilities must be verified against
official documentation before implementation.

| Module | Planned functionality | Support |
| --- | --- | --- |
| M5Stack Unit ENV-II | Temperature, humidity and pressure | Planned |
| M5Stack Unit Joystick2 | X/Y axes, button and RGB | Planned |
| M5Stack Unit Scroll | Encoder, button and RGB | Planned |
| M5Stack Unit Step16 | Rotary position and display | Planned |
| M5Stack Unit ByteButton | Buttons and RGB LEDs | Planned |
| M5Stack Unit PaHub v2.1 | I2C channel management | Planned |
| M5Stack Unit EXT.IO2 | GPIO, ADC and PWM | Planned |
| M5Stack Unit Dual Button | Digital input testing | Planned |
| M5Stack Unit RGB | RGB LED control | Planned |
| M5Stack Unit FlashLight AW3641 | Light control | Planned |
| M5Stack Unit Infrared | IR diagnostics | Planned |
| M5Stack Cap LoRa-1262 | LoRa and GNSS diagnostics | Planned |

The target platform itself is Planned, with no project-owner hardware verification.

## Support classification and evidence

| Status | Meaning |
| --- | --- |
| Planned | Not implemented. |
| Experimental | Implemented but not physically verified. |
| Hardware Verified | Successfully tested on physical hardware by the project owner. |

Record community-reported compatibility separately from project-owner verification.
Simulation and automated test results never establish physical hardware verification.
For physical results, record exact hardware revisions, software/OS versions, setup,
test scope, date, tester and limitations; verification applies only to that tested scope.

## Development roles

| Role | Responsibilities |
| --- | --- |
| Project Owner | Final project decisions, physical hardware testing, UX evaluation and release acceptance. |
| ChatGPT | Architecture and technical design, documentation, planning, Codex task preparation, code review, authorized GitHub repository management, safety and quality assessment. |
| Codex | Implementation, compilation, automated testing, debugging and repository changes within the authorized scope. |
| GitHub Actions | Future automated builds, automated tests and continuous integration; no workflows are introduced during bootstrap. |

## Development process

Prefer small functional vertical slices and working implementations over lengthy
theoretical design phases. Avoid administrative overhead, excessive abstractions
and premature optimization. Use focused automated tests and appropriate regression
testing; reserve extensive independent audits for high-risk changes. Keep hardware
safety strict and the application lightweight and maintainable.

GitHub is the sole primary development platform and single source of truth.
After bootstrap, use feature branches and pull requests. Merges and releases require
explicit authorization. Forgejo may later serve exclusively as a private, one-way
backup mirror; no mirror is configured or authorized by this bootstrap.

Repository documentation is in English. Project-owner communication with ChatGPT
is in Czech. Persistent contribution and agent rules are in [AGENTS.md](../AGENTS.md).

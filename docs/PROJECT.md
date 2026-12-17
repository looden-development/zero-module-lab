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

The foundation provides a minimal `0.0.1-dev` command-line application, CMake
builds, CTest checks and GitHub Actions. The project owner accepted the ARM64
CLI on physical Cardputer Zero hardware on 2026-11-30. ZML-03 adds a keyboard-driven
graphical shell, a desktop simulator, a catalog and persistent appearance
settings. Physical hardware access requires separate authorization.
[CLI physical acceptance record](BUILD.md#zml-02h-physical-acceptance)

| Phase | Scope | Status |
| --- | --- | --- |
| ZML-00: Connectivity Preflight | GitHub connectivity, including ZML-00B SSH and local tool checks | Completed |
| ZML-01: Repository Bootstrap | Six-file documentation baseline and initial commit | Completed (independent review passed) |
| ZML-02: Build & Platform Foundation | Build foundation and early target environment verification | Completed and integrated |
| ZML-03: Application Shell | Graphical shell, module catalog and appearance settings | Completed, integrated and Hardware Verified for the tested configuration |
| ZML-04A: ENV-II Discovery & Safety Design | Electrical, platform and protocol review | Completed. Mock approved. Live hardware blocked. |
| ZML-04B: ENV-II Mock Vertical Slice | SHT30/BMP280 protocol logic, mock measurements and graph | Owner acceptance complete and integrated through PR #3. ENV-II remains Experimental (mock only). [Acceptance record](BUILD.md#zml-04b-owner-acceptance) |
| ZML-05: Safe Bus Diagnostics | Manual metadata-only I2C, SPI, UART and Grove/EXT inventory | Owner acceptance complete on desktop and Cardputer Zero. Hardware Verified for the tested configuration and observed metadata-only behavior. Integrated through PR #4. [Acceptance record](BUILD.md#zml-05-owner-acceptance) |
| ZML-06A: Lab Sessions Foundation | Manage named templates and persist versioned module-instance configuration and planned routes | Integrated through PR #5, with post-merge CI passed. Owner accepted ZML-06A.3 on Cardputer Zero (49/49). Hardware Verified for the tested workflows with private tmpfs storage. [Acceptance record](BUILD.md#zml-06a-owner-acceptance) |
| ZML-06B: Session Builder | Edit multiple instances, offline route plans and per-instance ENV-II default graphs in existing templates | Integrated through PR #6 with post-merge CI passed. Owner accepted ZML-06BH (8/8) and the ZML-06B.1 Backspace regression on the integrated ZML-07AB candidate (3/3). No session execution, physical detection or active peripheral access. [Acceptance and tested candidates](BUILD.md#zml-06b-owner-acceptance) |
| ZML-06C: Session Explorer | Inspect saved topology and run transient mock availability and readiness checks | Cardputer Zero mock-GUI owner acceptance passed 10/10 on 2026-12-14. Records are read-only, Continue opens a summary, and active peripheral access remains blocked. [Owner acceptance](SESSION-EXPLORER.md#cardputer-zero-owner-acceptance) |
| ZML-06D: Session Runtime | Start and discard up to 16 independent mock instances from Explorer | Cardputer Zero mock-GUI owner acceptance passed 8/8 on 2026-12-14. Experimental (mock only). Active peripheral access BLOCKED. [Owner acceptance](SESSION-RUNTIME.md#cardputer-zero-owner-acceptance) |
| ZML-06E | Initialize each available mock from its saved configuration at Start | Cardputer Zero mock-GUI owner acceptance passed 7/7 on 2026-12-16. Experimental (mock only). Active peripheral access BLOCKED. [Owner acceptance](SESSION-RUNTIME.md#zml-06e-owner-acceptance) |
| ZML-07AB: Module Expansion | Six interactive module mock diagnostics with five types of offline LED preset plans | Cardputer Zero mock-GUI owner acceptance passed 9/9. APPLaunch restoration passed. Integrated through PR #7 with post-merge CI passed. The seven modules remain Experimental (mock only), with active hardware access blocked. [Owner acceptance](MODULE-MOCKS.md#cardputer-zero-owner-acceptance) |
| ZML-07CD: Remaining Module Expansion | PaHub, EXT.IO2, FlashLight, Infrared and Cap LoRa-1262 mock diagnostics and offline plans | All twelve catalog entries have functional mocks. Cardputer Zero mock-GUI owner acceptance passed 10/10, with APPLaunch restoration passing. All twelve remain Experimental (mock only). Active hardware access is blocked. [Owner acceptance](MODULE-MOCKS-07CD.md#cardputer-zero-owner-acceptance) |
| ZML-08A — Electrical review | [PaHub v2.1 and ENV-II V1.2](PAHUB-ENV-II.md) | Owner reported 12/12 unpowered supply and ground continuity checks on 2026-12-17. Powered hub unqualified. Direct and hub-mediated ENV-II access blocked. |
| ZML-08B — PaHub preflight | [Host metadata report](BUS-DIAGNOSTICS.md#zml-08b-pahub-preflight) | Experimental CLI. Cardputer preflight acceptance pending. Active peripheral access BLOCKED. |

Live operation remains outside this milestone and requires separate
authorization.

## Technical debt

- **LOW-01 — Addressed in ZML-03.** CI checks ARM64 ELF class, architecture,
  interpreter, dynamic dependencies and symbol versions against the reviewed
  runtime requirements.
- **LOW-04 — Open, non-blocking.** Investigate desktop RSS and PSS associated with
  SDL framebuffer backend selection.
- **LOW-05 — Closed.** Record the VCC-side pull-up evidence on the owner's
  unpowered ENV-II V1.2. M5Stack replied on 2026-12-11. The
  [electrical review](PAHUB-ENV-II.md) keeps live access blocked. [Owner measurements](ENV-II.md#low-05-owner-electrical-evidence)
- **LOW-06 — Open, non-blocking.** The SDL startup test expects the mock to
  sample before its 350 ms quit timer fires. A heavily loaded runner could
  delay startup or event handling enough to make this timing check fail.
- **LOW-07 — Closed in ZML-05.1.** Empty partial I2C, SPI and UART snapshots
  are identified separately from complete empty inventories.
- **LOW-08 — Open, non-blocking.** Shutdown waits for the metadata worker.
  In-progress filesystem operations cannot be cancelled by the worker and
  their duration is not strictly bounded. Normal refresh and APPLaunch
  restoration passed owner acceptance. [Worker shutdown](BUS-DIAGNOSTICS.md#worker-shutdown-low-08)
- **LOW-09 — Open, non-blocking.** Explicit session loads and saves run in the
  GUI thread. Slow filesystem operations, including `fsync`, may temporarily
  delay responsiveness.
- **LOW-10 — Closed in ZML-06A.1.** Fault injection verifies pre-publication
  preservation, uncertain durability after a directory sync failure, and
  sync-only retry. This is not a physical crash test. [Session storage](LAB-SESSIONS.md#location-and-failure-behavior)
- **MED-01 — Closed in ZML-06A.1.** New session records remain owner-readable
  under restrictive umasks in existing usable storage. [Session storage](LAB-SESSIONS.md#location-and-failure-behavior)
- **MED-02 — Closed / Human Verified in ZML-06A.3.** Native Shift, punctuation,
  text-entry isolation and navigation passed on the tested Cardputer Zero
  configuration. [Physical acceptance](BUILD.md#zml-06ah-cardputer-zero-owner-acceptance)

## Provisional technical direction

- Native C++17 application with a CMake build system.
- Linux ARM64 target for M5Stack Cardputer Zero and native Linux x86-64 development.
- Planned Linux-native hardware interfaces and simulated hardware for development.
- Shared 320 × 170 software renderer with SDL2 on desktop and fbdev/evdev on
  Cardputer Zero. The shell uses full keyboard navigation and three skins with
  independent Dark and Light modes.
- Modular hardware drivers, a hardware abstraction layer and a mock hardware backend
  for development and automated testing.
- Low CPU and RAM use, no unnecessary background services, and extension points for
  future third-party and custom modules.

The C++ standard, toolchain and graphics backends are selected for the current
shell and remain provisional for future phases.
Add structure for the application shell, module behavior and real or mock backends
as each vertical slice requires it.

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
| M5Stack Unit ENV-II | Temperature, humidity and pressure | Experimental (mock only, live hardware blocked) |
| M5Stack Unit Joystick2 | X/Y axes, button and RGB | Experimental (mock only, live hardware blocked) |
| M5Stack Unit Scroll | Encoder, button and RGB | Experimental (mock only, live hardware blocked) |
| M5Stack Unit Step16 | Rotary position and display | Experimental (mock only, live hardware blocked) |
| M5Stack Unit ByteButton | Buttons and RGB LEDs | Experimental (mock only, live hardware blocked) |
| M5Stack Unit PaHub v2.1 | I2C channel management | Experimental (mock only, live hardware blocked) |
| M5Stack Unit EXT.IO2 | GPIO, ADC and PWM | Experimental (mock only, live hardware blocked) |
| M5Stack Unit Dual Button | Digital input testing | Experimental (mock only, live hardware blocked) |
| M5Stack Unit RGB | RGB LED control | Experimental (mock only, live hardware blocked) |
| M5Stack Unit FlashLight AW3641 | Light control | Experimental (mock only, live hardware blocked) |
| M5Stack Unit Infrared | IR diagnostics | Experimental (mock only, live hardware blocked) |
| M5Stack Cap LoRa-1262 | LoRa and GNSS diagnostics | Experimental (mock only, live hardware blocked) |

Cardputer Zero CLI support is **Hardware Verified** for the tested AArch64 unit
with Debian 13.7 (Trixie), kernel `6.18.39+rpt-rpi-v8` and glibc 2.41. The
verification covers the tested CLI behaviors on that configuration.
[Physical acceptance record](BUILD.md#zml-02h-physical-acceptance)

The Cardputer Zero graphical shell and ZML-03H.1 navigation are
**Hardware Verified** for the configuration and behaviors tested by the project owner.
[GUI physical acceptance record](BUILD.md#zml-03h-physical-gui-acceptance)
[Targeted hardware regression record](BUILD.md#zml-03h1-targeted-hardware-regression)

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
| GitHub Actions | Native Debug and Release builds and tests, plus an ARM64 Release cross-build and ELF assertions. |

## Development process

Prefer small functional vertical slices and working implementations over lengthy
theoretical design phases. Avoid administrative overhead, excessive abstractions
and premature optimization. Keep automated regression coverage cumulative and
apply required CI to implementation changes. Use change-impact analysis to focus
owner QA on affected behavior and reuse accepted evidence for unchanged behavior.
For typical small milestones, roughly 5–10 owner checks or fewer are usually
enough. Use broader integration QA for meaningful releases or where risk justifies
it. Hardware safety and other high-risk work retain stricter validation.
[Risk-based validation policy](../AGENTS.md#risk-based-validation)

GitHub is the sole primary development platform and single source of truth.
After bootstrap, use feature branches and pull requests. Merges and releases require
explicit authorization. Forgejo may later serve exclusively as a private, one-way
backup mirror; no mirror is configured or authorized by this bootstrap.

Repository documentation is in English. Project-owner communication with ChatGPT
is in Czech. Persistent contribution and agent rules are in [AGENTS.md](../AGENTS.md).

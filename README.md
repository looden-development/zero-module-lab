# Zero Module Lab (ZML)

**Connect. Test. Explore.**

Developed by **Looden Development**. Target platform: **M5Stack Cardputer Zero**.

Zero Module Lab aims to turn a pocket computer into a practical portable hardware
laboratory for connecting, testing and exploring modules. The initial focus is
M5Stack Units and compatible accessories, with future support for third-party and
custom hardware.

## Status

Early development. The current target milestone is **v0.0.1 — Foundation**.
The `0.0.1-dev` command-line application builds for Linux x86-64 and Cardputer
Zero ARM64. Cardputer Zero CLI support is **Hardware Verified** for the tested
AArch64 configuration with Debian 13.7 (Trixie), kernel `6.18.39+rpt-rpi-v8`
and glibc 2.41. ZML-02 is complete and integrated. The graphical shell and
ZML-03H.1 navigation are **Hardware Verified** for the tested Cardputer Zero
configuration and behaviors. ZML-03 is integrated. The ZML-04B mock passed
owner acceptance on desktop (16/16) and Cardputer Zero (22/22) and is integrated
through PR #3. ENV-II remains **Experimental (mock only)**. Live Grove
is blocked. At the ZML-04B milestone, the other 11 modules were **Planned**.
[CLI physical acceptance record](docs/BUILD.md#zml-02h-physical-acceptance)
[GUI physical acceptance record](docs/BUILD.md#zml-03h-physical-gui-acceptance)
[Targeted hardware regression record](docs/BUILD.md#zml-03h1-targeted-hardware-regression)
[ENV-II mock acceptance and runtime baseline](docs/BUILD.md#zml-04b-owner-acceptance)
[ENV-II implementation and safety record](docs/ENV-II.md)

ZML-05 passed owner acceptance on desktop (29/29) and Cardputer Zero (28/28).
Bus Diagnostics is **Hardware Verified** for the tested Cardputer Zero
configuration and observed metadata-only behavior. Active peripheral access
remains blocked. ZML-05 was integrated through PR #4 and post-merge CI passed.
[Bus Diagnostics acceptance and runtime baseline](docs/BUILD.md#zml-05-owner-acceptance)
[Bus Diagnostics metadata and safety](docs/BUS-DIAGNOSTICS.md)

ZML-06A adds **Lab Sessions** for creating, renaming, duplicating and deleting
saved experiment templates. Templates describe offline plans. The owner
reported **37/37** on the ZML-06A.1 desktop candidate
and **12/12** for the ZML-06A.2 Home shortcuts. ZML-06A.3 passed **49/49** in
physical owner QA on 2026-12-06. Lab Sessions is **Hardware Verified** for the
tested Cardputer Zero workflows, including native text input and storage
restart and isolation on private tmpfs. ZML-06A was integrated through PR #5
and post-merge CI passed.
[ZML-06A acceptance and runtime baseline](docs/BUILD.md#zml-06a-owner-acceptance)

ZML-06B adds **Edit setup** for adding, configuring and removing instances in
saved templates. It stores planned routes and ENV-II graph preferences without
running sessions or accessing peripherals. The owner reported **8/8** for the
Session Builder and **3/3** for the targeted Backspace regression. These
results were obtained on different candidates. PR #6 was integrated into
`main` and its post-merge CI passed.
[ZML-06B acceptance record](docs/BUILD.md#zml-06b-owner-acceptance)

ZML-07AB adds interactive mock diagnostics for Joystick2, Scroll, Step16,
ByteButton, Dual Button and RGB. The owner reported **9/9 PASS** for the
mock GUI on Cardputer Zero, with APPLaunch restoration also passing. The
previously accepted modules remain **Experimental (mock only)**. Active
hardware access remains blocked.
[Owner acceptance and official sources](docs/MODULE-MOCKS.md#cardputer-zero-owner-acceptance)

ZML-07CD completes mock coverage with PaHub v2.1, EXT.IO2, FlashLight, Unit IR
and Cap LoRa-1262. The owner reported **10/10 PASS** on the Cardputer Zero
mock GUI on 2026-12-10, with APPLaunch restoration also passing. All twelve
original catalog modules have functional mocks and accepted mock-GUI workflows;
they remain **Experimental (mock only)**. No physical peripheral communication,
electrical compatibility or output activation has been verified by this batch.
[Owner acceptance, variants and simulator limits](docs/MODULE-MOCKS-07CD.md#cardputer-zero-owner-acceptance)

ZML-06C adds **Open session** for exploring saved topology, inspecting
instances and simulating availability and readiness. Saved setups are
read-only in Explorer, and Continue opens a summary. The owner reported
**10/10 PASS** for the Cardputer Zero mock GUI on 2026-12-14. Active
peripheral access remains blocked.
[Session Explorer and owner acceptance](docs/SESSION-EXPLORER.md)

ZML-06D adds **Start mock session** to the readiness summary. Run up to 16
independent instances of the twelve catalog mocks. Switching views keeps
sampling and controls active until you stop and discard the run.
On 2026-12-14, the owner reported **8/8 HUMAN PASS** for the Cardputer Zero
mock GUI. Session Runtime remains **Experimental (mock only)** with active
peripheral access **BLOCKED**.
[Session Runtime owner acceptance](docs/SESSION-RUNTIME.md#cardputer-zero-owner-acceptance)

ZML-06E initializes each available mock from its saved plan when you press
**Start mock session**. RGB colors start as drafts. Output actions, sampling
and radio exchanges still require explicit input. On 2026-12-16, the owner
reported [**7/7 HUMAN PASS**](docs/SESSION-RUNTIME.md#zml-06e-owner-acceptance)
for the Cardputer Zero mock GUI. ZML-06E remains **Experimental (mock only)**.
Active peripheral access remains **BLOCKED**.
[Initial settings by module](docs/SESSION-RUNTIME.md#saved-settings-at-start)

## Build and test

On Linux x86-64, use CMake 3.20 or newer, Make, a C++17 compiler and SDL2
development files.

```sh
cmake -S . -B build/native-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native-debug --parallel
ctest --test-dir build/native-debug --output-on-failure
./build/native-debug/zero-module-lab
```

Use **F/X** to move up or down and **Z/C** to edit settings left or right.
These keys work without Fn. **WASD** and the arrow keys are alternatives.
Use **Enter** to open or save and **Esc** or **Backspace** to go back.
In a text editor, **Backspace** deletes a character and **Esc** still goes back.
On Home, keys **1–6** open Modules, Lab Sessions, Bus Diagnostics, Settings,
About and Exit in visual order. In a session name, digits type normally.
Settings provide three skins with Dark and Light modes.
[Controls, Release and ARM64 build instructions](docs/BUILD.md)

Open **Modules → Unit ENV-II → Mock demo** and press **Enter** to start
simulated readings. **Z/C** selects the graph metric. **Enter** pauses or
resumes sampling, and **Esc** stops the session and returns to module details.

Open **Bus Diagnostics** and press **Z** to collect a metadata snapshot.
The desktop simulator displays a **MOCK** fixture. Cardputer Zero describes
Linux registrations, device nodes and permissions without bus transactions.

For a text report with no module attached, use `zero-module-lab --pahub-preflight`.
This [PaHub preflight](docs/BUS-DIAGNOSTICS.md#zml-08b-pahub-preflight)
reports registrations only. Desktop uses a fixture. Active access stays blocked.

## Planned capabilities

- Module library, manual module selection and compatibility information.
- Safe device detection and communication using validated module-specific operations.
- Interactive module test screens, live sensor readings and real-time graphs.
- Input/output diagnostics, RGB LED controls where supported and safe bus diagnostics.
- Clear errors, connection status and optional CSV export.
- Full keyboard navigation, a lightweight graphical interface, and dark and light themes.
- Mock hardware for development and automated testing.

Universal automatic module identification is not an initial release requirement.
An I2C address alone cannot reliably identify arbitrary hardware.

## Preliminary module inventory

This is the project owner's preliminary hardware collection, **not a verified
compatibility list**. Functionality below describes intent, not verified capabilities.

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

Live module operation is outside the current implementation milestone.

**Planned** means not implemented; **Experimental** means implemented but not
physically verified; **Hardware Verified** means successfully tested on physical
hardware by the project owner. Community compatibility reports are recorded
separately and do not imply project-owner verification.

## Hardware compatibility and safety

The [PaHub v2.1 and ENV-II review](docs/PAHUB-ENV-II.md) identifies a
sensor-side voltage risk even with a deselected channel. Keep the reviewed
ENV-II disconnected from both the hub and the Cardputer Zero.

Exact variants, electrical compatibility, interfaces, protocols and capabilities
must be checked against official documentation before implementation or connection.
A matching connector or I2C address does not establish compatibility. Simulations
and automated tests cannot establish physical verification. Physical hardware
access requires separate authorization.

Read the mandatory [hardware safety rules](docs/HARDWARE_SAFETY.md) before any
hardware work. See the [project plan](docs/PROJECT.md) for technical direction,
development roles and the roadmap, and [AGENTS.md](AGENTS.md) for development rules
including [risk-based validation](AGENTS.md#risk-based-validation).

## License and independence

Free and open-source software under the [MIT license](LICENSE).
Copyright (c) 2026 Looden Development.

ZML is an independent community project, not an official M5Stack product. It is not
affiliated with or endorsed by M5Stack. Product names belong to their respective owners.

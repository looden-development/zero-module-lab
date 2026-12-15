# Build and platform guide

## Native Linux x86-64

Use CMake 3.20 or newer, GNU Make, a C++17 compiler and SDL2 development
files (version 2.0.5 or later). Configure and build each mode in its own
directory.

The native CI jobs install Ubuntu's `libsdl2-dev`, `libxkbcommon-dev` and
`xkb-data` with APT on the GitHub-hosted runner and log the versions.
The last two are used by the Cardputer Zero input regression tests. The
desktop application still takes text directly from SDL2.

```sh
cmake -S . -B build/zml-03/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/zml-03/debug --parallel
ctest --test-dir build/zml-03/debug --output-on-failure --no-tests=error

cmake -S . -B build/zml-03/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/zml-03/release --parallel
ctest --test-dir build/zml-03/release --output-on-failure --no-tests=error
./build/zml-03/release/zero-module-lab
```

With no arguments, the application opens a resizable simulator window at
3× scale. CLI checks cover `--help`, `--version` and invalid arguments.
CTest runs startup and keyboard exit through SDL's dummy video driver and
exercises the catalog, rendering, preference handling and ENV-II mock without a
display. The standalone ENV-II test checks the protocol bytes, timing and
lifecycle without opening a device.
Set `-DBUILD_TESTING=OFF` for a build without tests.

Generate 320 × 170 screenshots directly from the shared renderer.

```sh
./build/zml-03/debug/zml-ui-tests --screenshots build/zml-03/ppm
```

The 320 × 170 PPMs include ENV-II and Lab Sessions states for all six
appearance combinations, including the builder, module picker, instance
editor and confirmations. ZML-07AB also captures the six module mock screens
and an offline LED plan in each appearance. ZML-07CD adds captures of the
remaining five mock screens, including the Cap LoRa-1262 radio and GNSS views.
ZML-06C captures the Explorer topology, inspect and readiness screens,
including both Missing icon animation phases, in all six appearances.
ZML-06D adds six runtime captures per appearance, including duplicate ENV-II
views, unavailable rows and the stop prompt. ZML-06E adds nine configured
instance captures per appearance from **Session config QA**.
[ENV-II implementation record](ENV-II.md)
[Lab Sessions controls and persistence](LAB-SESSIONS.md)
[Session Explorer controls and owner QA](SESSION-EXPLORER.md)

### Keyboard and appearance

| Key | Action |
| --- | --- |
| F/X (alternatives W/S or Up/Down) | Move the selection up/down or scroll the catalog |
| Z/C (alternatives A/D or Left/Right) | Change the focused setting left/right |
| Enter | Open the selection or save the appearance preview |
| Esc or Backspace (outside text entry) | Back. In Settings, discard changes made since the last save |
| 1–6 | Open Modules, Lab Sessions, Bus Diagnostics, Settings, About or Exit in visual Home order |

The primary letter bindings match Zero Performance Manager (ZPM) and work
without Fn in SDL2 and evdev.

Holding Backspace does not repeat navigation. On Home, both Esc and Backspace
leave the screen unchanged. Use **6** or choose **Exit** to quit.

In **Modules → Unit ENV-II**, choose **Mock demo**. Enter starts, pauses or
resumes the demo. Z/C changes the graphed metric and Esc ends the session.
The **Live Grove** entry shows the hardware blockers and cannot start a test.

In **Bus Diagnostics**, Z requests a snapshot. F/X chooses a row, Enter opens
it and Esc goes back. The desktop and headless GUI use a labelled mock. See
the [diagnostics metadata allowlist](BUS-DIAGNOSTICS.md#metadata-allowlist).

In **Lab Sessions**, **Open session** opens the read-only Explorer and
**Edit setup** opens the Builder. During text entry, letters and digits type
instead of navigating. Backspace deletes
characters and Esc cancels unpublished changes. See [Lab Sessions](LAB-SESSIONS.md) for
keyboard modifiers, storage and the scope of owner acceptance.

Appearance applies as soon as a setting changes. Enter saves the current
preview and the screen reports whether it succeeded. If a save fails, the
preview stays visible for retry and Esc returns to the last saved appearance.
The file is `$XDG_CONFIG_HOME/zero-module-lab/appearance.conf` when that
environment variable is an absolute path, or
`$HOME/.config/zero-module-lab/appearance.conf` otherwise. It contains two
lines such as `skin=digital` and `mode=dark`. Missing, malformed and
unsupported values use Digital Lab / Dark. Confirmed changes replace the
file atomically. Confirming the current saved choice skips the write.

## Cardputer Zero ARM64 Release

Run on Linux x86-64 with CMake, Make, curl, tar with xz support, sha256sum and
GNU binutils. The download scripts verify the Arm archive and Debian ARM64
libxkbcommon packages against pinned SHA-256 sums before extraction. They
write under the specified build directories without installing system packages.

```sh
sh cmake/fetch-arm-toolchain.sh build/toolchains
sh cmake/fetch-arm-xkbcommon.sh build/arm64-xkb
export PATH="$PWD/build/toolchains/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu/bin:$PATH"
cmake -S . -B build/arm64 -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cardputer-zero-arm64.cmake \
  -DZML_ARM64_XKB_ROOT="$PWD/build/arm64-xkb/usr"
cmake --build build/arm64 --parallel
python3 tests/check-arm64-elf.py build/arm64/zero-module-lab
wc -c build/arm64/zero-module-lab
```

CMake uses Arm GNU Toolchain **14.3.Rel1** (build arm-14.174, GCC
**14.3.1 20250623**, GNU ld **2.44.0.20250616**) and its bundled GNU/Linux
sysroot with **glibc 2.40**. The build targets the Cortex-A53 with
`-mcpu=cortex-a53` and uses C++17, which also matches the vendor template's
language level. The ARM64 application links dynamically against the standard
GNU/Linux runtime and libxkbcommon. The reference Cardputer Zero image
already includes `libxkbcommon.so.0` and the XKB evdev layout data.
[Arm GNU Toolchain downloads](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
[Arm archive checksum](https://developer.arm.com/-/media/Files/downloads/gnu/14.3.rel1/binrel/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu.tar.xz.sha256asc)

To check reproducibility, repeat the ARM64 commands with a fresh build directory
and compare the executables with `cmp` or `sha256sum`. Python 3 and GNU readelf
are required for the ELF assertions.

## Graphics and input

The shell draws into one shared 320 × 170 RGB buffer. The desktop backend uses
an SDL2 window surface with integer scaling and letterboxing. SDL selects the
framebuffer backend. On Cardputer Zero, the backend maps a framebuffer in an
existing 320 × 170 packed TrueColor mode and uses the active channel offsets.
It supports 16-, 24- and 32-bit formats, including RGB565. The backends
wait for events and redraw on navigation, appearance changes or desktop exposure.
Icons and DejaVu 2.37 ASCII bitmaps are embedded. The Retro Terminal skin uses
monospace text. [Font license](DEJAVU_LICENSE.txt)
[Linux framebuffer API](https://docs.kernel.org/fb/api.html)

On the reference image the vendor udev rules identify the built-in panel as
`/dev/fb_lcd` and its evdev keyboard as `/dev/input/cardputer-zero-internal`.
The keyboard also has a documented legacy by-path alias. The v5 device-tree
keymap exposes F/X/Z/C, W/A/S/D, Enter, Esc and 1–6 as Linux key codes.
The Fn arrow layer sends Up/Down/Left/Right from F/X/Z/C respectively.
[Panel rule](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/st7789v-1.0/99-cardputer-zero-lcd.rules)
[Keyboard rule](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/tca8418-1.0/99-cardputer-zero-keyboard.rules)
[Vendor keymap](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/CardputerZero/cardputerzero-v5-overlay.dts)

Run the ARM64 binary as an unprivileged user in a foreground session that
already has access to the LCD and built-in keyboard. The binary uses
`ZML_FRAMEBUFFER` and `ZML_KEYBOARD` if set, then the corresponding
`APPLAUNCH_LINUX_FBDEV_DEVICE` and `APPLAUNCH_LINUX_KEYBOARD_DEVICE` values
from the launcher, then the vendor aliases. It fails clearly if an endpoint is
unavailable, keeps the current framebuffer mode, and restores the previous
visible pixels and closes both descriptors on normal exit. The framebuffer
is shared with its current owner, so simultaneous display writers can interfere.
[Vendor launcher](https://github.com/CardputerZero/launcher)

Fbdev and evdev match the launcher path and keep SDL2 and its dependencies on
the desktop. DRM/KMS would add device ownership, connector and modesetting code.
The vendor SDK would bring its graphics stack and BSP compatibility decisions.
The shell uses the existing kernel interfaces and pinned Arm toolchain.
See the [physical GUI acceptance record](#zml-03h-physical-gui-acceptance)
for the tested scope.

## Platform investigation

- **CPU and userspace.** The Raspberry Pi CM0 uses an ARMv8-A Cortex-A53. The
  M5 Imager stable release tested here is CardputerZero OS tag
  `20261119-094529-3b0e6f6`. Its root filesystem reports Debian GNU/Linux
  **13.7 (Trixie)** with `libc6:arm64` **2.41-12+rpt1+deb13u4** and
  `libstdc++6:arm64` and `libgcc-s1:arm64` **14.2.0-19**. The vendor
  release lists kernel **1:6.18.39-1+rpt1**. The selected application ABI
  is little-endian AArch64 GNU/Linux LP64.
  [M5Stack hardware specifications](https://docs.m5stack.com/en/CardputerZero)
  [M5 Imager manifest](https://cardputer-zero-repo.oss-cn-shenzhen.aliyuncs.com/os-list.json)
  [Vendor OS release](https://github.com/CardputerZero/pi-gen/releases/tag/20261119-094529-3b0e6f6)
  [Arm AArch64 ABI](https://github.com/ARM-software/abi-aa/blob/main/aapcs64/aapcs64.rst)
- **SDK and BSP.** The vendor template at `477fa6d` documents native GCC,
  Debian `aarch64-linux-gnu-gcc/g++` cross-compilation and a Homebrew
  `aarch64-unknown-linux-gnu` cross-toolchain. Its cross preset pins BSP
  **v0.0.4** and puts the BSP's headers, libraries and GCC startup objects
  first in its search paths. The inspected archive contains a GCC 14 runtime
  directory and Debian 13.4 with glibc **2.41-12+rpt1+deb13u2**.
  The vendor launcher uses the M5Stack_Linux_Libs SDK, including LVGL and
  Linux device wrappers. Its documented SDK sysroot package is
  `static_lib_v0.0.6`. The ZML CLI uses only the Arm compiler's self-contained
  sysroot. Combinations of the Arm compiler and vendor BSP startup objects,
  headers or C++ libraries remain untested.
  [Vendor template](https://github.com/CardputerZero/Template/tree/477fa6d217b683e3084c361a757f03dc8ca9f753)
  [BSP release](https://github.com/CardputerZero/launcher/releases/tag/v0.0.4)
  [Vendor launcher and SDK instructions](https://github.com/CardputerZero/launcher/tree/d59f15918c473bc61de13b4960d69ce0e7514899)
  [Launcher SDK revision](https://github.com/m5stack/M5Stack_Linux_Libs/tree/1846503d46fa74685b6df4735aad6391d1624a96)
- **Graphics and input.** The launcher uses Linux framebuffer output
  for the built-in 320 × 170 ST7789 display and evdev for input. The
  template defaults to fbdev and also offers an optional DRM/KMS backend.
  DRM/KMS routing and access for the built-in display remain unverified
  in ZML. SDL2 is the vendor template's desktop simulation backend.
  [Vendor template options](https://github.com/CardputerZero/Template/tree/477fa6d217b683e3084c361a757f03dc8ca9f753#build-options)
  [Developer guide](https://cardputer.cc/)
- **Expansion interfaces.** M5Stack documents I2C/UART on the switchable
  Grove port and SPI, UART, I2C and GPIO on the EXT connector. Linux userspace
  interfaces include `/dev/i2c-*`, `/dev/spidev*`, TTY with termios and
  `/dev/gpiochip*` where the corresponding driver exposes a device.
  Port routing, ownership, permissions and device names depend on the
  kernel, overlays, board revision and port configuration.
  [Vendor usage guide](https://docs.m5stack.com/en/compute/cardputerzero/usage#9-expansion-interfaces)
  [Vendor overlay sources](https://github.com/m5stack/m5stack-linux-dtoverlays/tree/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/CardputerZero)
  [Linux I2C](https://docs.kernel.org/i2c/dev-interface.html)
  [Linux SPI](https://docs.kernel.org/spi/spidev.html)
  [Linux TTY](https://docs.kernel.org/driver-api/tty/index.html)
  [Linux GPIO](https://docs.kernel.org/userspace-api/gpio/chardev.html)

## ZML-03 ARM64 runtime evidence

GNU readelf confirms a little-endian AArch64 ELF64 with
`/lib/ld-linux-aarch64.so.1` and direct dependencies `libc.so.6`,
`libstdc++.so.6` and `libgcc_s.so.1`. The current symbol requirements
reach GLIBC 2.34, GLIBCXX 3.4.26, CXXABI 1.3.9 and GCC 3.0.
The loader also resolves `libm.so.6` transitively.

The official reference image `20261119-094529-3b0e6f6` supplies glibc
2.41, libstdc++ 14.2.0 and libgcc 14.2.0. Under QEMU Cortex-A53, its loader
resolved all dependencies and ran the CLI and headless GUI tests. Native and
ARM64 headless rendering use the same source and bitmap assets. CI asserts the
interpreter, documented dependency set and validated symbol requirements.
[Vendor OS release](https://github.com/CardputerZero/pi-gen/releases/tag/20261119-094529-3b0e6f6)

The x86-64 Release simulator was also tested with real window and keyboard
events in Xvfb. It saved preferences, loaded them on restart and exited from
Home. With SDL2 2.30.0, idle RSS was approximately 14.8 MiB and the process
used zero recorded CPU ticks over a five-second idle sample. The ZML-03
baseline did not include Cardputer Zero performance measurements.

## ZML-04B ARM64 runtime evidence

The ARM64 Release mock application retains the ZML-03 interpreter and direct
dependency set. The monotonic clock adds `GLIBCXX_3.4.19`, and the history
container adds `GLIBCXX_3.4.29`. The ELF check allows those exact versions, and
the reference CardputerZero OS image provides both in its libstdc++ 14.2.0.
The QEMU userspace commands below also run the ENV-II protocol and UI tests.
Their results cover the mock application and userspace ABI.

## ZML-04B owner acceptance

The accepted implementation in [PR #3](https://github.com/looden-development/zero-module-lab/pull/3)
is commit `a7d544591f99fce67d7a76943836007ada69fae1`. Independent code review
passed and all three required GitHub CI checks passed on that commit. Owner
acceptance is complete. ZML-04B was integrated through PR #3, and post-merge CI passed.

### ZML-04BV desktop GUI acceptance

The owner reported **PASS (16/16)** for the desktop GUI and ENV-II mock on
the accepted implementation.

### ZML-04BH Cardputer Zero mock acceptance

The owner reported **PASS (22/22)** on 2026-12-02 for the physical Cardputer
Zero GUI and simulated ENV-II behavior. The owner used the documented
[APPLaunch handoff](#owner-operated-applaunch-handoff). This scope leaves
electrical compatibility and live ENV-II sensor communication unverified.
ENV-II remains **Experimental (mock only)** and Live Grove stays blocked.
[ENV-II safety record](ENV-II.md#live-hardware-blockers)

| Field | Tested asset |
| --- | --- |
| Commit | `a7d544591f99fce67d7a76943836007ada69fae1` |
| Build | ARM64 Release |
| Size | 151,168 bytes |
| SHA-256 | `b4601738c0373f74895c1a06e0e68e0cb4d1d4835f7d963132bf1dcc8b1dcec6` |

| Owner check | Result |
| --- | --- |
| LCD rendering and orientation | PASS |
| Built-in F/X/Z/C keyboard navigation | PASS |
| Visible MOCK indication | PASS |
| Updating temperature, humidity and pressure | PASS |
| Graph metric selection | PASS |
| Minimum and maximum values | PASS |
| Pause and stale indication | PASS |
| Resume | PASS |
| Five-minute rolling history after six minutes of sampling | PASS |
| Esc stops measurement | PASS |
| New session starts with empty history | PASS |
| Live Grove remains BLOCKED | PASS |
| Digital Lab Dark | PASS |
| Digital Lab Light | PASS |
| Industrial Instrument Dark | PASS |
| Industrial Instrument Light | PASS |
| Retro Terminal Dark | PASS |
| Retro Terminal Light | PASS |
| Readable text with no overlap | PASS |
| Ten start/stop cycles | PASS |
| Normal exit and APPLaunch restoration | PASS |
| Controlled interruption and APPLaunch restoration | PASS |

### Cardputer Zero runtime baseline

Owner-provided measurements for ZML PID `7569` in the same acceptance run.
CPU percentages are relative to one logical CPU.

| Measurement | RSS (KiB) | PSS (KiB) |
| --- | ---: | ---: |
| Home cold | 3600 | 1752 |
| Mock start | 3600 | 1752 |
| Mock after six minutes | 3600 | 1751 |
| Paused, first | 3600 | 1751 |
| Paused, second | 3600 | 1752 |
| Details, cycle 01 | 3600 | 1752 |
| Details, cycle 10 | 3600 | 1752 |

| State | CPU | Duration | CPU ticks |
| --- | ---: | ---: | ---: |
| Home | 0.000% | 30.01 s | 0 |
| Mock active | 0.000% | 30.03 s | 0 |
| Paused, first | 0.500% | 30.03 s | 15 |
| Paused, second | 0.000% | 30.03 s | 0 |

The Home window may overlap a transition to mock sampling. Zero recorded
ticks reflects the resolution of the measurement and does not prove zero CPU
consumption. The cause of the first paused CPU result is unverified. RSS did
not grow in these snapshots and PSS varied by 1 KiB. These observations cover
this run and do not establish exhaustive memory-leak or performance results.
Desktop SDL memory remains open under [LOW-04](PROJECT.md#technical-debt).

## ZML-06E Session configuration

**Experimental (mock only). Active peripheral access BLOCKED.**

On 2026-12-16, the owner reported **7/7 HUMAN PASS** on a physical Cardputer
Zero using the native ARM64 Release below. APPLaunch restoration and
isolated staging cleanup passed. The owner verified that the **Session
config QA** fixture still matched its original SHA-256 after testing.
[Mock-GUI acceptance](SESSION-RUNTIME.md#zml-06e-owner-acceptance) ·
[Isolated staging and seven owner checks](qa/SESSION-CONFIGURATION-OWNER-QA.md)

| Native ARM64 Release | Value |
| --- | --- |
| Application commit | `9364f25ef4bac2735959e647de2dae62afd7e97e` |
| Build | PocketTerm, Debian 13 ARM64, GCC 14.2.0 |
| Size | 454832 bytes |
| Binary SHA-256 | `5d09788b4e71568542984d467c30eea96edd6700f37272ed772d329f7250ad5e` |
| Supervisor SHA-256 | `bebe33187ca27d5a5733d006a64065a88c84b9cec20c3e07aaa454ebe43d872e` |
| Fixture SHA-256 | `7f5fda223d0376dec5a0a7ed1359951d89314bda5d878987084ccb5c99a469e1` |

A fresh Git archive produced the same Release binary as the working tree.
Native CTest passed 12/12 in Debug and 12/12 in Release. Both executables
passed the ELF checks. The off-screen harness exercised all six appearances
at 320 × 170, including 54 configured module views. Tests cover every v1
selection and all 64 PaHub masks, opaque fallback, independent edits,
idle startup, timed actions, Cancel, restart and exact template bytes.
These checks provide software evidence only.

### Rebuild the isolated QA bundle

From the repository root on the matching Debian 13 ARM64 toolchain, use
Bash, Git, GCC 14.2, CMake, Make, libxkbcommon development files, xkb-data,
binutils, Python 3, zip and unzip as an unprivileged user. The packager pins
the reviewed ZML-06C supervisor, specializes its staging names and binary
checks, and runs the substitute tests before producing the archive. Tests
use stand-ins for the launcher, devices and GUI process.

```bash
(
    set -euo pipefail
    mkdir -p build
    zml_build=$(mktemp -d "$PWD/build/zml-06e.XXXXXXXX")
    mkdir "$zml_build/source"
    git archive 9364f25ef4bac2735959e647de2dae62afd7e97e | tar -xf - -C "$zml_build/source"
    for profile in Debug Release; do
        directory="$zml_build/${profile,,}"
        cmake -S "$zml_build/source" -B "$directory" -DCMAKE_BUILD_TYPE="$profile"
        cmake --build "$directory" --parallel 4
        ctest --test-dir "$directory" --output-on-failure --no-tests=error
    done
    mkdir "$zml_build/arm64"
    install -m 700 "$zml_build/release/zero-module-lab" "$zml_build/arm64/"
    bash tools/qa/zml-06e/prepare-bundle.sh "$zml_build"
)
```

## ZML-06D Session Runtime

On 2026-12-14, the owner reported **8/8 HUMAN PASS** for the Session Runtime
mock GUI on a physical Cardputer Zero. APPLaunch restoration, LCD and built-in
keyboard operation, and isolated staging cleanup all passed. The owner
reported no defects or additional UX requests. Session Runtime remains
**Experimental (mock only)**. Active peripheral access remains **BLOCKED**.
[Owner acceptance and checklist](SESSION-RUNTIME.md#cardputer-zero-owner-acceptance)

The owner tested the native ARM64 Release built from application commit
`e6a7248fe04f2ca898403f384b7b1df51f662ccc`. A second Release build from a
clean Git archive with testing disabled matched byte for byte. Both passed
`tests/check-arm64-elf.py`. The pinned x86-64-hosted cross-build runs
separately in GitHub Actions.

| Native candidate | Value |
| --- | --- |
| Host | ARM64 PocketTerm35, Debian 13, GCC 14.2.0 |
| Size | 453720 bytes |
| SHA-256 | `b658ea135336064b345d187bf76edeac41623a785b097aa4533ee3434b8fc7c9` |
| CTest | Native Debug 12/12 and Release 12/12 |

### Focused software measurements

A local Release harness linked the application library, opened an isolated
16-ENV-II template through App and rendered the workspace off-screen. It
slept until the next App deadline or the end of each wall-clock interval.
All sixteen starts shared a timestamp. Before the full-history interval,
the harness advanced the test clock through 305 seconds of deadlines to
fill all 300 samples per instance. Stop returned to an all-present topology.

| State | Seconds | Timer wakes | CPU (µs) | RSS / PSS (KiB) | Allocated heap (bytes) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle | 5 | 0 | 20 | 4016 / 1281 | 118928 |
| Sampling | 10 | 31 | 483 | 4032 / 1297 | 127376 |
| Full histories | 5 | 16 | 246 | 4352 / 1617 | 452832 |
| Stopped | 5 | 0 | 22 | 4352 / 1617 | 112928 |

No timer requested a workspace repaint in these windows. The runtime object
occupied 8360 bytes plus dynamic storage. Sample payloads were bounded at
16 × 300 × 64 bytes, plus deque overhead. After Stop, allocated heap fell
by 339904 bytes while RSS stayed at 4352 KiB. These single-run snapshots
use process CPU time, Linux smaps rollup and glibc mallinfo2. They exclude
platform I/O, foreground graph drawing and staggered starts. They establish
neither peak memory nor Cardputer Zero performance.

[Runtime controls and checklist](SESSION-RUNTIME.md) ·
[Native rebuild and isolated QA bundle](qa/SESSION-RUNTIME-OWNER-QA.md)

## ZML-06C owner acceptance

On 2026-12-14, the owner reported **10/10 PASS** for the Session Explorer
mock GUI on Cardputer Zero.

| Field | Artifact tested by the owner |
| --- | --- |
| Commit | `cdff1849978ea2aa3920702d28b732d2be7d9251` |
| Build | Original Cardputer Zero ARM64 Release cross-build |
| Size | 455992 bytes |
| SHA-256 | `4a440f0ee42382583e343f65d263db8289817f7385d858c109529ce0a4d9e185` |

The owner ran the synthetic **Explorer QA bench** in isolated tmpfs with
all external units and Caps disconnected. APPLaunch was restored, LCD and
built-in keyboard operation were confirmed, and staging cleanup was completed.
No live peripheral verification was performed.
[Explorer owner checklist](SESSION-EXPLORER.md#combined-owner-checklist) ·
[PR #9](https://github.com/looden-development/zero-module-lab/pull/9)

## ZML-07CD owner acceptance

**ZML-07CD — ACCEPTED / ACTIVE HARDWARE ACCESS BLOCKED**

On 2026-12-10 the owner reported **10/10 PASS** for the mock GUI on physical
Cardputer Zero hardware. APPLaunch restoration, LCD and built-in keyboard
operation after exit also passed. No defects or additional UX requests were
reported.

| Field | Physically tested artifact |
| --- | --- |
| Commit | `55d9c19fa94b7fc845433f9cebe1a5d5f8b59d72` |
| Build | Cardputer Zero ARM64 Release |
| Size | 387,192 bytes |
| SHA-256 | `f0aac33986c7fb89d7a470f68f8dde9dba2331e96c44c6398b2c93cc5e56e312` |

For this candidate, native Debug and Release CTest passed 11/11 each; ARM64
cross-build and ELF checks passed. The implementation report also recorded
ARM64 QEMU 10/10 PASS. All three required GitHub checks passed on push and PR.
[Candidate push CI](https://github.com/looden-development/zero-module-lab/actions/runs/48617849246) ·
[Candidate PR CI](https://github.com/looden-development/zero-module-lab/actions/runs/48618062330)

The original twelve-module catalog now has complete functional mock coverage.
The acceptance covers the tested GUI and simulated behavior only, not physical
peripheral communication, electrical compatibility or physical output activation.
All twelve modules remain **Experimental (mock only)**. Earlier acceptance
records remain valid within their original tested scopes.
[Per-check acceptance record](MODULE-MOCKS-07CD.md#cardputer-zero-owner-acceptance) ·
[PR #8](https://github.com/looden-development/zero-module-lab/pull/8)

## ZML-07AB owner acceptance

**ZML-07AB — ACCEPTED / INTEGRATED / ACTIVE HARDWARE ACCESS BLOCKED**

PR #7 was merged by the owner at `68d9eccf554122354fa5a36131c4c334bf3037c7`.
All three post-merge jobs passed.
[Post-merge CI](https://github.com/looden-development/zero-module-lab/actions/runs/48610381977)

On 2026-12-10 the owner reported **9/9 PASS** for the mock GUI on physical
Cardputer Zero hardware. The separate targeted Backspace regression was
**3/3 PASS** on the same candidate. APPLaunch restoration, LCD and built-in
keyboard operation after exit were also **PASS**.

| Field | Physically tested artifact |
| --- | --- |
| Commit | `1d382c75227a2e15748bd97f9c8a089eeda53af7` |
| Build | Cardputer Zero ARM64 Release |
| Size | 383,128 bytes |
| SHA-256 | `136a3cc509f8dd6a255b1520b788c1bf359c20a81e62fe90f51df5f4e21f9de9` |

Finalization incorporated the accepted Session Builder baseline from `main`
without changing application source, tests, build configuration or workflows
relative to the tested candidate. The rebuilt ARM64 Release binary was
byte-for-byte identical to the accepted artifact. The owner evidence carries
forward without additional manual QA or performance measurements. The six new
mock screens were tested on the physical display and keyboard, but no peripheral
communication, electrical compatibility or physical output activation was
verified. All seven implemented modules remain **Experimental (mock only)**.
[Per-check acceptance record](MODULE-MOCKS.md#cardputer-zero-owner-acceptance) ·
[PR #7](https://github.com/looden-development/zero-module-lab/pull/7)

## ZML-06B owner acceptance

| Scope | Candidate physically tested by the owner | Result |
| --- | --- | --- |
| ZML-06BH Session Builder | `6f17f819a79e6058b93811649f0a16350a003db3` | 8/8 PASS |
| ZML-06B.1 Backspace regression | `1d382c75227a2e15748bd97f9c8a089eeda53af7` (integrated ZML-07AB candidate, 2026-12-10) | 3/3 PASS |

The tested ZML-07AB ARM64 Release binary was 383,128 bytes, with SHA-256
`136a3cc509f8dd6a255b1520b788c1bf359c20a81e62fe90f51df5f4e21f9de9`.
The Backspace result covers single-step navigation while held, deletion in the
name editor, and confirmation when leaving an unsaved setup. It is not a
physical test of the standalone `d58eeecd1a4d5c0d9d2324617a8dfb6437c353ee`
build. Source comparison against that build's commit found no changes to the
SDL or evdev key translation, shared repeat filter, Backspace alias, Home or
session dispatch, name editor, or unsaved-setup confirmation logic. The owner
reported no defects or additional UX requests.

This evidence is limited to the tested GUI workflows. It does not verify
session execution, live peripheral access or electrical compatibility.
The owner merged PR #6 at `eae23ce4fc334492849986daa5e04cd275e8b0fd` and
all three post-merge CI jobs passed.
[Session Builder and targeted QA](LAB-SESSIONS.md#zml-06b-owner-qa) ·
[PR #6](https://github.com/looden-development/zero-module-lab/pull/6) ·
[Post-merge CI](https://github.com/looden-development/zero-module-lab/actions/runs/48606211928)

## ZML-06A owner acceptance

**ZML-06A — ACCEPTED / INTEGRATED / ACTIVE HARDWARE ACCESS BLOCKED**

Acceptance applies to the candidates below. The final acceptance and QA policy
update changed documentation only. ZML-06A was integrated at
`c84d8f013cf37d15a0077b0607169ea2d7ccfb69` and post-merge CI passed.
[PR #5](https://github.com/looden-development/zero-module-lab/pull/5)

### ZML-06AV desktop acceptance

The project owner reported desktop HUMAN QA **PASS (37/37)** for
ZML-06A.1 commit `26f0a1d9f59fb0290c446fc75bb7484ccc57d1e5`.
The separate ZML-06AV.2 check of sequential Home shortcuts passed **12/12**
on ZML-06A.2 commit `ea4feddb96e66f405e150c025b3f6a5838e8a420`.
Neither desktop result was obtained on the final physical candidate.

### ZML-06AH Cardputer Zero owner acceptance

On 2026-12-06, the project owner reported **PASS (49/49)** on the
ZML-06A.3 candidate. Lab Sessions Foundation is **Hardware Verified**
for the tested Cardputer Zero configuration and workflows.

| Field | Accepted artifact |
| --- | --- |
| Commit | `af9ec169ad5de0b478a8d5ef9d030a103d9f2063` |
| Build | Cardputer Zero ARM64 Release |
| Size | 375,616 bytes |
| SHA-256 | `25344b844f885d254bd2bff27b16e8fedf0364746669b18f3c72f53030b012a1` |

| Physical acceptance group | Owner result |
| --- | ---: |
| Home and navigation | 5/5 PASS |
| Native text input | 17/17 PASS |
| Lab Sessions and storage | 15/15 PASS |
| Appearance, regression and application exit | 12/12 PASS |

Native Shift behavior, native punctuation, text-entry isolation and
navigation passed. MED-02 is **Closed / Human Verified** within this
configuration. On private tmpfs, sessions reopened after an application
restart. Unavailable storage reported an error and retained the unsaved
draft. Returning from the failure mode left the original isolated session
library intact.

This is not verification of SD-card persistence, power-loss durability,
live external module detection, electrical compatibility, session execution
or active peripheral communication. Physical access restrictions are
unchanged. [Lab Sessions verification scope](LAB-SESSIONS.md#safety-and-owner-acceptance)

Separately, independent review passed. Implementation validation on
ZML-06A.3 passed native Debug and Release CTest (9/9 each), ARM64 cross-build
and ELF checks, and ARM64 QEMU CTest (8/8). The three required CI checks
passed on both [push](https://github.com/looden-development/zero-module-lab/actions/runs/47655225389)
and [PR](https://github.com/looden-development/zero-module-lab/actions/runs/47655229343)
for that code candidate.

### ZML-06AH runtime baseline

These are owner measurements from ZML PID `2951` on the accepted candidate.
Runtime performance was accepted within the measured scope.

| State | RSS (KiB) | PSS (KiB) |
| --- | ---: | ---: |
| Home cold | 4620 | 2376 |
| Sessions empty | 4684 | 3050 |
| Sessions 10 | 4692 | 3051 |
| Sessions churn | 4692 | 3048 |
| Home after | 4692 | 3058 |

| State | CPU of one logical CPU | Duration | CPU ticks |
| --- | ---: | ---: | ---: |
| Home idle | 0.033% | 30.05 s | 1 |
| Editor idle | 0.333% | 30.04 s | 10 |
| Sessions idle | 0.033% | 30.01 s | 1 |

Cold Home PSS was 537 KiB higher (about 29.2%) than the
[ZML-05 cold Home reference](#cardputer-zero-diagnostics-runtime-baseline)
of 1839 KiB. These snapshots do not isolate the cost of XKB, and
shared-page accounting can affect PSS. PSS rose by 1 KiB from the empty
list to ten saved sessions and fell by 3 KiB from ten sessions to the
post-churn snapshot. Final observed PSS was 3058 KiB (about 2.99 MiB).
RSS rose by 72 KiB from cold Home to the final Home snapshot. The
`sessions-01` measurement was not supplied.

No meaningful progressive memory increase was observed during the reported
session-management workload. The measurements do not establish peak resource
use, exact allocation costs, exhaustive absence of memory leaks or storage
latency.

### ZML-06AH local supervisor validation

All nine test groups passed on the development host using substitutes for
the target environment. These are software results, separate from ZML-06AH
physical acceptance.

1. Exact candidate verification and rejection of same-size corruption, wrong
   size and hard links.
2. Normal handoff, RSS/PSS and CPU monitoring, exit and service restoration.
3. Relaunch with retained isolated configuration and session records.
4. Unavailable storage reporting, unchanged normal and out-of-stage canary
   data, and successful reopen afterward.
5. Candidate interruption and supervisor HUP, INT and TERM with measurements
   pending.
6. Startup failure recovery and reporting of service restoration failure.
7. Rejection of extra device holders without signaling them.
8. Rejection of profile and failure-fixture symlinks out of staging.
9. Cleanup guards for active stages, out-of-scope paths, nested mounts and
   outward symlinks.

## ZML-05 owner acceptance

Independent metadata safety review passed for tested commit
`c75559c1621c65bd5dc08980fd9052e184a9ad3f`. All three required GitHub CI checks
passed on push and PR for that commit. Owner acceptance is complete.
Integrated through PR #4. Post-merge CI passed. [PR #4](https://github.com/looden-development/zero-module-lab/pull/4)

### ZML-05V desktop acceptance

The owner reported **PASS (29/29)** on 2026-12-02 for the desktop Bus
Diagnostics GUI and mock metadata behavior.

### ZML-05H Cardputer Zero acceptance

The owner completed physical acceptance on 2026-12-03 and reported
**PASS (28/28)**. The total includes eight initially incomplete checks
confirmed during targeted follow-up QA. Bus Diagnostics is **Hardware
Verified** for the tested Cardputer Zero configuration and the owner's
observed metadata-only behavior. Active hardware access remains blocked.
[Verification scope](BUS-DIAGNOSTICS.md#owner-acceptance-and-verification-scope)

| Field | Tested asset |
| --- | --- |
| Commit | `c75559c1621c65bd5dc08980fd9052e184a9ad3f` |
| Build | ARM64 Release |
| Size | 233,144 bytes |
| SHA-256 | `55b46abf3a9fcfbc77f37d2502e017f81f97582186a7938a84d8788c59aac260` |

| Owner-reported check | Result |
| --- | --- |
| LCD rendering and orientation | PASS |
| Built-in F/X/Z/C keyboard navigation | PASS |
| Diagnostics opens without automatic collection | PASS |
| Visible METADATA ONLY indication | PASS |
| Physical provider without MOCK label | PASS |
| Manual Z refresh | PASS |
| Numeric I2C adapter ordering | PASS |
| Agreement with current kernel metadata | PASS |
| Parent and mux relationships and channels | PASS |
| Shared I2C1 annotation | PASS |
| Registered clients and drivers | PASS |
| Separate clients at identical addresses on different adapters | PASS |
| Character-node presence and access permissions | PASS |
| SPI inventory and details | PASS |
| UART inventory and aliases | PASS |
| Empty versus incomplete inventory distinction | PASS |
| Grove/EXT control-interface availability | PASS |
| Mode and power remain Not verified | PASS |
| Selection preservation across refresh | PASS |
| GUI responsiveness during refresh | PASS |
| Leaving Diagnostics during refresh and returning after completion | PASS |
| Repeated requests during refresh | PASS |
| All six appearance combinations | PASS |
| Readability and absence of text overlap | PASS |
| ENV-II mock regression | PASS |
| Live ENV-II remains BLOCKED | PASS |
| Normal exit and APPLaunch restoration | PASS |
| Controlled interruption and APPLaunch restoration | PASS |

### Cardputer Zero diagnostics runtime baseline

These owner-provided measurements are from ZML PID `10602`. CPU percentages
are relative to one logical CPU. Runtime performance was accepted within the
tested scope.

| State | RSS (KiB) | PSS (KiB) |
| --- | ---: | ---: |
| Home cold | 3372 | 1839 |
| Diagnostics before refresh | 3372 | 1840 |
| First refresh | 4012 | 2044 |
| Tenth refresh | 4024 | 2056 |
| Home after Diagnostics | 4024 | 2056 |
| Diagnostics re-entry | 4024 | 2056 |

| State | CPU | Duration | CPU ticks |
| --- | ---: | ---: | ---: |
| Home, first | 0.000% | 30.01 s | 0 |
| Home, second | 0.033% | 30.04 s | 1 |
| Diagnostics idle | 0.799% | 30.04 s | 24 |
| Diagnostics idle repeat | 0.000% | 30.04 s | 0 |

Cold Home PSS was 87 KiB above the ZML-04B reference of 1752 KiB. The first
refresh increased PSS by 204 KiB from Diagnostics before refresh. PSS rose
by another 12 KiB between the first and tenth refresh. No further RSS or PSS
increase was observed after returning Home and re-entering Diagnostics. The
final observed PSS was 2056 KiB, about 2.01 MiB.

The initial elevated Diagnostics idle CPU reading did not recur. Its cause
is unverified. Zero recorded ticks does not prove zero CPU consumption.
These observations do not establish peak resource usage, refresh latency
or exhaustive absence of memory leaks.

### ZML-05H supervisor software validation

The acceptance supervisor reused the ZML-04BH handoff and monitoring logic.
Fifteen local substitute scenarios passed. These were software tests of the
supervisor on the development host.

- Normal exit, candidate startup failure, and controlled interruption.
- Initially inactive APPLaunch, denied device access, and wrong architecture.
- Busy device, `fuser` diagnostic, and changed device identity.
- APPLaunch stop failure, APPLaunch restore failure, and HUP while stopping
  APPLaunch.
- HUP, INT, and TERM while ZML was running.

The local candidate digest also matched. Verification rejected both a
same-size alteration and a wrong-size file. [Reusable APPLaunch handoff](#owner-operated-applaunch-handoff)

## ZML-03V desktop acceptance

The project owner passed visual and UX acceptance on Arch Linux on 2026-11-30
using candidate `2f7ddce912839a9a9d028e35202dd74efbca33de` with
`SDL_FRAMEBUFFER_ACCELERATION=1`. LOW-02 and LOW-03 were accepted UX deviations.

The local Arch build uses `sdl2-compat` 2.32.74-1 with SDL3 3.4.20-1.
The default startup failed in the local Wayland session when the app forced
framebuffer acceleration off. ZML-03V.1 leaves framebuffer selection to SDL.
[SDL framebuffer hint](https://wiki.libsdl.org/SDL2/SDL_HINT_FRAMEBUFFER_ACCELERATION)
[SDL2 compatibility layer](https://github.com/libsdl-org/sdl2-compat)

## ZML-03H physical GUI acceptance

The project owner reported a **PASS (12/12)** on physical Cardputer Zero
hardware on 2026-12-01. The report identifies the tested binary as ARM64
Release candidate `afe5896f49fca1e92dadf77fe69646d4852ebe8c`, with SHA-256
`f3af75ea3f6cdda0a28ddcb644da5a2ead37a071addf04ab860b5df574f445cd`.
The report leaves the exact test time, board revision, OS version and power
setup unspecified.

| Acceptance check | Result |
| --- | --- |
| LCD rendering | PASS |
| Display orientation | PASS |
| Colors and contrast | PASS |
| Built-in keyboard | PASS |
| Navigation and all 12 catalog entries | PASS |
| Digital Lab Dark / Light | PASS |
| Industrial Instrument Dark / Light | PASS |
| Retro Terminal Dark / Light | PASS |
| Preference saving | PASS |
| Preference restoration after restart | PASS |
| Clean application exit | PASS |
| Return to APPLaunch | PASS |

**Hardware Verified** applies to the tested baseline binary and behaviors.
See the [targeted hardware regression record](#zml-03h1-targeted-hardware-regression)
for the navigation update.

## ZML-03H.1 targeted hardware regression

The project owner completed targeted regression on physical M5Stack
Cardputer Zero hardware on 2026-12-01 with a **PASS (10/10)**.

| Field | Tested asset |
| --- | --- |
| Candidate commit | `153351c5a6309a85b7beeb41a35f41ce04aece75` |
| Build | ARM64 Release |
| Binary size | 80,408 bytes |
| SHA-256 | `cc0728ccf037733e9e1c2ca2de5f6d38a97c2f1745133c90e0c307f4efc93649` |

| Regression check | Result |
| --- | --- |
| F moves up without Fn | PASS |
| X moves down without Fn | PASS |
| Z moves left without Fn | PASS |
| C moves right without Fn | PASS |
| Module catalog scrolling | PASS |
| Alternative WASD and arrow keys | PASS |
| Enter, Escape and Home shortcuts 1–5 | PASS |
| Readability of updated footer hints | PASS |
| Appearance preference saving | PASS |
| Clean exit and return to APPLaunch | PASS |

The graphical shell and updated navigation are **Hardware Verified** for the
tested configuration and behaviors. The owner report leaves board revision,
OS and runtime versions, and power setup unspecified. All 12 external
modules were **Planned** at this checkpoint.

Implementation, independent code review, desktop UX acceptance, physical GUI
acceptance (12/12) and targeted hardware regression (10/10) passed.
ZML-03 is integrated through [PR #2](https://github.com/looden-development/zero-module-lab/pull/2).

### Owner-operated APPLaunch handoff

The owner used this foreground handoff for ZML-03H, ZML-03H.1 and ZML-04BH. Use it for
separately authorized GUI acceptance on the same Cardputer Zero setup. Run as
the normal APPLaunch user. Keep the candidate and an isolated `XDG_CONFIG_HOME`
in a private, executable tmpfs directory.

1. Verify the candidate digest, AArch64 architecture and access to
   `/dev/fb_lcd` and `/dev/input/cardputer-zero-internal`. Require an active
   `APPLaunch.service` with a main PID owned by the current user. The active
   launcher must be the only visible holder of both devices.
2. Set exit and HUP/INT/TERM handlers before taking responsibility for
   `systemctl --user stop APPLaunch.service`. Require the inactive state and
   main PID 0. Check each node with `fuser -v`. Exit 1 with empty output is the
   normal free result. Abort on a holder, diagnostics, a changed node or
   uncertain visibility. Never signal unrelated holders.
3. Run the candidate with `ZML_FRAMEBUFFER=/dev/fb_lcd` and
   `ZML_KEYBOARD=/dev/input/cardputer-zero-internal`. An acceptance supervisor
   should own the candidate and any read-only measurement workers.
4. On exit, startup failure or interruption, finish and reap those processes
   before running `systemctl --user start APPLaunch.service`. Restore only if
   the supervisor took responsibility for stopping the service. Check the
   active state and main PID, report cleanup failures and have the owner
   verify LCD and keyboard operation on return.

An unprivileged `fuser` check cannot detect every process belonging to another
user and provides no exclusive device lease. Use the known single-user setup
with no other device consumers. The handoff changes runtime service state only.
It requires no sudo, application installation, GPIO or sysfs commands, and
does not authorize any peripheral access. [fuser limitations](https://man7.org/linux/man-pages/man1/fuser.1.html#RESTRICTIONS)

## ZML-02 CLI validation evidence

Local builds used CMake **4.5.1** and GNU Make **4.4.1**. Native builds
used GCC **16.2.1 20260810** on Arch Linux x86-64. Sizes are unstripped
file sizes.

| Configuration | Compilation | Execution | Size |
| --- | --- | --- | ---: |
| Linux x86-64 Debug | Pass | Native CTest 4/4 | 34,920 bytes |
| Linux x86-64 Release | Pass | Native CTest 4/4 | 16,168 bytes |
| Cardputer Zero ARM64 Release | Pass | QEMU Cortex-A53 CTest 4/4 with vendor runtime | 74,736 bytes |

GNU readelf **2.47** identified the ARM64 executable as ELF64, little-endian,
AArch64, with interpreter `/lib/ld-linux-aarch64.so.1`, one `DT_NEEDED`
entry (`libc.so.6`) and symbol requirements `GLIBC_2.17` and
`GLIBC_2.34`. The verified stable image provides that loader and both
symbol versions. The ELF Linux ABI note is 3.7.0. Both Release builds had
SHA-256 `e9a690e1bdb45c420733688207b490311e7b04ff4c41756563218442f526bace`.

## Reproduce ARM64 userspace tests

Use `qemu-aarch64` with Cortex-A53 emulation. The local test used QEMU
**10.0.13** from Debian `qemu-user` **1:10.0.13+ds-0+deb13u1**.
From the [vendor OS release](https://github.com/CardputerZero/pi-gen/releases/tag/20261119-094529-3b0e6f6),
download `2026-11-19-cardputerzero-trixie-arm64.img.xz` into `build/vendor`.
The following commands read the root partition from that specific disk image
into a regular file. They require xz, GNU dd, debugfs and disk space for
the image and the extracted partition.

```sh
(
  set -eu
  cd build/vendor
  image=2026-11-19-cardputerzero-trixie-arm64.img
  printf '%s  %s\n' 27e35401ccb8f46356f45c59f16a4cfaed8423bf61862a3fe449e55405e788b9 "$image.xz" |
    sha256sum --check
  xz -dk "$image.xz"
  dd if="$image" of=rootfs.ext4 bs=4M iflag=skip_bytes,count_bytes \
    skip=$((1064960 * 512)) count=$((29966336 * 512)) conv=sparse
  mkdir -p runtime/usr/lib/aarch64-linux-gnu
  for lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 libgcc_s.so.1 libstdc++.so.6.0.33; do
    debugfs -R "dump /usr/lib/aarch64-linux-gnu/$lib runtime/usr/lib/aarch64-linux-gnu/$lib" rootfs.ext4
    test -s "runtime/usr/lib/aarch64-linux-gnu/$lib"
  done
  # For this image the libxkbcommon.so.0 link points to libxkbcommon.so.0.13.1.
  debugfs -R 'dump /usr/lib/aarch64-linux-gnu/libxkbcommon.so.0.13.1 runtime/usr/lib/aarch64-linux-gnu/libxkbcommon.so.0' rootfs.ext4
  test -s runtime/usr/lib/aarch64-linux-gnu/libxkbcommon.so.0
  debugfs -R 'rdump /usr/share/X11/xkb runtime' rootfs.ext4
  test -s runtime/xkb/rules/evdev
  ln -s usr/lib runtime/lib
  ln -s aarch64-linux-gnu/ld-linux-aarch64.so.1 runtime/usr/lib/ld-linux-aarch64.so.1
  ln -s libstdc++.so.6.0.33 runtime/usr/lib/aarch64-linux-gnu/libstdc++.so.6
)

# Use the same toolchain PATH as for the ARM64 Release build.
runtime="$PWD/build/vendor/runtime/usr/lib/aarch64-linux-gnu"
loader="$PWD/build/vendor/vendor-ld-linux-aarch64.so.1"
export XKB_CONFIG_ROOT="$PWD/build/vendor/runtime/xkb"
install -m 755 "$runtime/ld-linux-aarch64.so.1" "$loader"
cmake -S . -B build/arm64-emu -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cardputer-zero-arm64.cmake \
  -DZML_ARM64_XKB_ROOT="$PWD/build/arm64-xkb/usr" \
  "-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64;-cpu;cortex-a53;-L;/;$loader;--library-path;$runtime"
cmake --build build/arm64-emu --parallel
ctest --test-dir build/arm64-emu --output-on-failure --no-tests=error
cmp build/arm64/zero-module-lab build/arm64-emu/zero-module-lab
```

These emulated userspace tests use the loader and libc from the selected image.
Invoking the loader explicitly avoids QEMU prefix remapping of the filesystem
root, which would otherwise affect descriptor-relative session storage tests.
The CI ARM64 job cross-builds and checks ELF metadata. The native CI jobs
build and run CTest in Debug and Release.

ZML-05 retains the interpreter and direct libraries from ZML-04B. The metadata
collector and worker add `GLIBC_2.32`, `GLIBC_2.33`, `GLIBCXX_3.4.11`,
`GLIBCXX_3.4.20` and `GLIBCXX_3.4.22` to the checked symbol set. The reference
vendor runtime supplies these versions. The headless tests use a synthetic
filesystem, including under QEMU. They never run a real inventory.

ZML-06A retains the same interpreter and direct libraries. User-local session
storage adds `GLIBC_2.25` for `getrandom` and `GLIBC_2.28` for
`renameat2`. The reference vendor runtime supplies both versions. The native
and QEMU session tests use temporary directories, not owner data or hardware.
ZML-06A.3 additionally links `libxkbcommon.so.0` (`V_0.5.0`) and requires
`GLIBCXX_3.4.9` for reading the vendor map. The ELF checks cover these version
requirements. The QEMU input tests use the reference image's ARM64 XKB library
and layout data with synthetic evdev events.

## ZML-02H physical acceptance

The project owner tested the reviewed `0.0.1-dev` ARM64 Release candidate on
2026-11-30. Implementation, independent code review and physical acceptance
passed. ZML-02 is integrated.

| Field | Verified configuration |
| --- | --- |
| Candidate commit | `55eb65c2177ff105f91f12aedc318eb28c7fb37f` |
| Device and architecture | M5Stack Cardputer Zero, AArch64 |
| Kernel | `6.18.39+rpt-rpi-v8` |
| OS | Debian GNU/Linux 13.7 (Trixie) |
| Runtime | glibc 2.41 |
| Execution | Unprivileged user |
| Binary size | 74,736 bytes |
| SHA-256 | `e9a690e1bdb45c420733688207b490311e7b04ff4c41756563218442f526bace` |

| Acceptance check | Result |
| --- | --- |
| SHA-256 matches the reproducible build | PASS |
| Startup without arguments | PASS, exit 0 |
| `--help` | PASS, exit 0 |
| `--version` prints `zero-module-lab 0.0.1-dev` | PASS, exit 0 |
| `--unknown` prints an error to stderr | PASS, exit 2 |
| Expected stdout and stderr | PASS |

**ZML-02H PASS.** Cardputer Zero CLI support is **Hardware Verified** for
the tested unit, binary, runtime and CLI behaviors. The owner report leaves
the exact board revision, terminal connection method and power setup
unspecified. Boot behavior, device drivers, peripherals and other OS
configurations remain outside the verified scope. All 12 external modules
remain **Planned**. [Hardware safety requirements](HARDWARE_SAFETY.md)

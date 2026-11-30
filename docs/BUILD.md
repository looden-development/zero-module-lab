# Build and platform guide

## Native Linux x86-64

Use CMake 3.20 or newer, GNU Make and a C++17 compiler. The CLI uses the
standard library headers and libc. Configure and build each mode in its
own directory.

```sh
cmake -S . -B build/native-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native-debug --parallel
ctest --test-dir build/native-debug --output-on-failure --no-tests=error

cmake -S . -B build/native-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/native-release --parallel
ctest --test-dir build/native-release --output-on-failure --no-tests=error
./build/native-release/zero-module-lab --version
```

CTest covers no-argument startup, help, version and invalid arguments. It checks
exit status, stdout and stderr. Set `-DBUILD_TESTING=OFF` for a build without tests.

## Cardputer Zero ARM64 Release

Run on Linux x86-64 with CMake, Make, curl, tar with xz support, sha256sum and
GNU readelf. The download script verifies the Arm archive against a pinned
SHA-256 before extraction. It writes under the specified build directory and
requires no system package installation.

```sh
sh cmake/fetch-arm-toolchain.sh build/toolchains
export PATH="$PWD/build/toolchains/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu/bin:$PATH"
cmake -S . -B build/arm64-release -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cardputer-zero-arm64.cmake
cmake --build build/arm64-release --parallel
readelf -W -h -l -d -V build/arm64-release/zero-module-lab
wc -c build/arm64-release/zero-module-lab
```

CMake uses Arm GNU Toolchain **14.3.Rel1** (build arm-14.174, GCC
**14.3.1 20250623**, GNU ld **2.44.0.20250616**) and its bundled GNU/Linux
sysroot with **glibc 2.40**. The build targets the Cortex-A53 with
`-mcpu=cortex-a53` and uses C++17, which also matches the vendor template's
language level. The CLI links dynamically and the ARM64 Release binary needs
only `libc.so.6` plus the system loader. [Arm GNU Toolchain downloads](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
[Arm archive checksum](https://developer.arm.com/-/media/Files/downloads/gnu/14.3.rel1/binrel/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu.tar.xz.sha256asc)

To check reproducibility, repeat the ARM64 commands with a fresh build directory
and compare the executables with `cmp` or `sha256sum`. Two independent local
Release builds with the pinned compiler produced identical bytes. Binary sizes
and hashes describe the recorded toolchains and build options.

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

## Validation evidence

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

### Reproduce the ARM64 tests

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
  for lib in ld-linux-aarch64.so.1 libc.so.6; do
    debugfs -R "dump /usr/lib/aarch64-linux-gnu/$lib runtime/usr/lib/aarch64-linux-gnu/$lib" rootfs.ext4
    test -s "runtime/usr/lib/aarch64-linux-gnu/$lib"
  done
  ln -s usr/lib runtime/lib
  ln -s aarch64-linux-gnu/ld-linux-aarch64.so.1 runtime/usr/lib/ld-linux-aarch64.so.1
)

# Use the same toolchain PATH as for the ARM64 Release build.
cmake -S . -B build/arm64-emulated -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cardputer-zero-arm64.cmake \
  "-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64;-cpu;cortex-a53;-L;$PWD/build/vendor/runtime"
cmake --build build/arm64-emulated --parallel
ctest --test-dir build/arm64-emulated --output-on-failure --no-tests=error
cmp build/arm64-release/zero-module-lab build/arm64-emulated/zero-module-lab
```

These emulated userspace tests use the loader and libc from the selected image.
The CI ARM64 job cross-builds and prints ELF metadata. The native CI jobs
build and run CTest in Debug and Release.

## ZML-02H physical acceptance

The project owner tested the reviewed `0.0.1-dev` ARM64 Release candidate on
2026-11-30. Implementation, independent code review and physical acceptance
passed. Integration is pending.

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

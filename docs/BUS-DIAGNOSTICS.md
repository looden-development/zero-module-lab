# Safe Bus Diagnostics

Open **Bus Diagnostics** from Home. Press **Z** for a snapshot, **F/X** to
select or scroll, **Enter** to open and **Esc** to go back. Left/A also work
for refresh. Holding a key does not repeat refresh. Desktop and headless
tests use the deterministic **MOCK** inventory. Cardputer Zero uses the
Linux metadata provider. The overview, I2C adapters and clients, SPI and UART
nodes, and Grove/EXT controls share the existing renderer and all six theme
combinations. Long fields are ellipsized at the available pixel width.

Opening or navigating never requests a snapshot. On device, a single worker
collects each explicit request and signals the existing event loop when done.
The prior snapshot remains visible while refreshing. Refresh preserves the
adapter number, client address within that adapter or node name when possible.
If the selected object disappears, the UI returns to its list and clamps the
selection. A partial snapshot with no entries is shown separately from a
complete empty inventory. Missing, unreadable, inconsistent, limited and
failed results retain their own indications.

## ZML-08B PaHub preflight

Use `zero-module-lab --pahub-preflight` for a single text report on the
host inventory before considering an **empty** [PaHub v2.1](https://docs.m5stack.com/en/unit/Unit_PaHub_v2.1).
Keep external modules disconnected. This report never authorizes attachment,
power, a DIP change, a scan or an I2C transfer. Active access stays **BLOCKED**.

The desktop build always reports **MOCK FIXTURE ONLY**. The Cardputer build
reports **LINUX METADATA ONLY** and reuses the same bounded snapshot and
[allowlist](#metadata-allowlist) as the GUI. It never falls back to a
fixture. The command accepts no target, address or path. It starts no UI or
refresh worker and does not load user settings or sessions. It writes the
report to stdout. Exit 0 means the report was printed, even with incomplete
evidence or conflicts. Exit 1 indicates report failure and 2 invalid arguments.

The report requires the existing shared-bus evidence before listing direct
registrations on i2c-1. Missing evidence on another CM0 or a development
board is expected. For the eight possible seven-bit PaHub addresses:

| Output | Meaning |
| --- | --- |
| REGISTERED - conflict | A direct kernel registration was observed, even if unbound. Do not use this address. |
| UNKNOWN | The registry snapshot is incomplete. Absence cannot be assessed. |
| not listed | No matching direct registration was recorded. No claim about physical occupancy or exclusive access. |

The address notes describe possible overlaps with [ENV-III QMP6988](https://docs.m5stack.com/en/unit/Unit_ENV-III)
at the hub default 0x70 and [ENV-II BMP280](https://docs.m5stack.com/en/unit/Unit_ENV-II)
at 0x76. They are static references. Ten-bit registrations, devices on
other logical adapters, descendants behind muxes, unregistered hardware
and competing userspace processes require separate consideration.
Node permissions and control path availability cannot establish the Grove
mode, actual power or electrical compatibility. The
[ZML-08A decision](PAHUB-ENV-II.md) remains in force.

### Owner check after separate authorization

1. Use a reviewed ARM64 build on the Cardputer Zero with no external module
   connected. Keep APPLaunch running. From a normal user shell run only
   `./zero-module-lab --pahub-preflight`. No display or input takeover is needed.
2. Check for the Linux metadata header and the blocked state. Compare direct
   registrations with the previous I2C1 record. Record differences as findings.
   If shared bus evidence is missing, record that message and stop.
3. Save the output and exit status with the build SHA, OS, kernel, board
   revision and setup. Do not change controls or attach anything to follow up.
   This validates reporting only. Powered hub qualification is still open.

## Metadata allowlist

| Object | Permitted operation and meaning |
| --- | --- |
| `/sys/bus/i2c/devices/` | Enumerate entries once. Parse `i2c-N` and `N-HHHH`, resolve their links to same-named directories in `/sys/devices/` and recheck registration after collecting fields. `N` is decimal and `HHHH` is four hexadecimal digits. |
| `<registered adapter or client>/name` | Read bounded regular-file data. Linux I2C `name_show()` formats the stored adapter/client `name` member. It does not perform I2C traffic. |
| `<registered adapter>/device`, `mux_device`, `of_node` and `<controller>/of_node` | Inspect and validate links. `device` can point to the physical controller or parent logical adapter. `of_node` is used as a path only. |
| `<registered client>/driver` | Inspect the link to `/sys/bus/i2c/drivers/`. A missing link on a still-registered client gives **Unbound**. A broken or unreadable link gives a metadata error. |
| `<resolved mux>/subsystem` and `channel-N` | Inspect the subsystem link and enumerate the mux directory once per child. Inspect links matching `channel-N` only. Require the exact adapter target to assign a channel. I2C-client muxes are matched to registered client targets. Platform muxes do not need a registered I2C address. |
| `/sys/firmware/devicetree/base/compatible` | Read the bounded root string list. Linux OF `of_node_property_read()` copies the stored firmware property. |
| `/dev`, `/dev/i2c-N`, `/dev/spidevN.M`, `/dev/ttyAMAN`, `/dev/ttySN`, `/dev/serial0`, `/dev/serial1` | Enumerate `/dev` once and match the exact numeric names. Check type and effective-user read/write access with `lstat` and `faccessat`. The two serial aliases must resolve to allowed tty character nodes under `/dev`. This never opens a character node. |
| `/sys/class/leds/{grove_fun,grove_5v_out,ext_usb_gpio_fun,ext_5v_out}` | Check directory or link existence under `/sys/devices/`. Read no attribute from any of these interfaces. |

The two file reads above are the entire attribute allowlist. The scanner
uses directory enumeration, stat, link inspection and permission checks
elsewhere. It has no transport, ioctl, external command execution, filesystem
write, power or routing operation. It never reads `brightness` or
`max_brightness`. The GPIO LED getter may map a negative GPIO error to an
apparent enabled state. Reading Grove power can also cause internal I2C
communication through M5IOE1. Grove and EXT mode and power remain **Not
verified**. [Linux I2C sysfs](https://docs.kernel.org/i2c/i2c-sysfs.html),
[I2C core name and address encoding](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/i2c/i2c-core-base.c#L666),
[I2C mux links](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/i2c/i2c-mux.c),
[Linux OF property reader](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/of/kobj.c#L27-L33),
[Raspberry Pi UART aliases](https://www.raspberrypi.com/documentation/computers/configuration.html#primary-and-secondary-uarts),
[Grove readback and ENV-II blockers](ENV-II.md#live-hardware-blockers)

## Evidence limits and resource impact

- A client is a kernel registration. Names and drivers stay separate from
  physical identity. Seven-bit addresses are shown directly. Values from
  `a000` through `a3ff` are decoded as 10-bit addresses. Other encodings
  are displayed as unsupported. An empty list does not establish a free bus
  or address. A node or access check gives no connector routing, exclusive
  access, physical presence or electrical compatibility guarantee.
- The Cardputer annotation requires the CM0 root compatible string, adapter 1
  linked to the reviewed physical controller's OF path and matching internal
  keyboard and I/O expander registrations. The board design shares I2C1
  between internal devices, EXT and Grove when Grove selects I2C. Friendly
  labels additionally match the exact kernel client name and address.
  The fixture models the owner's five adapters and six I2C1 clients. The
  extra I2C10 client at `0x10` has unconfirmed identity. SPI/UART access and
  node examples in the fixture are illustrative. Live ENV-II remains blocked.
  [CM0 device tree](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/arch/arm/boot/dts/broadcom/bcm2710-rpi-cm0.dts),
  [Cardputer Zero overlay v5](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/CardputerZero/cardputerzero-v5-overlay.dts)
- Each snapshot retains up to 32 adapters, 128 clients and 32 entries each for
  SPI and UART. It examines up to 512 entries per top-level directory and
  128 entries per mux lookup. File data is capped at 256 bytes and resolved
  path lengths below 1024 bytes. Caps and inconsistent or disappearing entries
  can produce partial results. The snapshot is a best-effort view of a changing
  kernel inventory. There is no idle worker, continuous refresh or on-disk
  diagnostic log. The worker can coexist with the previous snapshot during
  refresh. The owner observed 1839 KiB PSS at cold Home and 2056 KiB after
  ten completed refreshes. The runtime record includes the ZML-04B
  comparison and the measurement limits.
  [Cardputer Zero diagnostics runtime baseline](BUILD.md#cardputer-zero-diagnostics-runtime-baseline)

### Worker shutdown (LOW-08)

Leaving Diagnostics keeps the application responsive while a refresh finishes.
The completed snapshot is available on return. A refresh request made while
one is in progress is ignored. Shutdown joins the worker, so an in-progress
filesystem operation can delay application exit and return to APPLaunch.
The worker cannot cancel that operation. Entry counts and read sizes are
bounded, but kernel operation duration has no strict bound. LOW-08 remains
open and non-blocking. The owner accepted normal refresh lifecycle and
APPLaunch restoration. The acceptance did not establish that an indefinitely
delayed kernel filesystem operation can be cancelled or completed within a
fixed time.

## Owner acceptance and verification scope

The owner reported ZML-05V desktop acceptance **PASS (29/29)** on 2026-12-02
and ZML-05H Cardputer Zero acceptance **PASS (28/28)** on 2026-12-03. Bus
Diagnostics is **Hardware Verified** for the tested Cardputer Zero
configuration and the owner-observed metadata-only behavior. [Full acceptance record](BUILD.md#zml-05-owner-acceptance)

Physical presence of arbitrary registered devices, electrical compatibility
of external modules, free I2C addresses, exclusive peripheral access, actual
Grove/EXT mode and power, and live external sensor communication are outside
that verification scope. Active peripheral access and Live Grove remain
blocked. ENV-II remains **Experimental (mock only)**. The other 11 modules
remain **Planned**.

## Reusable owner regression checks

- **Desktop.** Verify the MOCK and METADATA ONLY badges, manual refresh,
  numeric ordering, platform mux channels, stable selection, detail and back
  navigation, empty-list wording, Live ENV-II blocked state and readability
  in all six appearances. Verify existing ENV-II mock behavior is unchanged.
- **Cardputer Zero after separate authorization.** With no external module
  connected, use the [owner-operated APPLaunch handoff](BUILD.md#owner-operated-applaunch-handoff).
  Compare the snapshot with the owner's recorded kernel metadata. Check both
  platform mux children, internal/shared bus context, the unconfirmed I2C10
  client, node and permission distinctions, responsive refresh, and **Not
  verified** mode and power.
  Record Home and post-refresh PSS if measuring overhead. Leave the Grove/EXT
  controls untouched and live ENV-II blocked.
- **Cardputer Zero refresh lifecycle.** From the overview, press Z and leave
  Diagnostics with Esc while refresh is pending if the pending state is visible.
  Check that Home responds and that returning after completion shows the
  snapshot without another refresh. Press Z again while a refresh is pending
  and check that no second refresh is queued. After completion, press Z once
  more and confirm a new refresh can complete. Exit normally and verify that
  APPLaunch restores the LCD and keyboard. Record any delay during shutdown.

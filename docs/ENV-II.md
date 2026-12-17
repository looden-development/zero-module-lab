# Unit ENV-II mock implementation and safety record

## Scope and evidence

| Area | ZML-04B status |
| --- | --- |
| Protocol | Implements the documented SHT30 `0x44` and BMP280 `0x76` subset for M5Stack Unit ENV-II, SKU U001-B. |
| Software verification | An in-memory mock exchanges protocol bytes. Native CTest and ARM64 QEMU cover the protocol, failure states, lifecycle and the shared UI. |
| Owner GUI and mock acceptance | Desktop 16/16 and physical Cardputer Zero 22/22. [Acceptance and runtime baseline](BUILD.md#zml-04b-owner-acceptance) |
| Electrical compatibility | Unresolved. Direct connection to Cardputer Zero Grove is blocked. |
| Physical ENV-II sensor communication | Unverified. Support is **Experimental (mock only)** on desktop and ARM64. |

The catalog module type identifies ENV-II. The selected route belongs to a test
session. The application constructs only `MockEnvTransport`. Grove and unknown
routes cannot start a session. No Linux I²C backend, configuration switch,
environment override or CLI option enables sensor access, changes Grove state
or falls back to another route. The existing display and keyboard interfaces
are used only for the application shell. [M5Stack U001-B](https://docs.m5stack.com/en/unit/Unit_ENV-II)

## Protocol and lifecycle

- **SHT30.** Write `F3 2D`, wait 1 ms, then read the status word and CRC.
  Require the heater to be off. Write `24 00` to start one high-repeatability
  conversion without clock stretching. After 20 ms, read six bytes and check
  both CRCs. Decode temperature and humidity only from a valid pair, within the
  assembled unit's 0–60 °C operating range. The status/CRC check establishes
  protocol behavior. The optional individual sensor serial number is outside
  this slice. [Sensirion SHT3x-DIS v7 §2.2, §4.1, §4.3, §4.11–4.13](https://admin.sensirion.com/media/documents/213E6A3B/63A5A569/Datasheet_SHT3x_DIS.pdf),
  [Sensirion reference status-command delay](https://github.com/Sensirion/embedded-sht/blob/master/sht3x/sht3x.c),
  [SHT3x Electronic Identification Code](https://sensirion.com/media/documents/E5762713/63D103C2/Sensirion_electronic_identification_code_SHT3x.pdf)
- **BMP280.** Read `D0` and require `58`. Check `F3`, sleep mode in `F4`, and
  filter/SPI 3-wire disabled in `F5`. Decode the 24 bytes at `88–9F`. `T1` and
  `P1` are unsigned, the other ten coefficients signed, all little-endian.
  Reject all-zero/all-ones trim data and zero `P1`. Write `F4 25` for forced
  mode with ×1/×1 oversampling. After 10 ms, check `F3` again and read six
  bytes from `F7` in a single burst. An initial or post-conversion busy check
  allows one additional status read after 5 ms. Reject skipped ADC values,
  invalid compensation and pressures outside 300–1100 hPa. Use the same
  sample's BMP280 temperature to compute `t_fine`. The §3.12 fixture uses
  `adc_T=519888` and `adc_P=415148` in the order specified by the register
  map. The register columns in the worked example are transposed. The test
  allows 0.02 Pa around its 100653.27 Pa reference to account for the §8.1
  integer `t_fine` truncation. [Bosch BMP280 rev. 1.26 §3.6–3.8, §3.11–3.12,
  §4.2–4.3, §5.2.2 and §8.1](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp280-ds001.pdf)
- **Session.** Enter explicitly starts the mock. The event loop waits for keys
  or the next monotonic deadline. Conversions advance in short, in-memory
  steps. One cycle starts per second at most. Missed intervals are skipped.
  A failing sensor is stopped for that session and the other can continue.
  Pause and Esc discard pending results. Esc also drops the session history.
  Readings become stale after two seconds without a fresh value. The graph
  uses elapsed timestamps and up to 300 samples from the last five minutes.
  Invalid values and interrupted sampling leave gaps. Extrema use valid values
  in that window. History stays in RAM.

## Live hardware blockers

**Electrical.** U001-B powers the two sensor interfaces at 3.3 V, but SDA and
SCL each have a 4.7 kΩ pull-up to the red 5 V Grove supply. The initial
ZML-04A estimate used that pull-up and the CM0's 1.8 kΩ pull-up to 3.3 V and
gave 3.77 V. Cardputer Zero C154 V0.6.1 sheet 5 also shows R76/R77, one 2.2 kΩ
pull-up to `VSYS_3V3` per line. Including all three conductances gives
`(5/4700 + 3.3/1800 + 3.3/2200) / (1/4700 + 1/1800 + 1/2200) ≈ 3.596 V`.
Both estimates assume nominal rails, all corresponding paths connected and
ideal high-impedance inputs. The revised estimate is approximately the
sensors' 3.6 V nominal absolute maximum. Resistor and rail tolerances, actual
board revisions and populations, loading, switching transients, rise time,
sink current, backfeed and power sequencing remain unverified. The Grove
analog mux selects a signal path. It provides no logic-level conversion. Any
future qualified setup must protect **both** sides, including the module
side. The port is a 5 V output rated below 500 mA. The complete module's
maximum draw and inrush are unverified. Connection changes are made with
power off under separate authorization. [U001-B schematic](https://static-cdn.m5stack.com/resource/docs/products/unit/envII/envII_sch_01.webp),
[Cardputer Zero C154 V0.6.1 sheets 5 and 10](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1243/C154-CardputerZERO_SCH_V0.6.1_20260702.pdf),
[CM0 datasheet §4.1 and §4.3.2](https://pip-assets.raspberrypi.com/categories/1286-raspberry-pi-compute-module-zero/documents/RP-009251-DS-3-cm0-datasheet.pdf),
[Cardputer Zero pinout and ratings](https://docs.m5stack.com/en/CardputerZero),
[SHT3x-DIS §2.3](https://admin.sensirion.com/media/documents/213E6A3B/63A5A569/Datasheet_SHT3x_DIS.pdf),
[BMP280 §2](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp280-ds001.pdf)

**Port and bus.** The vendor overlay maps Grove to 100 kHz I²C1 in I²C mode.
I²C1 is shared by the internal peripherals and EXT. The owner reported both
Grove controls at `brightness=0` and `max_brightness=1`. A future live path
needs an error-aware source for port state. The LED getter can treat a
negative GPIO result as enabled, and reading `grove_5v_out` may itself use
internal I²C via M5IOE1. Brightness alone cannot authorize a session. Confirm
the exact adapter, mode and power independently before live testing. The
registered clients at `0x10`, `0x32`, `0x34`, `0x4F`, `0x55` and `0x68` on
`i2c-1` remain reserved. Registration data cannot establish the remaining
physical occupancy. The approved setup must have no other users of the
sensor addresses. Regular `I2C_SLAVE` does not reserve an address, and
`I2C_RDWR` bypasses its bound-client check. The ZML-04A design excludes both
`I2C_RDWR` and `I2C_SLAVE_FORCE` from an initial live path. No scan or address
ACK can resolve wiring, ownership or module identity. [Vendor overlay v5](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/CardputerZero/cardputerzero-v5-overlay.dts),
[Linux GPIO LED getter](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/leds/leds-gpio.c#L75-L111),
[M5IOE1 getter](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/m5ioe1-1.0/m5ioe1.c#L349),
[Linux i2c-dev ownership checks](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/i2c/i2c-dev.c#L224),
[hardware safety rules](HARDWARE_SAFETY.md)

### LOW-05 owner electrical evidence

The owner inspected the original M5Stack Unit ENV-II U001-B purchased for a
M5StickC K016-D. Its PCB is marked `UNIT-ENV II V1.2` and `2020`. Both pull-up
resistors are marked `472`. The module was disconnected and unpowered for all
measurements.

| Measurement | Resistance |
| --- | ---: |
| VCC to outer R1 pad | Approximately 0 Ω |
| VCC to inner R1 pad | 4.65 kΩ |
| VCC to outer R2 pad | Approximately 0 Ω |
| VCC to inner R2 pad | 4.67 kΩ |

The readings confirm that both resistor supply pads connect to incoming VCC
on this specimen. Powered bus voltage, signal-side continuity, full electrical
compatibility and other PCB revisions remain unverified. LOW-05 is closed for
the recorded evidence. Direct Grove connection and live hardware access remain
blocked.

The owner sent an official technical inquiry to M5Stack on 2026-12-02 about
Cardputer Zero electrical compatibility, legacy Units, supported module
revisions, PaHub and non-invasive compatibility options. M5Stack replied on
2026-12-11 with general adapter guidance. The [ZML-08A electrical review](PAHUB-ENV-II.md)
keeps direct Grove and PaHub routes blocked for this ENV-II. Even a disabled
data channel leaves the sensor board connected to the supply. No modification
of the original module is approved.

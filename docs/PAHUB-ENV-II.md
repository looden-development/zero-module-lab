# ZML-08A — PaHub v2.1 and ENV-II electrical review

**Decision — keep live access blocked.** This review covers the Cardputer Zero
Grove port, Unit PaHub v2.1 (U040-B-V21) and Unit ENV-II (U001-B, owner PCB
V1.2, 2020). It authorizes no connection or test. All ZML module support
remains Experimental (mock only). [Safety rules](HARDWARE_SAFETY.md)

| Candidate path | Decision | Reason |
| --- | --- | --- |
| Grove to ENV-II directly | Blocked | Conflicting pull-up rails, insufficient margin and unresolved host limits. |
| Grove to an empty PaHub | Pending separate qualification | Check actual population, LOW current, bus ownership and power sequencing. |
| PaHub CH0–CH5 to ENV-II | Blocked even with the channel deselected | The branch still receives power. Its local pull-ups can bias the sensor pins above their limits. |

## Manufacturer guidance

M5Stack support replied on 2026-12-11. It described the Grove GPIOs as
isolated, discouraged extended use of 5 V logic, reported no compatibility
list and suggested PaHub or PbHub adapters for older Units. This is general
guidance. It supplies no voltage guarantee, approved exposure time or
qualification for this exact combination. PaHub is the relevant I2C device.
[PbHub](https://docs.m5stack.com/en/unit/Unit_PbHub_v1.1) expands Port B
functions and is outside this review.

## Trace the three supplies

1. **Host.** The [Cardputer Zero pin map](https://docs.m5stack.com/en/CardputerZero)
   specifies switchable UART/I2C signals and a separately enabled 5 V output
   rated below 500 mA. The default signal mode is UART. The
   [C154 V0.6.1 schematic, sheets 5 and 10](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1243/C154-CardputerZERO_SCH_V0.6.1_20260702.pdf)
   shows the signal selector and R76/R77, 2.2 kΩ to VSYS_3V3. The
   [CM0 datasheet, GPIO2/3](https://pip-assets.raspberrypi.com/categories/1286-raspberry-pi-compute-module-zero/documents/RP-009251-DS-3-cm0-datasheet.pdf)
   documents 1.8 kΩ pull-ups. Verify the actual host revision and fitted paths.
   Signal selection alone establishes no 5 V tolerance.
2. **Hub.** The [PaHub v2.1 schematic, page 3](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/static/pdf/static/en/unit/Unit_PaHub_v2.1.pdf)
   and [full-size drawing](https://static-cdn.m5stack.com/resource/docs/products/unit/Unit-PaHub2.1/img-103440a9-d7e4-4aab-b784-825aa9b35614.png)
   show J7 VCC wired to J1–J6 VCC. U2 (HT7533) supplies the local 3.3 V rail
   for U1 (PCA9548AP), input pull-ups R5/R6 and channel resistor networks
   R1–R3. Each SDA/SCL line has a 10 kΩ pull-up on its own segment.
   J1 carries SD0/SC0. A channel mask switches data paths only.
3. **Sensor board.** The [ENV-II schematic](https://static-cdn.m5stack.com/resource/docs/products/unit/envII/envII_sch_01.webp)
   shows R1 on SCL and R2 on SDA, each 4.7 kΩ to incoming VCC. The
   module's separate HT7533 powers SHT30 VDD and BMP280 VDD/VDDIO at
   3.3 V nominal. [Owner observations](ENV-II.md#low-05-owner-electrical-evidence)
   support the supply-side connection. The recorded values are in-circuit
   resistances. Signal-side continuity and actual operating voltages remain open.

## Owner evidence from 2026-12-17

The owner reported 0 V on the disconnected, unpowered PaHub and a 0.27 Ω
shorted-lead reading with an OWON HDS272S. The following two-wire readings
include the leads. Each reading compares the input with the corresponding
terminal on one output. No resistance between supply and ground was measured.

| Channel | GND to GND | VCC to VCC |
| --- | ---: | ---: |
| CH0 | 0.28 Ω | 0.28 Ω |
| CH1 | 0.33 Ω | 0.29 Ω |
| CH2 | 0.33 Ω | 0.29 Ω |
| CH3 | 0.33 Ω | 0.29 Ω |
| CH4 | 0.32 Ω | 0.29 Ω |
| CH5 | 0.33 Ω | 0.29 Ω |

All 12 readings support the schematic's common ground and supply connections.
The differences from the lead reading (0.01–0.06 Ω) do not resolve individual
trace resistances. The [meter manual](https://files.owon.com.cn/probook/HDS200_series_user_manual.pdf)
lists 0.01 Ω resolution and ±(0.8% of reading + 10 digits) on the 200 Ω range.
These checks cover neither data paths nor operating voltage, load or sequencing.
No powered test, actual I2C address or DIP setting is claimed.

## What changes when the channel is selected

[NXP PCA9548A, sections 6.2.1, 6.4–6.5 and table 7](https://www.nxp.com/docs/en/data-sheet/PCA9548A.pdf)
describes the bidirectional switches. A valid power-on reset deselects every
channel. An application restart does not establish that the switch reset.

| State | SDA and SCL | Implication |
| --- | --- | --- |
| Deselected | The host pull-ups are outside the branch circuit. | The branch still receives supply power and its own pull-ups set the idle voltage. |
| Selected, idle HIGH | A nonlinear pass gate limits the voltage transferred between segments. Each side can rise further through its own pull-ups. | The gate cannot limit a voltage generated locally on the sensor side. |
| Selected, LOW | The conducting path couples the segments. | The device holding a line LOW sinks current from pull-ups on both sides. |

At a switch supply of 3.0–3.6 V, table 7 specifies a maximum switch output
of 2.8 V with the switch input equal to the supply and a −100 µA test current.
That value is below the nominal 3.3 V bus rail, consistent with the NXP
translation criterion. It is a transfer characteristic. A local pull-up can
still drive the pin above 2.8 V. The common ground also rules out galvanic
isolation. Channel selection takes effect after STOP and leaves VCC unchanged.

## Sensor-side HIGH with a deselected channel

For **one** idle line on a deselected branch, assume nominal rails, common
ground, fitted components, negligible leakage and no drive or clamp current.

    Vopen = (5.0 / 4700 + 3.3 / 10000) / (1 / 4700 + 1 / 10000)
          = 4.456 V

This is an unloaded network estimate. It is not a measured voltage. The
[SHT3x-DIS table 6](https://admin.sensirion.com/media/documents/213E6A3B/63A5A569/Datasheet_SHT3x_DIS.pdf)
limits SDA and SCL to VDD + 0.3 V. The
[BMP280 table 3](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp280-ds001.pdf)
limits interface pins to VDDIO + 0.3 V. Both give **3.60 V absolute maximum**
at 3.30 V. Normal operation needs margin below that rating.

At an assumed 3.60 V node the two resistors still supply a net
(5.0 − 3.6)/4700 − (3.6 − 3.3)/10000 ≈ 268 µA per line.
This is the current some other path would have to absorb to hold that
voltage. It establishes neither an actual clamp current nor an allowed
injection current. A low meter reading alone could conceal conduction or
backfeed. Do not energize ENV-II to check this prediction.

The [direct Grove estimate](ENV-II.md#live-hardware-blockers) of 3.596 V
uses different pull-ups. It cannot be reused behind the switch.

## Independent host-side LOW check

Assume the I2C route is selected and the two host pull-ups and the hub
input pull-up are all present at 3.30 V. Neglect cable and switch resistance.
Even with no children, the combined resistance per line is approximately
901 Ω (1.8 kΩ, 2.2 kΩ and 10 kΩ in parallel). A device holding the line
at 0.40 V would sink about 3.22 mA. Compare the PCA9548A table 7 SDA
guarantee of 3 mA at 0.40 V with the
[I2C specification, sections 6 and 7](https://www.nxp.com/docs/en/user-guide/UM10204.pdf).
This exceeds the guaranteed test point. It does not prove a specific LOW
voltage or a failure. Qualify actual pull-ups, each driver's limits, VOL,
rise time, capacitance and tolerances before considering an empty hub.

With a single ENV-II branch selected, a first-order estimate at a common
0.40 V LOW adds (3.3 − 0.4)/10000 and (5.0 − 0.4)/4700 amperes to the host
current. This gives **4.49 mA** per asserted line before accounting for switch
and cable drops. The SHT3x-DIS LOW specification uses a 3 mA load at 0.4 V.
The selected channel therefore also needs a driver-specific LOW assessment.
Neither current estimate is a measured value or proof of malfunction.

## Evidence needed next

- Ask M5Stack whether the published U001-B circuit applies to V1.2 (2020).
  Request the actual pull-up rails, any intervening circuitry and the worst-case
  voltages at SHT30 SDA/SCL and BMP280 SDI/SCK relative to their supplies.
  Include startup, deselected idle, selected traffic and shutdown. Ask for
  evidence of permitted injection currents and reverse-power behavior.
- If the exact combination lacks qualification, request a supported sensor
  revision or a non-invasive interface that addresses the sensor-side rails.
  An upstream-only translator leaves the local divider intact. Assess rail
  sequencing, reverse current, inrush and total load separately.
- Retain the [shared-bus restrictions](ENV-II.md#live-hardware-blockers).
  The [PaHub address range](https://docs.m5stack.com/en/unit/Unit_PaHub_v2.1)
  includes 0x76, also used by the ENV-II BMP280. Check actual DIP settings,
  existing clients and planned addresses offline. Never infer identity from
  an ACK. A saved mock mask grants no permission to enable any real channel.

A future validation of an empty PaHub would cover only that configuration.
The ENV-II decision remains separate. No powered test is authorized.

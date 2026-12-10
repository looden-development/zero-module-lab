# ZML-07AB module mocks

These six modules are **Experimental (mock only)**. The separate
[ZML-07CD record](MODULE-MOCKS-07CD.md) covers the remaining five catalog modules. Opening a catalog entry
shows its details and the live **BLOCKED** label. Enter on **Open MOCK
diagnostics** opens a fresh simulation. No module activity starts in the
catalog or details, and Esc or Backspace closes the simulation and drops its
state. Only a held Dual Button starts a periodic redraw (100 ms). The other
modules wait for input without polling, do not collect history and never
write simulator state to storage. All controls use the shared renderer and
input handling. F/X chooses a
row, Z/C changes its value and Enter runs the focused action. No input or
output on these screens comes from, or goes to, a connected device.

## Variants, behavior and official evidence

| Exact variant | Implemented mock behavior | Official evidence |
| --- | --- | --- |
| Unit Joystick2 **U024-V2** | Grove I²C. Unsigned little-endian 16-bit X/Y (0–65535), centered and four cardinal extremes, active-low push button and one WS2812C preview. The marker uses ZML's −100…+100% display scale, not a calibration or the firmware's mapped offset values. A short reply hides readings until recovery. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_Joystick2) · [I²C protocol](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/products/unit/Unit-JoyStick2/5c89a128c77c6e9b7b13f85a8abdb91.png) · [Driver](https://github.com/m5stack/M5Unit-Joystick2/blob/b8ef71b8d5b7933934c7a2c93b28832a35592073/src/m5_unit_joystick2.cpp) |
| Unit Scroll **U186**, V1.0 schematic | Grove I²C. Signed little-endian position and read-cleared movement, CW/CCW, active-low push button, reset and one WS2812C preview. Limit fixtures exercise both signed rollover boundaries. A short reply hides readings. One Z/C action advances one simulated count. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_Scroll) · [I²C protocol](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/products/unit/UNIT-Scroll/a956f5806067b326d0d8330a33710cc.png) · [Driver](https://github.com/m5stack/M5Unit-Scroll/blob/1a85ea79649f4593f381a789cab1ae57c3f02d86/src/M5UnitScroll.cpp) |
| Unit Step16 **U198**, V1.0 schematic | Grove I²C. Dial visits 0–15 in both directions. Decimal and 0–F hexadecimal readouts, seven-segment preview with Always On/Off and 0–100% level, and an independent RGB indicator with preset and level. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_Step16) · [I²C protocol](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1160/Unit-Step16_Protocol.pdf) · [Driver](https://github.com/m5stack/M5Unit-Step16/blob/1b2c773172675d7ce6358b39f832968395c2ecf2/src/unit_step16.cpp) · [Firmware](https://github.com/m5stack/M5Unit-Step16-Internal-FW/blob/main/code/Uint_Step16/Core/Src/main.c) |
| Unit ByteButton **U192**, V1.0 schematic | Grove I²C. Eight packed active-low inputs, individual toggles, simultaneous/alternating fixtures and markers for transitions in the last sample. Nine individually selectable RGB888 previews in user-defined mode, each with a preset and a 0–255 level. The missing reply fixture hides inputs and previews until recovery. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_ByteButton) · [I²C protocol](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/products/unit/Unit%20ByteButton/Byte_Button%20Protocol.pdf) · [Driver](https://github.com/m5stack/M5Unit-ByteButton/blob/160e4543606d97b228ba8ac14c5178dd797ac87c/src/unit_byte.cpp) · [Firmware](https://github.com/m5stack/M5Unit-ByteButton-Internal-FW/blob/main/code/app/Core/Src/main.c) |
| Unit Dual Button **U025**, V1.1 schematic | Two independent active-low digital inputs. Enter on Red or Blue latches or releases that simulated input. Press counts and hold duration come from ZML's steady clock and are not device data. Both controls can be held at once. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_Dual_Button) · [Official digital input example](https://github.com/m5stack/M5Stack/blob/e4e05109297c193559562b62ee4b5f276bc19b01/examples/Unit/DUAL_BUTTON/DUAL_BUTTON.ino) |
| Unit RGB **U003**, V1.0 schematic | Three chained SK6812 RGB LEDs, not an I²C unit. The vendor example uses GRB order on the signal. ZML edits logical R/G/B and a software level independently in 0–255, with separate drafts and simulated applied colors for all three LEDs. Enter on **Apply LED** affects only the selected simulated LED. **All off** clears applied colors and keeps the drafts. No signal or waveform is generated. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_RGB) · [Official three-pixel GRB example](https://github.com/m5stack/M5Stack/blob/e4e05109297c193559562b62ee4b5f276bc19b01/examples/Unit/RGB_SK6812/RGB_SK6812.ino) |

The I²C codecs use only documented operations. Joystick2 and ByteButton
encode RGB888 as B, G, R and a reserved zero byte. Scroll uses an initial
reserved zero followed by R, G, B. The Step16 static display modes use 0x00
and 0xFE as shown in the V1 protocol and the firmware's default. No driver
opens a peripheral transport. Tests exercise platform-independent fixtures
and never establish module identity or electrical compatibility.

Timed dimming/direction settings on Step16, ByteButton automatic LED rules,
RGB chaining beyond one unit, calibration, firmware/address changes and
per-device flash writes are outside this batch. Brightness in all previews
is a visual simulation, not measured LED output.

## Saved LED plans

On Joystick2, Scroll, Step16, ByteButton and RGB instances, **LED preset
plan** in Session Builder stores Off, Red, Green, Blue, White or Amber for
that instance. For multi-LED modules this is one intended base color, not a
per-pixel program. Full channel, brightness and per-LED layouts remain in the
standalone mocks only. The plan is never loaded into a standalone mock,
executed by Lab Sessions, or sent to physical hardware. Dual Button has no
output plan. Saved record format v1 and opaque payload preservation are
unchanged. [Lab Sessions storage](LAB-SESSIONS.md#version-1-record)

## Cardputer Zero owner acceptance

On 2026-12-10 the owner reported **9/9 HUMAN QA PASS** on the physical
Cardputer Zero mock GUI using candidate `1d382c75227a2e15748bd97f9c8a089eeda53af7`.
The ARM64 Release binary was 383,128 bytes with SHA-256
`136a3cc509f8dd6a255b1520b788c1bf359c20a81e62fe90f51df5f4e21f9de9`.

| Mock-GUI check | Owner result |
| --- | --- |
| MOCK lifecycle | PASS |
| Joystick2 | PASS |
| Scroll | PASS |
| Step16 | PASS |
| ByteButton | PASS |
| Dual Button | PASS |
| RGB | PASS |
| Lab Sessions LED presets | PASS |
| UI and readability | PASS |

Separately, **APPLaunch restoration, LCD and keyboard passed**. The targeted
Backspace regression also passed **3/3** on this candidate. The owner
reported no defects or additional UX requests. The earlier ZML-06BH Session
Builder acceptance remains **8/8** on its own tested candidate.
[Candidate and handoff record](BUILD.md#zml-07ab-owner-acceptance) ·
[Backspace results](LAB-SESSIONS.md#zml-06b1-owner-qa)

The results verify the tested GUI and simulated behavior only, not physical
peripheral communication, electrical compatibility or output activation.
ENV-II and the six new modules remain **Experimental (mock only)**.

## Combined owner checklist

Use the desktop candidate or an authorized Cardputer Zero mock-GUI run with
all external modules disconnected and disposable XDG configuration and data.
This is the checklist used for the acceptance above. For future authorized
checks, record PASS, FAIL or NOT OBSERVED. Reuse the accepted evidence for
unchanged behavior rather than repeating the Foundation, Session Builder or
full keyboard checklists.

1. Open a new module's details. Confirm live access is **BLOCKED** and that
   **Open MOCK diagnostics** is explicit. Change a value, then leave and reopen
   the mock to see fresh state and a clear **MOCK** label.
2. **Joystick2:** Cross-check center and two opposite extremes against raw X/Y
   and the displayed marker. Toggle the button, select an LED preset and
   confirm that the short-reply scenario hides readings and recovers.
3. **Scroll:** From Positive limit rotate CW across the signed boundary.
   Reverse to check CCW, toggle the button and reset to zero. Change the LED
   preset and check its preview.
4. **Step16:** Rotate left from 0 to F and right through 0. Check decimal and
   hex, switch off the seven-segment display without changing position, and
   adjust the independent RGB indicator.
5. **ByteButton:** Start with Alternating and toggle a different button to
   leave several pressed. Check the transition marker and change LED 8 without
   changing another LED.
6. **Dual Button:** Latch Red then Blue. Release them separately and check
   independent counts and retained hold durations. Reset stats.
7. **RGB:** Select more than one LED. Edit a preset or channel and brightness,
   compare Draft preview with SIM applied, then use Apply LED and All off.
8. **Saved plans:** Add two RGB instances to a disposable template, set two
   LED presets, save and reopen. Check both plans persisted independently and
   that opening the standalone mock still starts with all LEDs off.
9. In one alternate skin/mode, check focus, the mock marker, readouts and the
   RGB scrolling controls for readability on the target display.

Passing the checklist exercises mock GUI behavior only. The modules remain
**Experimental (mock only)** and none is Hardware Verified.

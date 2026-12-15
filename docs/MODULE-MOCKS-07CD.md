# ZML-07CD module mocks

This batch completes standalone mock coverage of the original twelve-module
catalog. The live path is **BLOCKED** for every module. The catalog and details
are idle. **Open MOCK diagnostics** starts a fresh software fixture. F/X chooses
an option, Z/C changes its draft or fixture, Enter runs the displayed action and
Esc or Backspace drops the state and cancels pending deadlines. No new mock
polls while idle, retains a history or writes simulator state to storage.

## Exact variants and official evidence

| Variant | Interface and implemented behavior | Sources |
| --- | --- | --- |
| Unit PaHub v2.1 **U040-B-V21** | PCA9548AP Grove I²C multiplexer. The model uses its one-byte channel control, with six exposed bits for CH0–CH5. Each channel toggles independently, multiple bits can be set and All channels off clears the mask. A missing reply hides the mask and rejects operations until recovery. The mask never indicates downstream presence. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_PaHub_v2.1) · [PCA9548A control register](https://www.nxp.com/docs/en/data-sheet/PCA9548A.pdf) · [M5Stack driver](https://github.com/m5stack/M5Unit-HUB/blob/748e70f1feb4daebf874f93f87216c8db45f20c0/src/unit/unit_PCA9548AP.cpp) |
| Unit EXT.IO2 **U011-B** | STM32F030F4P6 Grove I²C. The V3 firmware map drives eight independent digital input/output, ADC, servo, NeoPixel and PWM mode fixtures. It models aligned little-endian 12-bit ADC (raw 0–4095), digital levels, PWM duty (0–100%), servo angle (0–180 degrees) and RGB888 preset bytes. A separate Enter applies the chosen mode or output, only inside the mock. Invalid mode operations and missing replies do not apply an output. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_EXT.IO2) · [V3 protocol](https://github.com/m5stack/M5Unit-EXTIO2/blob/fcf67c4b16e9b27f9f57ec5ec01ec01efd8e7fec/docs/V3/EXTIO2_V3_Protocol.pdf) · [Driver](https://github.com/m5stack/M5Unit-EXTIO2/blob/fcf67c4b16e9b27f9f57ec5ec01ec01efd8e7fec/src/M5_EXTIO2.cpp) |
| Unit FlashLight **U152**, AW3641EDNR | The board's S1 selects Flash or Torch, and EN is a digital control on the GPIO interface. Both are simulated. Torch stays on until explicit off. Flash at the typical 220 ms timeout steps down to a reduced preview while simulated EN stays high. The graphic does not represent measured intensity. | [Product, schematic and AW3641E datasheet](https://docs.m5stack.com/en/unit/Unit_FlashLight) · [M5Stack driver's mode and timeout notes](https://github.com/m5stack/M5Unit-FLASHLIGHT/blob/ba3d1978927ed804c70dce3b0848d7b3abbe9ba0/src/unit/unit_AW3641E.hpp) |
| Unit IR **U002** | Separate digital TX and demodulated RX signals, with 940 nm emitter and 38 kHz receiver. TX previews a synthetic envelope. RX injects a fixture into a generic software decoder for standard 8-bit NEC, checking timing, length and inverse bytes. The view shows an 18 ms envelope excerpt and decoded bytes or rejection status. It retains one capture of at most 67 intervals. Clear drops it, Reset restores defaults. | [Product and schematic](https://docs.m5stack.com/en/unit/Unit_IR) · [M5Stack Unit IR driver](https://github.com/m5stack/M5Unit-INFRARED) · [NEC timing and format reference](https://github.com/Arduino-IRremote/Arduino-IRremote/blob/master/src/ir_NEC.hpp) |
| Cap LoRa-1262 **U214** | SX1262 radio on SPI, and ATGM336H-6N GNSS module with AT6668 on UART. A high-level fixture exposes LoRa bandwidth 125/250/500 kHz and SF7–12, simulated TX/RX, counters, RX timeout/error, and one synthetic packet with RSSI/SNR. A separate GNSS fixture displays no fix or fixed synthetic coordinates and satellite count. The one-shot software delays are not RF airtime or GNSS acquisition times. | [Product and schematic](https://docs.m5stack.com/en/cap/Cap_LoRa-1262) · [SX1262 datasheet and specs](https://www.semtech.com/products/wireless-rf/lora-connect/sx1262) · [M5Stack radio and GNSS example](https://docs.m5stack.com/en/arduino/projects/cap/cap_lora868) · [ATGM336H-6N datasheet](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/products/unit/Unit-GPS%20v1.1/ATGM336H-6N.pdf) |

PaHub and EXT.IO2 are byte-level protocol mocks. The other three are signal or
behavior fixtures, not wire drivers. There is no live transport, downstream
scan, power control, electrical verification or output activation. The EXT.IO2
view does not convert ADC codes to volts, set PWM frequency or implement the
alternate servo pulse-width register. FlashLight exposes no intensity or
pulse-register settings. IR has no device commands, repeat frames, extended
NEC decoding or carrier generation. LoRa does not implement SPI or NMEA,
look up host location, choose a carrier frequency or establish any regional
compliance or actual link budgets.

## Saved plans

The existing Session Builder setting row stores a PaHub mask, a uniform
EXT.IO2 mode plan (not a per-channel editor), a FlashLight mode plan, or a
LoRa bandwidth plan. IR has no saved setting. These are offline values in
configuration version 1. [Start mock session](SESSION-RUNTIME.md#saved-settings-at-start)
initializes the corresponding simulated controls. A mask cannot affect
availability. Outputs remain unset, FlashLight stays off and the radio stays
idle. Standalone diagnostics always use their own defaults.
[Record format and opaque payload preservation](LAB-SESSIONS.md#expansion-plans-zml-07cd)

## Cardputer Zero owner acceptance

On 2026-12-10 the owner reported **10/10 HUMAN QA PASS** on the physical
Cardputer Zero mock GUI using candidate `55d9c19fa94b7fc845433f9cebe1a5d5f8b59d72`.
The ARM64 Release binary was 387,192 bytes with SHA-256
`f0aac33986c7fb89d7a470f68f8dde9dba2331e96c44c6398b2c93cc5e56e312`.

| Mock-GUI check | Owner result |
| --- | --- |
| MOCK lifecycle | PASS |
| PaHub v2.1 | PASS |
| EXT.IO2 outputs | PASS |
| EXT.IO2 ADC | PASS |
| FlashLight | PASS |
| Infrared | PASS |
| LoRa-1262 radio | PASS |
| LoRa-1262 GNSS | PASS |
| Lab Sessions configuration | PASS |
| UI and readability | PASS |

Separately, **APPLaunch restoration, LCD and keyboard passed**. No defects
or additional UX requests were reported. Previous owner acceptance records
remain valid for their tested candidates and scopes.

All twelve original catalog modules now have functional mocks with accepted
mock-GUI workflows. The results verify only tested software and GUI behavior,
not physical peripheral support, electrical compatibility or output activation.
All twelve modules remain **Experimental (mock only)**.
[Candidate and handoff record](BUILD.md#zml-07cd-owner-acceptance)

## Combined owner checklist

Use a disposable XDG profile. On Cardputer Zero use the authorized owner-only
mock-GUI procedure with all external modules disconnected and no Cap attached.
This is the checklist used for the acceptance above. For future authorized
checks, record PASS, FAIL or NOT OBSERVED. Reuse earlier accepted evidence
for unchanged behavior rather than repeating prior checklists.

1. Open a new module detail, confirm live access is **BLOCKED** and enter its
   **MOCK** explicitly. Change a value, leave and reopen to check fresh state.
2. In **PaHub**, toggle two channels and verify both bits. Simulate a link
   fault, confirm writes do not apply, recover, then use All channels off.
3. In **EXT.IO2**, apply a digital output or PWM on one channel and check
   that a different channel still has its own mode and state. Try applying an
   output while in Input mode.
4. In **EXT.IO2**, apply ADC mode and change its raw fixture. Simulate a link
   fault and check that the reading disappears and recovers.
5. In **FlashLight**, turn Torch on and off, then select Flash and request on.
   Check the preview dims while simulated EN stays high, then turn it off.
6. In **Infrared**, preview TX, then inject valid and malformed RX fixtures.
   Check distinct statuses and clear the capture.
7. In **Cap LoRa-1262**, complete a synthetic TX and RX, then select Timeout and
   RX error fixtures. Check counters, RSSI/SNR only after valid RX, and no
   stale metrics after errors.
8. In **Cap LoRa-1262**, switch the GNSS fixture between no fix and fix. Check
   that coordinates and satellite count appear only for the synthetic fix.
9. In a disposable session, save two PaHub instances with different mask plans
   and a mode or bandwidth plan. Reopen to check persistence, then check a
   standalone mock opens without applying those plans.
10. Check readability, focus and clipping on the target display in an alternate
    skin or mode. On exit check APPLaunch restoration, LCD and keyboard.

The completed mock-GUI acceptance verifies the tested software and GUI only,
never live peripheral access or module compatibility.

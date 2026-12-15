# Session Runtime (ZML-06D and ZML-06E)

**Experimental (mock only).** Active peripheral access remains **BLOCKED**.
All twelve catalog mocks run entirely in memory.

## Start a run

1. In **Lab Sessions**, choose a saved template and **Open session**.
2. In [Explorer](SESSION-EXPLORER.md), choose a scenario. Inspect individual
   observations, planned routes and saved settings as needed.
3. Open **Readiness**. Resolve any unavailable Required instances. Use
   **Continue anyway** to acknowledge unavailable Optional instances or
   **Continue** when all instances are available.
4. Review the counts and press Enter on **Start mock session**. The summary
   requires a scenario and at least one usable mock. Changing observations
   requires another visit to Readiness.

A Present observation needs a supported path through available ancestors.
Dual Button, RGB, FlashLight and Infrared have no supported route in Builder.
For each of those four types with an **Unassigned** plan, open Inspect, press
Enter, select **Local mock** with Z/C and confirm. This explicitly makes that
instance available for simulation only. The unassigned plan still counts as
a plan warning. Applying a preset replaces these custom observations.
Legacy routes and unknown types stay unavailable.

## Work with instances

The workspace shows the session name, available and total counts, planned
routes, roles and mock status. F/X selects a row, Z/C changes pages, and
Enter opens the selected available instance. Numbering follows saved order
within each module type, even when the topology lists parents first.
Unavailable Optional rows show a reason and cannot open. Esc or Backspace
from a module restores the workspace selection.

- Each ENV-II opens idle on its saved Temperature, Humidity or Pressure
  graph. Unrecognized configuration falls back to the initial Temperature
  view. Enter starts, pauses or resumes sampling. Z/C changes only this
  instance's graph. Sampling continues in other views, including the stop
  prompt. The five-minute history window still ages during pause.
- [Unit mock controls](MODULE-MOCKS.md) and [expansion mock controls](MODULE-MOCKS-07CD.md)
  work as in the catalog. Each instance keeps its controls, drafts, simulated
  outputs and counters. Held time, FlashLight step-down and simulated LoRa
  exchanges continue across views.

## Saved settings at Start

**Start mock session** initializes each effectively Present instance once per
run using its saved index and stable ID. Editing, loading, Inspect, scenarios
and Continue leave the plans inactive.
Unavailable instances have no model. A Local mock uses its own saved plan.

| Mock | Initial state |
| --- | --- |
| ENV-II | Saved graph, idle with empty history |
| Joystick2, Scroll, Step16 | Saved preset and indicator color with normal input, brightness and display defaults |
| ByteButton | All nine LEDs start with the same preset and can be edited independently |
| RGB | All three drafts start with the saved color. Each simulated output stays off until **Apply LED** for that pixel |
| PaHub v2.1 | Saved six-bit mask. Even zero leaves routes and availability unchanged |
| EXT.IO2 | All eight channels start with the saved mode and matching draft mode. Inputs retain defaults and applied outputs are unset. Further changes are per channel |
| FlashLight | Torch or Flash selected, light off with no request or timer |
| LoRa-1262 | Selected bandwidth, idle with zero counters and no packet, pending event or GNSS fix |
| Dual Button, Infrared | Standard defaults |

[Version 1 settings](LAB-SESSIONS.md#env-ii-configuration) never start polling
or an exchange. Unsupported payloads and versions use normal mock defaults
and keep their original bytes. Standalone diagnostics ignore session settings.
Reopening a module, changing pages and cancelling Stop retain edits. Module
resets apply only to that instance. A new Start restores the saved plan.

## Stop and discard

Press Esc or Backspace in the workspace or select **Stop session** above
the first row. **Cancel** is selected by default. Esc also cancels the prompt.
Confirm **Stop session** to discard all models, histories and pending work.
Explorer returns to the topology with the same observations. Starting again
creates fresh instances. Exiting the application also releases the run.

## State and timing

SessionView keeps the loaded version 1 record immutable until teardown.
The runtime snapshots the evaluated nodes in topology order. Each slot
retains the stable instance ID and saved index, including unavailable rows.
A single allocation holds up to 16 fixed slots. Each available slot owns a
UnitMock or an ENV-II view with its own transport and non-copyable session
constructed in place. The transport outlives the session. ENV-II retains at
most 300 samples per instance. The runtime has no storage writer or worker
thread. Unknown types, opaque payloads and unsupported versions stay in the
original record.

The event loop waits for the earliest pending mock deadline. A tick advances
each due instance at most once and requests a redraw for visible changes.
Hidden Dual Button views derive elapsed hold time on return. After teardown
only Explorer's own visible Missing animation can request a wakeup.

## ZML-06E owner acceptance

On 2026-12-16, the owner reported **7/7 HUMAN PASS** for the
[session configuration checks](qa/SESSION-CONFIGURATION-OWNER-QA.md#seven-owner-checks)
on a physical Cardputer Zero. The owner tested the [native ARM64 Release](BUILD.md#zml-06e-session-configuration)
from `9364f25ef4bac2735959e647de2dae62afd7e97e`.

The owner confirmed that Start loaded the saved settings independently for
each instance. Runtime edits stayed isolated, restart restored the saved
settings and standalone mocks retained their defaults. APPLaunch restoration
and isolated staging cleanup passed. The fixture SHA-256 was unchanged after QA.

The owner reported no application defects or additional UX requests.
Acceptance covers the tested mock GUI only. ZML-06E remains **Experimental
(mock only)**. Active peripheral access remains **BLOCKED**.

## Cardputer Zero owner acceptance

On 2026-12-14, the owner reported **8/8 HUMAN PASS** on the Session Runtime
checklist using the mock GUI on a physical Cardputer Zero. The owner tested
the native ARM64 Release from `e6a7248fe04f2ca898403f384b7b1df51f662ccc`
(453720 bytes, SHA-256
`b658ea135336064b345d187bf76edeac41623a785b097aa4533ee3434b8fc7c9`).

| Owner check | Result |
| --- | --- |
| APPLaunch restoration | PASS |
| LCD and built-in keyboard operation | PASS |
| Isolated staging cleanup | PASS |

The owner reported no defects or additional UX requests. Acceptance covers
the tested mock-GUI workflows only.

## Owner checklist

The following checklist records the ZML-06D scope.

Use the [isolated owner bundle](qa/SESSION-RUNTIME-OWNER-QA.md) with the
synthetic **Explorer QA bench** and external units and Caps disconnected.

1. Choose **Required missing** and confirm Readiness blocks continuation.
2. Choose **Optional missing**, acknowledge the gap, and verify that the
   summary waits for explicit Start. Check that the missing ENV-II stays
   visible and cannot open. Stop and confirm the same observation in Explorer.
3. Choose **All present** and start a fresh run. Check the name, MOCK label,
   6/6 count, both pages, roles and routes.
4. Open ENV-II #1 on Humidity, start sampling and change its graph. Open
   ENV-II #2 on Pressure and verify it starts idle with empty history.
5. Start #2, return to #1 and pause it. Verify #2 continues sampling while
   you browse. Check Esc and Backspace preserve selection and graph choices.
6. Toggle a simulated PaHub channel. Verify the other hub's mask and the
   availability count. Start a mock LoRa exchange and leave its screen.
   Reopen it and check completion and counters.
7. Open Stop, accept the default Cancel and check retained readings and
   controls. Confirm Stop from the toolbar, restart and verify fresh state.
8. Stop, reopen the saved setup and check the original graphs and plans.
   Exit from Home with **6**, verify APPLaunch, LCD and built-in keyboard,
   then complete staging cleanup.

[Native ARM64 candidate and measurements](BUILD.md#zml-06d-session-runtime)

# Session Explorer (ZML-06C)

In **Lab Sessions**, select a saved template and choose **Open session**.
This opens a read-only view of the current saved setup. **Edit setup** in
the same details menu is still where you change and save requirements,
routes or module settings.

## Read the topology

The Cardputer Zero host sits above the planned routes. The graph shows
Grove, EXT (unverified), and PaHub v2.1 child channels. Nested hubs appear
before their children. Unassigned instances have no line to the host.
Unsupported plans are labelled Legacy or Path warning. A continuation
arrow and the parent label identify a branch whose parent is on an earlier
page. **REQ** and **OPT** reflect the stored roles. Two instances of the
same type can have different roles, routes, settings and mock observations.

Use **F/X** to focus any of the instances or the two top actions. **Z/C**
moves between pages of three instances, up to 16 total. **Enter** on an
instance opens Inspect. It shows the saved route, channel, role and settings
where supported. Inspect uses the same readers as Edit setup for ENV-II
default graphs, LED presets, PaHub masks, EXT.IO2 mode, FlashLight mode
and LoRa bandwidth. Other payloads remain opaque. An unknown module type
is labelled and kept, but cannot be simulated as a known instance.

## Run a mock scenario

A fresh Explorer has Unknown observations. Run a scenario explicitly from
the top-left action to simulate availability. **All present** sets observations
for known instances. **Optional missing** and **Required missing** mark the
first matching known instance in saved order as Missing. **Hub unavailable**
sets the first PaHub with a supported child route to Unreachable. The rest
of the known observations start Present in each preset. Inapplicable presets
do not modify observations. **Custom observations** keeps existing values.
In Inspect, press Enter to edit one known instance's mock observation,
**Z/C** to choose, and Enter to confirm or Esc/Backspace to cancel.

Observation is the simulated input. Effective availability also considers
the planned path and its ancestors. A Present child behind an unavailable
hub is Unreachable, not Missing. When the hub recovers, the child's own
observation takes effect again. An Unknown hub cannot prove reachability.
An ordinary Present observation cannot make an unassigned or unsupported
plan available. For unassigned Dual Button, RGB, FlashLight and Infrared,
Inspect offers an explicit [Local mock observation](SESSION-RUNTIME.md#start-a-run).
The topology marks Missing and Unreachable
with dashed lines where a route is assigned. A visible Missing icon pulses
slowly while its status text stays fixed.

Open **Readiness** for counts of all instances, available instances,
unavailable Required and Optional instances, Unknown observations and plan
warnings. An empty setup, a setup with no scenario, or an unavailable
Required instance cannot proceed. An unavailable Optional instance offers
**Continue anyway** once all Required instances are available. Continue
opens the summary. With at least one usable instance, press Enter on
**Start mock session** to open the [temporary workspace](SESSION-RUNTIME.md).
Only Start initializes [saved settings](SESSION-RUNTIME.md#saved-settings-at-start).
Inspect, scenario changes and Continue leave the plans inactive. Simulated
PaHub masks have no effect on availability. The simulation never detects
hardware, validates wiring or opens drivers.

Use **Esc** or **Backspace** to return. Leaving the topology discards the
simulation and stops animation. Reopening reloads the template fresh from
storage. The version 1 file, unsupported configuration payloads and
stored Required/Optional roles are unchanged by every Explorer action.
[Lab Sessions controls and persistence](LAB-SESSIONS.md)

## Combined owner checklist

Use the [owner QA bundle and staging guide](qa/SESSION-EXPLORER-OWNER-QA.md)
for the owner-operated supervisor and private staging profile with external
units and Caps disconnected. Use the supplied synthetic template or create
a disposable one with a Required PaHub on Grove, two ENV-II instances on different channels
(one Required and one Optional, with different saved graphs) and enough
instances for at least two pages. For additional coverage, place the
Required ENV-II behind a nested PaHub. Keep unassigned instances Optional
so they do not obscure the Required checks.

1. Choose **Open session** from saved session details. Verify Unknown
   before running a scenario and that Edit setup is still available.
2. Run **All present**. Verify the host, Grove branch, PaHub channel
   labels and roles. Assigned, supported instances should show Present.
3. Run **Optional missing** with an Optional routed instance as the first
   Optional in saved order. Check the dashed link, then open Readiness
   and use **Continue anyway** to open the summary.
4. Run **Required missing**. Confirm that Readiness shows the Required
   gap and does not offer Continue.
5. Run **Hub unavailable**. Inspect a Present child behind it and verify
   effective Unreachable, including a nested child if present. Set the
   hub observation back to Present and check that descendants recover.
6. In Inspect, change the observation for one of the identical ENV-II
   instances. Verify that only that instance's observation changes.
7. Use **Z/C** and **F/X** to reach instances on later pages. Verify that
   path or unassigned labels remain clear and each instance can be opened.
8. Inspect the saved default graphs. Back out and reopen to verify fresh
   Unknown observations and unchanged saved requirements, routes and settings.
9. On the LCD, check focus, status and route readability. A visible
   Missing icon should pulse subtly about once a second with fixed
   status text, and stop pulsing when you leave the topology.
10. Verify Esc/Backspace navigation back to Home. Exit with **6**, then
    confirm APPLaunch is restored and both its LCD and keyboard work.

## Cardputer Zero owner acceptance

On 2026-12-14, the owner reported **10/10 PASS** on the combined checklist
for the Cardputer Zero mock GUI. The tested commit was
`cdff1849978ea2aa3920702d28b732d2be7d9251`. The original ARM64 Release
cross-build was 455992 bytes with SHA-256
`4a440f0ee42382583e343f65d263db8289817f7385d858c109529ce0a4d9e185`.

The owner used the synthetic **Explorer QA bench** in isolated tmpfs with
all external units and Caps disconnected. APPLaunch was restored, the owner
confirmed that its LCD and built-in keyboard worked, and staging cleanup
was completed. No live peripheral verification was performed.
[Build acceptance record](BUILD.md#zml-06c-owner-acceptance) ·
[Owner-operated APPLaunch handoff](BUILD.md#owner-operated-applaunch-handoff)

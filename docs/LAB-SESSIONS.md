# Lab Sessions

Lab Sessions manages named, reusable session templates. Open **Lab Sessions** on
Home with **2**, or select it just below Modules. Use **F/X** to move,
**Enter** to open and **Esc** or **Backspace** to go back outside text entry.
Home shortcuts 1–6 follow the
visual order: Modules, Lab Sessions, Bus Diagnostics, Settings, About, Exit.
The graphical workflows share all six ZML appearance combinations.
The project owner accepted the Lab Sessions Foundation on the tested Cardputer
Zero configuration. [Acceptance and runtime baseline](BUILD.md#zml-06a-owner-acceptance)

## Create and edit

Select **New session**, enter a name and confirm with Enter. A new template
starts empty. The details screen shows the instance count. **Open session**
opens the read-only [Session Explorer](SESSION-EXPLORER.md), and **Edit setup**
opens the Builder. The Explorer readiness summary offers an explicit
[Start mock session](SESSION-RUNTIME.md) action for eligible setups.

- **Rename** updates the name without changing the saved identity. Confirming
  an unchanged name does not rewrite it.
- **Duplicate** opens a confirmable name editor with a suggested name ending in
  ` copy`. A successful copy gets a new session ID and new instance IDs.
  Per-instance settings and roles are preserved. References to a parent within
  the source session are remapped to the new instance IDs.
- **Delete** defaults to **Cancel**. Use **X** to select **Delete saved
  session**, then Enter to remove only that record.
- **Esc** cancels an unpublished name edit. Drafts are held in memory. An invalid
  name, a conflicting saved name or a failed write leaves the draft visible.
  After correcting the input or storage problem, press Enter to retry.

Names are 1–32 ASCII characters. Use letters, digits, interior spaces, hyphen
and underscore. Leading and trailing spaces are refused. Names of readable
records are compared exactly and case-sensitively. IDs, not names, determine
filenames. If an unreadable record hides a name, it is still protected from
overwrite by its filename. Home shortcuts and letter navigation are disabled
while editing. Backspace removes the last character. Enter confirms, Esc cancels.

SDL uses layout-aware text input. On Cardputer Zero, ZML consumes evdev
events after the vendor driver has selected the keyboard layer. As in
APPLaunch, ZML first looks up character overrides in the installed
`/usr/share/keymaps/tca8418_keypad_m5stack_keymap.map` and uses libxkbcommon
with evdev/us for other keys. There is no ZML modifier layer or punctuation
shortcut. If the vendor map is missing, unreadable or invalid, ZML reports
the error on stderr and disables text insertion while retaining navigation.
ZML does not write the keymap or change the driver or overlay.

The owner reported kernel `6.18.39+rpt-rpi-v8` and an installed map with
SHA-256 `ac70eb97e9324a17c60d238f76ff90a3efb154f6bb026650ba78ced0c5b9896c`.
The map gives code 70 as `_`, 71 as `-` and 74 as `[`. Discovery captured
Sym (383), Fn (389), Shift (42), Fn+Z (105, Left), and symbol events 74, 71 and
70. The symbol-event ordering was ambiguous and that discovery run did not
fully verify translated Shift behavior. The later ZML-06AH owner acceptance
verified native Shift behavior and punctuation within its tested scope.

MED-02 is **Closed / Human Verified** on the accepted ZML-06A.3 candidate.
Session name validation rejects native `[` and other unsupported characters
without replacing them. Arrow events, including Fn-layer arrows, do not insert
text.
[SDL text input](https://wiki.libsdl.org/SDL2/SDL_TextInputEvent)
[Vendor Cardputer Zero v5 keymap](https://github.com/m5stack/m5stack-linux-dtoverlays/blob/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/CardputerZero/cardputerzero-v5-overlay.dts)
[Vendor userspace symbol map](https://raw.githubusercontent.com/m5stack/m5stack-linux-dtoverlays/a3fd3e83c0247e16e194e7e40f7fc1f5be933dd4/modules/tca8418-1.0/tca8418_keypad_m5stack_keymap.map)
[APPLaunch evdev and XKB implementation](https://github.com/CardputerZero/launcher/blob/d59f15918c473bc61de13b4960d69ce0e7514899/ext_components/cp0_lvgl/src/cp0/cp0_lvgl_keyboard.c)

## Edit setup (ZML-06B)

Open a saved template and choose **Edit setup**. The builder shows its name,
instance count and **Unsaved changes** when the draft differs from the saved
setup. Use **F/X** to move through **Add module**, the scrollable instance
list and **Save session**. Enter opens the catalog picker, edits the focused
instance or saves the setup. The picker offers all 12 catalog entries. New
instances start **Required** and **Unassigned**. Copies of the same type can
have different roles, routes and settings. Short labels such as **ENV-II #2**
are display ordinals and can change after removal. The stored IDs do not change.

In the instance editor, use **F/X** to choose a field and **Z/C** to change
its value. Choose **Remove module** with Enter and confirm explicitly.
Removing a parent reassigns its direct children to **Unassigned** after
confirmation. It does not remove children or rewrite their settings.
Cancel is the default. Esc or Backspace backs out of the module editor or
picker to the draft.
Leaving a modified draft prompts for **Keep editing** or **Discard changes**.
Only **Save session** publishes the setup. There is no autosave.

### Planned routes

Routes are offline plans, not proof of electrical compatibility, detected
connections or permission to connect anything.

| Choice | Offered for |
| --- | --- |
| **Unassigned** | Every instance. Use this when the interface is not established. |
| **Grove** or **PaHub v2.1 CH0–CH5** | Units with documented Grove I²C interfaces: ENV-II, Joystick2, Scroll, Step16, ByteButton, PaHub v2.1 and EXT.IO2. The parent must be an eligible PaHub instance in the same template. |
| **EXT (unverified)** | Cap LoRa-1262 as a Cap-interface planning placeholder. Pinout and electrical compatibility on Cardputer Zero are not verified. |

PaHub options exclude the current instance and its descendants. Unit RGB U003
uses the SK6812 LED signal, not I²C, so it is not offered as a PaHub child.
Other unsupported interfaces stay Unassigned. Existing structurally valid v1
routes outside these choices remain intact and appear as legacy plans until
explicitly changed. The builder does not check I²C addresses, channel
occupancy, power or the feasibility of a physical topology.
[Cardputer Zero interfaces](https://docs.m5stack.com/en/CardputerZero)
[PaHub v2.1](https://docs.m5stack.com/en/unit/Unit_PaHub_v2.1?id=datasheets)
[PaHub channel labels](https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/static/pdf/static/en/unit/Unit-PaHub%20v2.1.pdf)
[Unit RGB pin map](https://docs.m5stack.com/en/unit/Unit_RGB#pinmap)
[Cap LoRa-1262](https://docs.m5stack.com/en/cap/Cap_LoRa-1262)

The Grove I²C choices are based on the units' documented interfaces.
[ENV-II](https://docs.m5stack.com/en/unit/Unit_ENV-II)
[Joystick2](https://docs.m5stack.com/en/unit/Unit_Joystick2)
[Scroll](https://docs.m5stack.com/en/unit/Unit_Scroll)
[Step16](https://docs.m5stack.com/en/unit/Unit_Step16)
[ByteButton](https://docs.m5stack.com/en/unit/Unit_ByteButton)
[EXT.IO2](https://docs.m5stack.com/en/unit/Unit_EXT.IO2)

### ENV-II configuration

**Default graph** stores the initial `EnvMetric` for each runtime ENV-II:
Temperature, Humidity or Pressure. In ENV-II configuration version 1,
Temperature uses the empty payload; Humidity and Pressure use the ASCII
payloads `graph=humidity` and `graph=pressure`, encoded as hex in the record.
The standalone ENV-II mock starts on Temperature. The record preserves
unknown module types, unsupported configuration versions and unrecognized
payloads.

### Output preset plans (ZML-07AB)

Joystick2, Scroll, Step16, ByteButton and RGB expose **LED preset plan** in
the same editor slot as ENV-II's **Default graph**. Each instance has one
independent color plan. Empty configuration version 1 means Off. The other
ASCII payloads are `led=red`, `led=green`, `led=blue`, `led=white` and
`led=amber`. Readers also accept `led=off` as Off. Unrecognized payloads,
module types and configuration versions remain opaque and are not overwritten.
At **Start mock session**, the preset initializes indicators and ByteButton
LEDs. RGB uses the preset for drafts only. Standalone defaults stay unchanged.
[Module mock scope and owner checklist](MODULE-MOCKS.md)

### Expansion plans (ZML-07CD)

The builder stores one version 1 plan per independently saved instance.
`mask=hh` for PaHub uses two lowercase hex digits `00`–`3f` for CH0–CH5.
`io=` takes `input`, `output`, `adc`, `servo`, `rgb` or `pwm` as a uniform
EXT.IO2 mode plan. `light=` takes `torch` or `flash`. `bw=` takes `125`,
`250` or `500` in kHz for Cap LoRa-1262. An empty payload means zero mask
for PaHub and no plan for the other three types. Unknown versions and
unsupported payloads remain opaque. Only [Start mock session](SESSION-RUNTIME.md#saved-settings-at-start)
uses these settings to initialize available instances. Standalone mocks
ignore them. No physical outputs or routes change.
[Expansion mock scope and checklist](MODULE-MOCKS-07CD.md)

## Version 1 record

The file is `<session-id>.zml`. Session and instance IDs are randomly
generated 128-bit identifiers serialized as 32 lowercase hexadecimal
characters. Module type IDs, such as `m5stack.env-ii` and
`m5stack.pahub-2-1`, are explicit stable strings independent of catalog
order, display name and driver status. Multiple instances may reference the
same type. An instance has its own ID, a required/optional flag, a planned
route and a versioned configuration payload. Only the documented ENV-II graph,
LED preset and expansion plan payloads are editable. Other payloads are
opaque to the builder. None is applied to a driver.

The LF-delimited file contains the exact header `ZML-SESSION 1`, session ID,
name and decimal instance count on separate lines, then one space-delimited
line per instance and a final `END` line:

```text
<instance-id> <module-type-id> <required|optional> <route> <parent-id|-> <channel|-> <config-version> <hex-data|->
```

The planned route is `unspecified`, `grove`, `ext` or `parent`. Only a
parent route can contain a channel (0–255). Its parent must be an instance in the
same record. Self-references and cycles are invalid. A module type token
starts with a lowercase ASCII letter or digit and uses only lowercase ASCII
letters, digits, hyphens and dots, up to 40 characters. A config version is
a positive 32-bit integer. Payload bytes are lowercase hex or `-` when
empty. Recognizable records preserve opaque module types and configuration
versions for future editors. An unsupported **file** version is not migrated.

The limits are 32 session files (including unreadable files with valid record
filenames), 16 instances per record, 256 payload bytes per instance, 16 KiB
per record and at most 256 directory entries examined per load or save.
Incomplete lists are marked as partial. Invalid, oversized, unreadable and
unsupported records are left in place and are not listed as usable. A limited
inventory cannot authorize a create or update.

## Location and failure behavior

Session data is separate from unchanged appearance preferences. It lives under
`$XDG_DATA_HOME/zero-module-lab/sessions/` or
`$HOME/.local/share/zero-module-lab/sessions/`. Empty or relative
`XDG_DATA_HOME` falls back to an absolute HOME. With no valid base, storage
is unavailable. [XDG Base Directory Specification](https://specifications.freedesktop.org/basedir/latest/)

The application reads on entry, when opening the Explorer and after confirmed changes. It creates storage
only for a confirmed create or duplicate. It requires a private,
effective-user-owned session directory. Each newly created directory must
have permission bits 0700. If a restrictive umask prevents opening it or
removes owner permissions, the first save fails with a storage-unavailable
error before publishing a record. This may leave an empty directory for the
owner to inspect. ZML does not change directory permissions or the process
umask. In existing usable storage, a restrictive umask does not remove owner
access from a new record. ZML sets and verifies mode 0600 on the temporary
file descriptor before publication, without changing permissions of existing
records. It walks directory components without symlinks, rejects
traversal components and only reads private, single-link regular records. A
Linux `O_PATH` descriptor pins each candidate for inspection before the
verified inode is reopened through `/proc/self/fd` for reading. A missing
procfs or unsupported filesystem is an error, with no unsafe fallback.
Advisory directory locks coordinate ZML processes. Setup updates and renames
check the original record under the lock and compare the entire validated
record for unchanged saves. They reject stale edits without overwriting the
newer record or clearing the draft. Changing only a route or settings still
saves. An unchanged record is not rewritten. Delete also rechecks the
original, and create uses atomic no-replace publication. Do not edit the
same files concurrently with tools that ignore these locks.

A confirmed save writes and syncs a private temporary file in the same
directory before atomic publication, then syncs the directory. An error
before publication leaves the previous record intact. A failed directory
sync **after** publication reports an applied change with unconfirmed
durability, rather than a successful save or a rollback. Enter retries only
the sync, and Esc reloads the visible state. Confirmed deletion also syncs
the directory after unlinking. An abrupt stop before publication can leave
an ignored temporary file. Durability depends on the local filesystem and
storage honoring these operations. There are no periodic writes, autosaves,
migrations or background services.

The ZML-06A.1 correction closes MED-01. Regression tests cover umasks 0022,
0077 and owner-bit masks,
including reopen as an ordinary user. Test-only linker wrappers exercise
permission setup and verification failure, temporary file sync failure,
directory sync failure after publication or deletion, and sync-only retry.
They verify the reported state and on-disk effects, not crash or power-loss
behavior on physical storage. Explicit loads and saves are synchronous.
Slow filesystem operations, including `fsync`, can temporarily delay the UI.

## Safety and owner acceptance

Saved plans are configuration only. No presence, connection health,
measurements, handles or hardware authorization is persisted. The session
screens run software mocks only and never start a physical driver. Active
peripheral access stays blocked. Bus Diagnostics remains metadata only and
ENV-II remains Experimental (mock only).
[Hardware safety requirements](HARDWARE_SAFETY.md)

ZML-06AH passed **49/49** in physical owner QA on ZML-06A.3 on 2026-12-06.
The tested workflows included Home navigation, native text input, session
management, appearance, regression checks and application exit. The private
tmpfs storage tests verified reopening after restart, error reporting for an
unavailable path, retention of the unsaved draft and preservation of the
original isolated library after leaving the failure mode.
[Physical acceptance record](BUILD.md#zml-06ah-cardputer-zero-owner-acceptance)

The storage tests do not verify SD-card persistence or power-loss durability.
Acceptance does not verify live external module detection, electrical
compatibility, session execution or active peripheral communication.

For future authorized acceptance, isolate `XDG_DATA_HOME` and appearance
preferences independently. Use the existing owner-operated APPLaunch handoff
on Cardputer Zero with external modules disconnected. Choose checks for the
affected workflows rather than repeating the completed checklist.
[APPLaunch handoff](BUILD.md#owner-operated-applaunch-handoff)
[Risk-based validation](../AGENTS.md#risk-based-validation)

## ZML-06B owner QA

The owner reported **ZML-06BH PASS (8/8)** on candidate
`6f17f819a79e6058b93811649f0a16350a003db3`. The checklist used an isolated
profile on Cardputer Zero with external modules disconnected. It covered the
builder, not active peripheral access or session execution.

1. Open a saved template, add modules from the picker and confirm removing
   an ordinary instance. Check the count.
2. Add two ENV-II instances and confirm their short labels distinguish them.
3. Plan Grove for a PaHub and assign the sensors to two channels. Check the
   CH0–CH5 range and that RGB is not offered as a PaHub child.
4. Make one sensor Optional and verify the other remains Required.
5. Set distinct default graphs for the two ENV-II instances.
6. Cancel parent removal once, then confirm it. The parent disappears and
   the dependent instances remain Unassigned with settings intact.
7. Save without renaming and reopen to verify the setup. Modify it again and
   discard to confirm only the saved state reopens.
8. Check readability, focus and F/X/Z/C, Enter and Esc on the new screens.
   As a smoke check, confirm Rename still opens the native name editor.

## ZML-06B.1 owner QA

On 2026-12-10 the owner reported **PASS (3/3)** for the targeted Backspace
regression on Cardputer Zero using the integrated ZML-07AB candidate
`1d382c75227a2e15748bd97f9c8a089eeda53af7`. The ZML-06BH **8/8** result
continues to cover the previously tested builder behavior.

1. **PASS** — Backspace went back like Esc without repeated navigation while held.
2. **PASS** — Backspace deleted characters in the name editor without leaving it.
3. **PASS** — Backspace respected the confirmation for unsaved setup changes.

The physical result applies to the integrated candidate, not the standalone
ZML-06B.1 build. The relevant input and session behavior was unchanged in
source comparison. [Candidate and acceptance scope](BUILD.md#zml-06b-owner-acceptance)

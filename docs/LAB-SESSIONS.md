# Lab Sessions

ZML-06A manages named, reusable session templates. Open **Lab Sessions** on
Home with **2**, or select it just below Modules. Use **F/X** to move,
**Enter** to open and **Esc** to go back. Home shortcuts 1–6 follow the
visual order: Modules, Lab Sessions, Bus Diagnostics, Settings, About, Exit.
The graphical workflows share all six ZML appearance combinations.
The project owner accepted the Lab Sessions Foundation on the tested Cardputer
Zero configuration. [Acceptance and runtime baseline](BUILD.md#zml-06a-owner-acceptance)

## Create and edit

Select **New session**, enter a name and confirm with Enter. This version
creates empty templates. Empty details indicate that no modules are configured
and session execution is unavailable. An existing record with instances shows a
count. The foundation has no instance or topology editor.

- **Rename** updates the name without changing the saved identity. Confirming
  an unchanged name does not rewrite it.
- **Duplicate** opens a confirmable name editor with a suggested name ending in
  ` copy`. A successful copy gets a new session ID and new instance IDs.
  References to a parent within the source session are remapped to the copy.
- **Delete** defaults to **Cancel**. Use **X** to select **Delete saved
  session**, then Enter to remove only that record.
- **Esc** discards unpublished changes. Drafts are held in memory. An invalid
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

## Version 1 record

The file is `<session-id>.zml`. Session and instance IDs are randomly
generated 128-bit identifiers serialized as 32 lowercase hexadecimal
characters. Module type IDs, such as `m5stack.env-ii` and
`m5stack.pahub-2-1`, are explicit stable strings independent of catalog
order, display name and driver status. Multiple instances may reference the
same type. An instance has its own ID, a required/optional flag, a planned
route and a versioned opaque configuration. There are no driver-specific
parameters defined or applied in this phase.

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
inventory cannot authorize a create or rename.

## Location and failure behavior

Session data is separate from unchanged appearance preferences. It lives under
`$XDG_DATA_HOME/zero-module-lab/sessions/` or
`$HOME/.local/share/zero-module-lab/sessions/`. Empty or relative
`XDG_DATA_HOME` falls back to an absolute HOME. With no valid base, storage
is unavailable. [XDG Base Directory Specification](https://specifications.freedesktop.org/basedir/latest/)

The application reads on entry and after confirmed changes. It creates storage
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
Advisory directory locks coordinate ZML processes. Rename/delete recheck the
selected record before changing it, and create uses atomic no-replace
publication. Do not edit the same files concurrently with tools that ignore
these locks.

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
screens never start a driver, enable outputs or run an experiment. Active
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

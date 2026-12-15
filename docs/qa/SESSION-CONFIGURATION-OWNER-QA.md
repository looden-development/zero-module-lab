# ZML-06E — Session configuration owner QA

**Experimental (mock only). Active peripheral access BLOCKED.**

On 2026-12-16, the owner reported **7/7 HUMAN PASS** for the [seven checks](#seven-owner-checks)
on a physical Cardputer Zero using native ARM64 Release
`9364f25ef4bac2735959e647de2dae62afd7e97e`. APPLaunch restoration and
isolated staging cleanup passed. After QA the owner verified that the fixture
still matched the original SHA-256 shown below. The owner reported no
application defects or additional UX requests.
[Acceptance scope](../SESSION-RUNTIME.md#zml-06e-owner-acceptance)

Use only the isolated profile with all modules and Caps disconnected. For
separately authorized owner testing, unpack `zml-06e-owner-qa.zip` in a fresh
directory on the staging computer. At its root run
`sha256sum --check --strict SHA256SUMS`. Stop on any failure. Confirm
`CANDIDATE` and the executable and supervisor hashes against the
[build record](../BUILD.md#zml-06e-session-configuration).

## Cardputer Zero (owner-operated, mock GUI only)

Use the normal unprivileged APPLaunch user on the known single-user Cardputer
Zero setup with all external modules disconnected, no Cap attached and no other LCD or
keyboard consumers. Only Start initializes the simulated controls.
Do not install anything, change mounts, copy existing profiles or use active
peripheral access. [Owner-operated APPLaunch handoff](../BUILD.md#owner-operated-applaunch-handoff)

## Stage and launch

Run in desktop Bash at the bundle root. Replace the `TARGET` placeholder
with the existing SSH destination for the normal APPLaunch user.

```bash
TARGET='your-existing-cardputer-ssh-target'
RUN_DIR=$(ssh "$TARGET" '
    set -eu
    uid=$(id -u)
    [ "$uid" -ne 0 ] || exit 1
    for base in "/run/user/$uid" /dev/shm; do
        [ -d "$base" ] && [ -w "$base" ] || continue
        [ "$(findmnt -n -o FSTYPE -T "$base")" = tmpfs ] || continue
        options=$(findmnt -n -o OPTIONS -T "$base")
        case ",$options," in *,noexec,*) continue ;; esac
        case ",$options," in *,rw,*) ;; *) continue ;; esac
        umask 077
        exec mktemp -d "$base/zml-06e-qa.XXXXXXXX"
    done
    printf "%s\n" "No writable executable tmpfs available" >&2
    exit 1
') && scp arm64/zero-module-lab zml-06e-qa.sh "$TARGET:$RUN_DIR/" \
   && ssh "$TARGET" "bash '$RUN_DIR/zml-06e-qa.sh' verify" \
   && printf 'TARGET=%q\nRUN_DIR=%q\n' "$TARGET" "$RUN_DIR"
```

Expect `zero-module-lab: OK`. If staging fails, do not launch. In the
fresh staging directory only, preload the disposable **Session config QA**
fixture. Skip this step if relaunching with the same `RUN_DIR`.

```bash
ssh "$TARGET" "umask 077 && mkdir '$RUN_DIR/data' && mkdir -p '$RUN_DIR/data/zero-module-lab/sessions' && cat > '$RUN_DIR/data/zero-module-lab/sessions/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml'" \
    < fixtures/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml
```

Verify the staged file matches the supplied fixture. Expect
`7f5fda223d0376dec5a0a7ed1359951d89314bda5d878987084ccb5c99a469e1`.
Stop if it differs.

```bash
ssh "$TARGET" "sha256sum '$RUN_DIR/data/zero-module-lab/sessions/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml'"
```

Leave APPLaunch at Home. Run the following in the same terminal, then open
**Lab Sessions → Session config QA → Open session**. Keep the same
`RUN_DIR` for any relaunch so the isolated session library stays available.

```bash
ssh -tt "$TARGET" "exec bash '$RUN_DIR/zml-06e-qa.sh' launch"
```

The supervisor checks the size and digest again before handoff. It requires
APPLaunch to be active, owned by the current user and the only visible holder
of the LCD and built-in keyboard. It checks both nodes are unchanged and free
after stopping APPLaunch. `fuser` does not provide an exclusive device lease.
The launch prints `XDG_CONFIG_HOME=$RUN_DIR/config` and
`XDG_DATA_HOME=$RUN_DIR/data`. Use only the disposable templates in that profile.

## Seven owner checks

Record PASS, FAIL or NOT OBSERVED for each item.

1. Choose **All present**. Verify 7/9 and blocked Readiness. In Inspect,
   set RGB and FlashLight individually to **Local mock**. Verify 9/9,
   then choose **Readiness → Continue → Start mock session**.
2. Check PaHub **0x29**, Step16 #1 **Amber** and #2 **Blue**. Toggle a hub
   channel and change one Step16. Check the other Step16 and 9/9 stay unchanged.
3. Check ByteButton LEDs 0 and 8 are Green. Change one and confirm the other
   stays Green. Check all three RGB drafts are Red and applied pixels are off
   before **Apply LED**.
4. Check EXT.IO2 ADC on CH0 and CH7. Change CH0 and confirm CH7 stays ADC.
   Open ENV-II on Pressure with empty history and no sampling.
5. Check LoRa is idle at 500 kHz with zero counters and FlashLight shows
   Flash with light Off. No automatic action should occur.
6. Cancel Stop and check your edits. Confirm Stop and start again. Verify
   the saved values return. Stop, reopen the template and inspect the plans.
   Check standalone Step16 starts Off.
7. Exit from Home with **6**, verify APPLaunch, LCD and keyboard, then check
   the fixture digest again and clean up as described below.

## Exit and clean up

From ZML Home, press **6**. Wait for `APPLaunch restored (active, PID …)` and
confirm the launcher works on the LCD and built-in keyboard. Once the launch
has ended, repeat the staged SHA-256 check above and record the results.
Use the supervisor for cleanup.

```bash
ssh "$TARGET" "bash '$RUN_DIR/zml-06e-qa.sh' cleanup"
```

This removes only the private staging tree, including the candidate and both
isolated XDG profiles. It refuses cleanup while the staging lock exists, if a
nested mount is present or if APPLaunch restoration cannot be confirmed.

If the UI cannot exit, use this fallback from a second desktop Bash terminal
with the same `TARGET` and `RUN_DIR` assignments.

```bash
ssh "$TARGET" "bash '$RUN_DIR/zml-06e-qa.sh' interrupt"
```

This signals only the staged ZML process, so exit 143 in the launch terminal is
expected. Check APPLaunch restoration there before cleanup. If restoration is
not confirmed, exit 125 is reported or `CLEANUP FAILED` appears, stop and
inspect the service status.

```bash
ssh "$TARGET" 'systemctl --user status APPLaunch.service --no-pager'
```

If manual recovery is needed, follow the documented handoff procedure. Start
the existing service again only after confirming the candidate and monitor
have exited and both device nodes are free.

```bash
ssh "$TARGET" 'systemctl --user start APPLaunch.service'
```

Confirm APPLaunch works before retrying cleanup. Do not remove a stale lock or
signal another process to force the handoff.

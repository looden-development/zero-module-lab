# ZML-06D — Session Runtime owner QA

On 2026-12-14, the owner reported **8/8 HUMAN PASS** for the mock GUI on a
physical Cardputer Zero. Session Runtime remains **Experimental (mock only)**.
Active peripheral access remains **BLOCKED**.
[Owner acceptance record](../SESSION-RUNTIME.md#cardputer-zero-owner-acceptance)

Use the [eight checks](../SESSION-RUNTIME.md#owner-checklist)
with the synthetic Explorer QA bench. The portable ZIP contains the selected
native ARM64 Release, candidate-specific supervisor, fixture, documentation,
36 off-screen screenshots and a SHA-256 manifest. The supervisor checks
453720 bytes and SHA-256
`b658ea135336064b345d187bf76edeac41623a785b097aa4533ee3434b8fc7c9`.
[Build evidence](../BUILD.md#zml-06d-session-runtime)

## Rebuild on native ARM64

From the repository root on the matching Debian 13 ARM64 toolchain, use
Bash, Git, GCC 14.2, CMake, Make, libxkbcommon development files, xkb-data,
binutils, Python 3, zip and unzip as an unprivileged user. The packager pins
the reviewed ZML-06C supervisor, specializes its staging names and binary
checks, and runs the substitute tests before producing the archive. Tests
use stand-ins for the launcher, devices and GUI process.

```bash
(
    set -euo pipefail
    mkdir -p build
    zml_build=$(mktemp -d "$PWD/build/zml-06d.XXXXXXXX")
    mkdir "$zml_build/source"
    git archive e6a7248fe04f2ca898403f384b7b1df51f662ccc | tar -xf - -C "$zml_build/source"
    for profile in Debug Release; do
        directory="$zml_build/${profile,,}"
        cmake -S "$zml_build/source" -B "$directory" -DCMAKE_BUILD_TYPE="$profile"
        cmake --build "$directory" --parallel 4
        ctest --test-dir "$directory" --output-on-failure --no-tests=error
    done
    mkdir "$zml_build/arm64"
    install -m 700 "$zml_build/release/zero-module-lab" "$zml_build/arm64/"
    bash tools/qa/zml-06d/prepare-bundle.sh "$zml_build"
)
```

## Owner handoff

For separately authorized owner QA, unpack `zml-06d-owner-qa.zip` in a fresh
directory on the staging computer. From the unpacked root, run
`sha256sum --check --strict SHA256SUMS` before staging. Stop on any error.
Keep the candidate and supervisor together. A different build requires its
own reviewed artifact identity.

## Cardputer Zero (owner-operated, mock GUI only)

Use the normal unprivileged APPLaunch user on the known single-user Cardputer
Zero setup with all external modules disconnected, no Cap attached and no other LCD or
keyboard consumers. All Session Builder choices are offline plans only.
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
        exec mktemp -d "$base/zml-06d-qa.XXXXXXXX"
    done
    printf "%s\n" "No writable executable tmpfs available" >&2
    exit 1
') && scp arm64/zero-module-lab zml-06d-qa.sh "$TARGET:$RUN_DIR/" \
   && ssh "$TARGET" "bash '$RUN_DIR/zml-06d-qa.sh' verify" \
   && printf 'TARGET=%q\nRUN_DIR=%q\n' "$TARGET" "$RUN_DIR"
```

Expect `zero-module-lab: OK`. If staging fails, do not launch. In the
fresh staging directory only, preload the disposable **Explorer QA bench**
fixture. It includes a nested hub, two different ENV-II configurations and
enough instances to paginate. The following does not write to the normal
library. Skip this step if relaunching with the same `RUN_DIR`.

```bash
ssh "$TARGET" "umask 077 && mkdir '$RUN_DIR/data' && mkdir -p '$RUN_DIR/data/zero-module-lab/sessions' && cat > '$RUN_DIR/data/zero-module-lab/sessions/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml'" \
    < fixtures/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml
```

Leave APPLaunch at Home. Run the following in the same terminal, then open
**Lab Sessions → Explorer QA bench → Open session**. Keep the same
`RUN_DIR` for any relaunch so the isolated session library stays available.

```bash
ssh -tt "$TARGET" "exec bash '$RUN_DIR/zml-06d-qa.sh' launch"
```

The supervisor checks the size and digest again before handoff. It requires
APPLaunch to be active, owned by the current user and the only visible holder
of the LCD and built-in keyboard. It checks both nodes are unchanged and free
after stopping APPLaunch. `fuser` does not provide an exclusive device lease.
The launch prints `XDG_CONFIG_HOME=$RUN_DIR/config` and
`XDG_DATA_HOME=$RUN_DIR/data`. Use only the disposable templates in that profile.

## Exit and clean up

From ZML Home, press **6**. Wait for `APPLaunch restored (active, PID …)` and
confirm the launcher works on the LCD and built-in keyboard. Once the launch
has ended and you have recorded the checklist results, clean up:

```bash
ssh "$TARGET" "bash '$RUN_DIR/zml-06d-qa.sh' cleanup"
```

This removes only the private staging tree, including the candidate and both
isolated XDG profiles. It refuses cleanup while the staging lock exists, if a
nested mount is present or if APPLaunch restoration cannot be confirmed.

If the UI cannot exit, use this fallback from a second desktop Bash terminal
with the same `TARGET` and `RUN_DIR` assignments:

```bash
ssh "$TARGET" "bash '$RUN_DIR/zml-06d-qa.sh' interrupt"
```

This signals only the staged ZML process, so exit 143 in the launch terminal is
expected. Check APPLaunch restoration there before cleanup. If restoration is
not confirmed, exit 125 is reported or `CLEANUP FAILED` appears, stop and inspect:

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

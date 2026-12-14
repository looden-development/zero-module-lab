# ZML-06C — Session Explorer owner QA

The reviewed application candidate is `cdff1849978ea2aa3920702d28b732d2be7d9251`
in [PR #9](https://github.com/looden-development/zero-module-lab/pull/9).
On 2026-12-14, the owner reported **10/10 PASS** for the Cardputer Zero
mock GUI. The synthetic **Explorer QA bench** ran in isolated tmpfs with
all external units and Caps disconnected. APPLaunch was restored, its LCD
and built-in keyboard worked, and staging cleanup was completed.
[Acceptance record and tested artifact](../BUILD.md#zml-06c-owner-acceptance)

Use the [ten-point combined checklist](../SESSION-EXPLORER.md#combined-owner-checklist).
Desktop and Cardputer Zero mock-GUI results are separate. Neither establishes
physical peripheral support.

## Rebuild and package on another computer

Start with a clone of the handoff branch using your existing GitHub access.

```bash
git clone --branch feature/zml-06c-session-explorer \
    git@github.com:looden-development/zero-module-lab.git
cd zero-module-lab
```

On Linux x86-64, use the [native](../BUILD.md#native-linux-x86-64) and
[ARM64](../BUILD.md#cardputer-zero-arm64-release) build prerequisites. For
Ubuntu 24.04, the packages are `build-essential cmake libsdl2-dev
libxkbcommon-dev xkb-data curl xz-utils binutils python3 zip unzip`.
The commands below run in Bash as an unprivileged user from the clone root.
They build the source from the reviewed commit, not whatever is checked out
on the handoff branch. All generated files stay under ignored `build/`.

```bash
(
    set -euo pipefail
    zml_candidate=cdff1849978ea2aa3920702d28b732d2be7d9251
    mkdir -p build
    zml_build=$(mktemp -d "$PWD/build/zml-06c-handoff.XXXXXXXX")
    zml_source="$zml_build/source"
    mkdir "$zml_source"
    git archive "$zml_candidate" | tar -xf - -C "$zml_source"

    for zml_profile in Debug Release; do
        zml_native="$zml_build/${zml_profile,,}"
        cmake -S "$zml_source" -B "$zml_native" -DCMAKE_BUILD_TYPE="$zml_profile"
        cmake --build "$zml_native" --parallel 4
        ctest --test-dir "$zml_native" --output-on-failure --no-tests=error
    done

    sh "$zml_source/cmake/fetch-arm-toolchain.sh" "$zml_build/toolchains"
    sh "$zml_source/cmake/fetch-arm-xkbcommon.sh" "$zml_build/arm64-xkb"
    zml_arm_bin="$zml_build/toolchains/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu/bin"
    PATH="$zml_arm_bin:$PATH" cmake -S "$zml_source" -B "$zml_build/arm64" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$zml_source/cmake/toolchains/cardputer-zero-arm64.cmake" \
        -DZML_ARM64_XKB_ROOT="$zml_build/arm64-xkb/usr"
    PATH="$zml_arm_bin:$PATH" cmake --build "$zml_build/arm64" --parallel 4
    python3 "$zml_source/tests/check-arm64-elf.py" "$zml_build/arm64/zero-module-lab"

    python3 tests/qa/zml-06c/test-supervisor.py "$zml_build"
    bash tools/qa/zml-06c/prepare-bundle.sh "$zml_build"
    (cd "$zml_build/owner-qa" && sha256sum --check --strict SHA256SUMS)
    unzip -t "$zml_build/zml-06c-owner-qa.zip"
)
```

The supervisor tests use stand-ins on Linux only. They neither contact a
Cardputer Zero nor execute the ARM64 binary. The result is a ready-to-use
`owner-qa/` directory and `zml-06c-owner-qa.zip` beside it. Both include the
Linux x86-64 Release and ARM64 Release binaries, unchanged supervisor,
synthetic fixture, guide, checksum manifest and software-rendered Explorer
screenshots (PPM in a separate ZIP). The ARM64 binary must match the reviewed
455992-byte artifact, SHA-256
`4a440f0ee42382583e343f65d263db8289817f7385d858c109529ce0a4d9e185`.
The packager and supervisor reject a different ARM64 binary. Desktop binary
and archive hashes can vary with host tools and metadata. Verify the generated
manifest before using the bundle.

On the new clone, continue development on the handoff branch. If you commit
from that clone, restore only the approved repository-local Git identity and
keep signing disabled, as in the original clone.

```bash
zml_candidate=cdff1849978ea2aa3920702d28b732d2be7d9251
git config --local user.name "$(git show -s --format=%an "$zml_candidate")"
git config --local user.email "$(git show -s --format=%ae "$zml_candidate")"
git config --local commit.gpgsign false
```

## Owner QA from the bundle

The remaining steps are for separately authorized owner QA only. Run the
commands from the prepared `owner-qa/` directory or the root of the unpacked
bundle. Run `sha256sum --check --strict SHA256SUMS` first.

## Desktop launch

In Bash, run the Linux x86-64 Release binary with isolated configuration and
sessions.

```bash
zml_qa_root=$(mktemp -d) && \
    (umask 077; mkdir -p "$zml_qa_root/data/zero-module-lab/sessions") && \
    install -m 600 fixtures/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml "$zml_qa_root/data/zero-module-lab/sessions/" && \
    XDG_CONFIG_HOME="$zml_qa_root/config" XDG_DATA_HOME="$zml_qa_root/data" \
    ./release/zero-module-lab
```

Open **Lab Sessions → Explorer QA bench → Open session**. The preloaded
template is entirely synthetic. Record the results before running cleanup.

```bash
[ -n "${zml_qa_root:-}" ] && rm -r -- "$zml_qa_root"
```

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
        exec mktemp -d "$base/zml-06c-qa.XXXXXXXX"
    done
    printf "%s\n" "No writable executable tmpfs available" >&2
    exit 1
') && scp arm64/zero-module-lab zml-06c-qa.sh "$TARGET:$RUN_DIR/" \
   && ssh "$TARGET" "bash '$RUN_DIR/zml-06c-qa.sh' verify" \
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
ssh -tt "$TARGET" "exec bash '$RUN_DIR/zml-06c-qa.sh' launch"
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
ssh "$TARGET" "bash '$RUN_DIR/zml-06c-qa.sh' cleanup"
```

This removes only the private staging tree, including the candidate and both
isolated XDG profiles. It refuses cleanup while the staging lock exists, if a
nested mount is present or if APPLaunch restoration cannot be confirmed.

If the UI cannot exit, use this fallback from a second desktop Bash terminal
with the same `TARGET` and `RUN_DIR` assignments:

```bash
ssh "$TARGET" "bash '$RUN_DIR/zml-06c-qa.sh' interrupt"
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

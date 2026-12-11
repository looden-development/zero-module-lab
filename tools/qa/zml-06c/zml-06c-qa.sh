#!/usr/bin/env bash
set -u
export LC_ALL=C
umask 077

fail() { printf '%s\n' "$*" >&2; exit 1; }
run_dir=$(cd -- "$(dirname -- "$0")" && pwd -P) || exit 1
uid=$(id -u) || exit 1
[[ $uid != 0 && $run_dir =~ ^(/run/user/$uid|/dev/shm)/zml-06c-qa\.[[:alnum:]]{8}$ &&
   -O $run_dir && $(stat -c %a -- "$run_dir") == 700 ]] ||
    fail 'Use an unprivileged user and its own private ZML-06C QA staging directory.'
mount=$(findmnt -n -o FSTYPE,OPTIONS -T "$run_dir") || exit 1
read -r filesystem options <<< "$mount"
[[ $filesystem == tmpfs && ,$options, != *,noexec,* && ,$options, == *,rw,* ]] ||
    fail 'The test directory must be on an executable tmpfs.'

binary="$run_dir/zero-module-lab"
lock="$run_dir/.active"
config="$run_dir/config"
data="$run_dir/data"
unavailable="$run_dir/unavailable-data"
launcher=APPLaunch.service
framebuffer=/dev/fb_lcd
keyboard=/dev/input/cardputer-zero-internal
sha=4a440f0ee42382583e343f65d263db8289817f7385d858c109529ce0a4d9e185

no_nested_mounts() {
    local mounts target
    mounts=$(findmnt -rn -o TARGET) || return 1
    while IFS= read -r target; do
        case $target in "$run_dir"|"$run_dir/"*) return 1 ;; esac
    done <<< "$mounts"
}

verify() (
    cd -- "$run_dir" || exit 1
    no_nested_mounts || fail 'Cannot confirm staging is free of nested mounts.'
    [[ -f $binary && ! -L $binary && -O $binary ]] || fail 'Missing staged candidate.'
    [[ $(stat -c '%s:%h' -- "$binary") == 455992:1 ]] || fail 'Unexpected file size or link count.'
    printf '%s  zero-module-lab\n' "$sha" | sha256sum --check --strict
)

private_directory() {
    [[ -d $1 && ! -L $1 && -O $1 && $(stat -c %a -- "$1") == 700 ]]
}

prepare_profiles() {
    local path mode=$1 app_config="$config/zero-module-lab" app_data="$data/zero-module-lab"
    for path in "$config" "$data"; do
        if [[ ! -e $path && ! -L $path ]]; then
            mkdir -m 700 -- "$path" || fail 'Cannot create private test profile.'
        fi
        private_directory "$path" || fail 'The isolated XDG profile is not a private directory.'
    done
    for path in "$app_config" "$app_data" "$app_data/sessions"; do
        if [[ -e $path || -L $path ]]; then
            private_directory "$path" || fail 'Unexpected directory or link in the isolated profile.'
        fi
    done
    path="$app_config/appearance.conf"
    if [[ -e $path || -L $path ]]; then
        [[ -f $path && ! -L $path && -O $path && $(stat -c '%a:%h' -- "$path") == 600:1 ]] ||
            fail 'Unexpected appearance file in the isolated profile.'
    fi
    export XDG_CONFIG_HOME="$config" XDG_DATA_HOME="$data"
    if [[ $mode == storage-failure ]]; then
        if [[ ! -e $unavailable && ! -L $unavailable ]]; then
            (set -o noclobber; : > "$unavailable") || fail 'Cannot create the storage-failure fixture.'
        fi
        [[ -f $unavailable && ! -L $unavailable && -O $unavailable &&
           $(stat -c '%a:%h:%s' -- "$unavailable") == 600:1:0 ]] ||
            fail 'Unexpected storage-failure fixture.'
        export XDG_DATA_HOME="$unavailable"
    fi
}

# The script uses an absolute path identity to keep monitoring and signals scoped to this copy.
candidate_pid() {
    local pid
    { read -r pid < "$lock/pid"; } 2>/dev/null || fail 'The staged candidate is not running.'
    [[ $pid =~ ^[1-9][0-9]*$ && $(readlink -- "/proc/$pid/exe") == "$binary" ]] ||
        fail 'The recorded PID is not the staged candidate.'
    printf '%s\n' "$pid"
}

proc_sample() {
    awk '
        FILENAME == ARGV[1] {
            sub(/^.*\) /, "")
            ticks = $12 + $13
            start = $20
            next
        }
        start != "" { printf "%s %.0f %s\n", start, ticks, $1; seen = 1 }
        END { if (!seen) exit 1 }
    ' "/proc/$1/stat" /proc/uptime
}

cpu() {
    local label=$1 seconds=${2:-30} pid first last hz birth_a birth_b ticks_a ticks_b time_a time_b
    pid=$(candidate_pid) || return 1
    hz=$(getconf CLK_TCK) || return 1
    first=$(proc_sample "$pid") || return 1
    # No writer sends data to this FIFO. The Bash timeout needs no sleeper child.
    local rc=0
    read -r -t "$seconds" -u "$timer_fd" _ || rc=$?
    (( rc > 128 )) || return 1
    last=$(proc_sample "$pid") || return 1
    [[ $(candidate_pid) == "$pid" ]] || return 1
    read -r birth_a ticks_a time_a <<< "$first"
    read -r birth_b ticks_b time_b <<< "$last"
    [[ $birth_a == "$birth_b" ]] || return 1
    awk -v label="$label" -v a="$ticks_a" -v b="$ticks_b" -v u="$time_a" -v v="$time_b" -v hz="$hz" '
        BEGIN {
            if (v <= u || b < a || hz <= 0) exit 1
            printf "%s | %.3f%% of one CPU | %.2f s | %.0f CPU ticks\n", label, 100*(b-a)/(hz*(v-u)), v-u, b-a
        }
    '
}

memory() {
    local pid label=$1 values
    pid=$(candidate_pid) || return 1
    if ! values=$(awk '$1=="Rss:" {r=$2} $1=="Pss:" {p=$2}
        END {if (r=="" || p=="") exit 1; printf "RSS %s KiB | PSS %s KiB", r, p}' "/proc/$pid/smaps_rollup" 2>/dev/null); then
        values=$(awk '$1=="VmRSS:" {
            printf "RSS %s KiB (VmRSS) | PSS unavailable", $2; found=1
        } END {if (!found) exit 1}' "/proc/$pid/status") || return 1
    fi
    [[ $(candidate_pid) == "$pid" ]] || return 1
    printf '%s | %s\n' "$label" "$values"
}

monitor() {
    trap - EXIT
    trap 'exit 0' HUP TERM
    local control_fd timer_fd action label seconds
    exec {control_fd}<>"$lock/control" {timer_fd}<>"$lock/timer" || return 1
    while read -r -u "$control_fd" action label seconds; do
        case $action in
            cpu) cpu "$label" "$seconds" || printf 'CPU sample %s failed.\n' "$label" >&2 ;;
            memory) memory "$label" || printf 'Memory sample %s failed.\n' "$label" >&2 ;;
        esac
    done
}

request() {
    local action=$1 label=$2 seconds=${3:-30}
    [[ $label =~ ^[a-zA-Z0-9_.-]+$ && $seconds =~ ^[1-9][0-9]{0,2}$ ]] ||
        fail 'Use a simple label and a sampling duration from 1 to 999 seconds.'
    candidate_pid >/dev/null || return 1
    [[ -p $lock/control ]] || fail 'Measurement worker is unavailable.'
    timeout 3 bash -c 'printf "%s\n" "$2" > "$1"' -- "$lock/control" "$action $label $seconds" ||
        fail 'Could not submit the measurement request.'
}

launcher_state() {
    local result key value load=''
    active_state='' main_pid=''
    result=$(systemctl --user show -p LoadState -p ActiveState -p MainPID -- "$launcher") || return 1
    while IFS='=' read -r key value; do
        case $key in
            LoadState) load=$value ;;
            ActiveState) active_state=$value ;;
            MainPID) main_pid=$value ;;
        esac
    done <<< "$result"
    [[ $load == loaded && -n $active_state && $main_pid =~ ^[0-9]+$ ]]
}

launcher_owned() {
    [[ $active_state == active && $main_pid != 0 && -O /proc/$main_pid ]]
}

devices() {
    [[ -c $framebuffer && -r $framebuffer && -w $framebuffer && -c $keyboard && -r $keyboard ]] ||
        return 1
    stat -Lc '%d:%i:%t:%T' -- "$framebuffer" "$keyboard"
}

check_holder() {
    local node=$1 expected=$2 rc=0 pids
    fuser -v "$node" >"$lock/fuser.pids" 2>"$lock/fuser.info" || rc=$?
    if [[ -n $expected ]]; then
        pids=$(<"$lock/fuser.pids")
        if (( rc == 0 )) && [[ $pids =~ ^[[:space:]]*$expected[[:space:]]*$ ]]; then
            return 0
        fi
    elif (( rc == 1 )) && [[ ! -s $lock/fuser.pids && ! -s $lock/fuser.info ]]; then
        return 0
    fi
    printf 'Cannot establish the expected ownership of %s (fuser exit %s).\n' "$node" "$rc" >&2
    cat -- "$lock/fuser.info" "$lock/fuser.pids" >&2
    return 1
}

child=''
monitor_pid=''
signal_status=0
restore_needed=0

interrupt() {
    signal_status=$1
    if [[ -n $child ]]; then
        kill -TERM "$child" 2>/dev/null || true
    fi
}

reap() {
    local pid=$1 name=$2 failed=0
    if ! kill -TERM "$pid" 2>/dev/null && kill -0 "$pid" 2>/dev/null; then
        printf 'CLEANUP FAILED: Could not signal the %s process. Waiting for it to exit.\n' "$name" >&2
        failed=1
    fi
    wait "$pid" 2>/dev/null || true
    return "$failed"
}

clean_launch() {
    local status=$? failed=0
    trap - EXIT
    trap '' HUP INT TERM PIPE
    if [[ -n $monitor_pid ]]; then
        reap "$monitor_pid" monitor || failed=1
        monitor_pid=''
    fi
    if [[ -n $child ]]; then
        reap "$child" ZML || failed=1
        child=''
    fi
    if (( restore_needed )); then
        restore_needed=0
        if ! systemctl --user start -- "$launcher" || ! launcher_state || ! launcher_owned; then
            printf 'CLEANUP FAILED: APPLaunch restoration was not confirmed. Inspect systemctl --user status %s.\n' "$launcher" >&2
            failed=1
        else
            printf 'APPLaunch restored (active, PID %s). Verify LCD and keyboard.\n' "$main_pid"
        fi
    fi
    if ! rm -f -- "$lock"/{pid,control,timer,fuser.pids,fuser.info} || ! rmdir -- "$lock"; then
        printf 'CLEANUP FAILED: Could not remove %s.\n' "$lock" >&2
        failed=1
    fi
    (( failed == 0 )) || exit 125
    (( signal_status == 0 )) || exit "$signal_status"
    exit "$status"
}

launch() {
    local mode=$1 signature launcher_pid proc_options libc version rc=0
    verify || exit 1
    [[ $(uname -s) == Linux && $(uname -m) == aarch64 ]] ||
        fail 'Expected an AArch64 Linux Cardputer Zero.'
    libc=$(getconf GNU_LIBC_VERSION) && [[ $libc == glibc\ * ]] ||
        fail 'Cannot confirm the GNU libc runtime.'
    for tool in systemctl fuser mkfifo timeout; do
        command -v "$tool" >/dev/null || fail "Required existing tool is missing: $tool"
    done
    proc_options=$(findmnt -n -o OPTIONS -T /proc) || fail 'Cannot inspect process visibility.'
    case ,$proc_options, in
        *,hidepid=0,*|*,hidepid=off,*) ;;
        *,hidepid=*,*) fail 'Process visibility is restricted by the /proc mount.' ;;
    esac
    signature=$(devices) ||
        fail 'The user needs existing access to the verified LCD and built-in keyboard.'
    chmod 700 -- "$binary" || exit 1
    mkdir -- "$lock" || fail 'Another launch owns this directory. Use the recovery steps before retrying.'
    trap clean_launch EXIT
    trap 'interrupt 129' HUP
    trap 'interrupt 130' INT
    trap 'interrupt 143' TERM
    ulimit -c 0 || exit 1
    prepare_profiles "$mode"
    version=$("$binary" --version) && [[ $version == 'zero-module-lab 0.0.1-dev' ]] ||
        fail 'The candidate CLI could not start with the expected version on this runtime.'
    printf 'AArch64 Linux %s | %s | %s\n' "$(uname -r)" "$libc" "$version"
    printf 'Mode=%s\nXDG_CONFIG_HOME=%s\nXDG_DATA_HOME=%s\n' "$mode" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
    launcher_state && launcher_owned || fail 'APPLaunch must be active under the current user.'
    launcher_pid=$main_pid
    check_holder "$framebuffer" "$launcher_pid" && check_holder "$keyboard" "$launcher_pid" ||
        fail 'The active APPLaunch must be the only visible owner of both devices.'
    mkfifo -- "$lock/control" "$lock/timer" || exit 1
    launcher_state && launcher_owned && [[ $main_pid == "$launcher_pid" ]] ||
        fail 'APPLaunch changed before the handoff.'

    (( signal_status == 0 )) || exit "$signal_status"
    # A stop can reach systemd even if this client call is interrupted.
    restore_needed=1
    systemctl --user stop -- "$launcher" || fail 'Could not stop APPLaunch.'
    launcher_state && [[ $active_state == inactive && $main_pid == 0 ]] ||
        fail 'APPLaunch did not reach the confirmed inactive state.'
    [[ $(devices) == "$signature" ]] || fail 'LCD or keyboard identity or access changed.'
    check_holder "$framebuffer" '' && check_holder "$keyboard" '' ||
        fail 'LCD or keyboard not confirmed free. No owner will be killed.'
    launcher_state && [[ $active_state == inactive && $main_pid == 0 ]] ||
        fail 'APPLaunch changed while checking the devices.'

    export ZML_FRAMEBUFFER="$framebuffer" ZML_KEYBOARD="$keyboard"
    (( signal_status == 0 )) || exit "$signal_status"
    "$binary" </dev/null &
    child=$!
    (( signal_status == 0 )) || exit "$signal_status"
    printf '%s\n' "$child" > "$lock/pid" || exit 1
    monitor &
    monitor_pid=$!
    (( signal_status == 0 )) || exit "$signal_status"
    printf 'ZML PID %s. Measurements will appear in this terminal.\n' "$child"
    wait "$child" || rc=$?
    (( signal_status == 0 )) || exit "$signal_status"
    child=''
    if (( rc != 0 )); then
        printf 'ZML exited with status %s.\n' "$rc" >&2
    fi
    exit "$rc"
}

cleanup_stage() {
    no_nested_mounts || fail 'Cannot confirm staging is free of nested mounts.'
    launcher_state && launcher_owned || fail 'Confirm APPLaunch restoration before deleting test data.'
    mkdir -- "$lock" || fail 'A launch owns this staging directory. Do not remove it.'
    if ! find "$run_dir" -xdev -depth -mindepth 1 ! -path "$lock" -delete; then
        rmdir -- "$lock" || true
        fail 'Could not remove all staging files. Check the directory before retrying.'
    fi
    rmdir -- "$lock" "$run_dir" || fail 'Could not remove the staging directory.'
    printf '%s\n' 'Removed only the private ZML-06C QA staging directory.'
}

case ${1:-} in
    verify) verify ;;
    launch) launch normal ;;
    launch-storage-failure) launch storage-failure ;;
    memory) request memory "${2:-memory}" ;;
    cpu) request cpu "${2:-cpu}" "${3:-30}" ;;
    interrupt) pid=$(candidate_pid) && kill -TERM "$pid" ;;
    cleanup) cleanup_stage ;;
    *) fail 'Usage: zml-06c-qa.sh verify | launch | launch-storage-failure | memory LABEL | cpu LABEL [SECONDS] | interrupt | cleanup' ;;
esac

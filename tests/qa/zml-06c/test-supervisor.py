"""Local substitute tests only. Never executes on or connects to a Cardputer."""
from pathlib import Path
import argparse
import hashlib
import os
import shutil
import signal
import subprocess as sp
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]
HELPER = ROOT / "tools/qa/zml-06c/zml-06c-qa.sh"
STAGE_PREFIX = "zml-06c-qa"
FIXTURE = ROOT / "tests/fixtures/zml-06c/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml"

MOCK = r'''
#include "app.hpp"
#include <cstdlib>
#include <iostream>
#include <unistd.h>

int main(int argc, char** argv)
{
    using namespace zml;
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "zero-module-lab 0.0.1-dev\n";
        return 0;
    }
    const std::string_view action = std::getenv("FAKE_ACTION");
    if (action == "startup-error") return 42;
    const auto path = user_sessions_path();
    const auto config = user_config_path();
    SessionStore store(path);
    LabSession record{std::string(32, 'a'), "Acceptance data", {}};
    if (action == "seed") {
        if (store.create(record) != SessionResult::ok) return 70;
        if (!save_preferences(config, {Skin::industrial, Mode::light})) return 71;
        std::cout << "FIXTURE SEEDED" << std::endl;
    } else if (action == "read") {
        auto loaded = store.load();
        if (loaded.unavailable || loaded.skipped || loaded.records.size() != 1 ||
            loaded.records[0].id != record.id || loaded.records[0].name != record.name) return 72;
        if (!(load_preferences(config) == Preferences{Skin::industrial, Mode::light})) return 73;
        std::cout << "FIXTURE REOPENED" << std::endl;
    } else if (action == "configuration") {
        const auto loaded = store.load();
        if (loaded.unavailable || loaded.skipped || loaded.records.size() != 1) return 75;
        const auto& setup = loaded.records.front();
        if (setup.name != "Session config QA" || setup.instances.size() != 9 ||
            setup.instances[0].route.parent_id != setup.instances[1].id) return 76;
        std::cout << "CONFIGURATION REOPENED" << std::endl;
    } else if (action == "deny") {
        if (!store.load().unavailable || store.create(record) != SessionResult::unavailable) return 74;
        std::cout << "FIXTURE STORAGE UNAVAILABLE" << std::endl;
    }
    while (!std::filesystem::exists(std::getenv("FAKE_QUIT"))) usleep(30000);
}
'''

STUB = r'''#!/usr/bin/env python3
from pathlib import Path
import os, sys
name = Path(sys.argv[0]).name
args = sys.argv[1:]
state = Path(os.environ["FAKE_STATE"])
active = state / "active"
launcher = os.environ["FAKE_LAUNCHER"]
scenario = os.environ.get("FAKE_SCENARIO", "")
run = Path(os.environ["FAKE_RUN"])
if name == "systemctl":
    if args[:2] == ["--user", "show"]:
        print("LoadState=loaded")
        print("ActiveState=" + ("active" if active.exists() else "inactive"))
        print("MainPID=" + (launcher if active.exists() else "0"))
        sys.exit()
    if args[:2] == ["--user", "stop"]:
        active.unlink()
        with (state / "calls").open("a") as out:
            print("stop", file=out)
        sys.exit()
    if args[:2] == ["--user", "start"]:
        recorded = run / ".active/pid"
        if recorded.exists() and Path("/proc", recorded.read_text().strip()).exists():
            sys.exit("candidate was not reaped")
        parent = os.getppid()
        children = Path(f"/proc/{parent}/task/{parent}/children").read_text().split()
        if set(children) != {str(os.getpid())}:
            sys.exit("monitor was not reaped")
        with (state / "calls").open("a") as out:
            print("start", file=out)
        if scenario == "restoration-error":
            sys.exit(1)
        active.touch()
        sys.exit()
    sys.exit(97)
if name == "findmnt":
    if args == ["-rn", "-o", "TARGET"]:
        print("/")
        if scenario == "nested":
            print(str(run / "data"))
    elif "FSTYPE,OPTIONS" in args:
        print({"noexec": "tmpfs rw,nosuid,nodev,noexec",
               "readonly": "tmpfs ro,nosuid,nodev",
               "not-tmpfs": "ext4 rw,nosuid,nodev"}.get(scenario, "tmpfs rw,nosuid,nodev"))
    elif "OPTIONS" in args:
        print("rw,hidepid=0")
    else:
        sys.exit(97)
    sys.exit()
if name == "uname":
    response = {"-s": "Linux", "-m": "aarch64", "-r": "local-substitute"}
    print(response[args[0]])
    sys.exit()
if name == "fuser":
    if active.exists():
        print(launcher + (" 999" if scenario == "foreign-holder" else ""))
        sys.exit()
    if scenario == "residual-holder":
        print(999)
        sys.exit()
    sys.exit(1)
sys.exit(97)
'''

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def replace_copy(dest, text, arm_binary, substitute):
    replacements = {
        "^(/run/user/$uid|/dev/shm)": '^("$FAKE_STAGING_ROOT")',
        "framebuffer=/dev/fb_lcd": "framebuffer=/dev/null",
        "keyboard=/dev/input/cardputer-zero-internal": "keyboard=/dev/zero",
    }
    if substitute:
        stand_in = dest / "zero-module-lab"
        replacements[f"sha={digest(arm_binary)}"] = f"sha={digest(stand_in)}"
        replacements[f"== {arm_binary.stat().st_size}:1"] = f"== {stand_in.stat().st_size}:1"
    for original, replacement in replacements.items():
        if text.count(original) != 1:
            raise AssertionError(f"Supervisor test rewrite did not match exactly once: {original}")
        text = text.replace(original, replacement)
    (dest / HELPER.name).write_text(text)

def wait_for(get, for_seconds=6):
    deadline = time.monotonic() + for_seconds
    while time.monotonic() < deadline:
        if result := get():
            return result
        time.sleep(0.025)
    raise AssertionError("timed out")

def run_tests(base, build, configuration=False):
    arm_binary = build / "arm64/zero-module-lab"
    library_file = build / "release/libzml-app.a"
    compile_flags = ["c++", "-std=c++17", '-DZML_VERSION="0.0.1-dev"',
                     "-I", str(build / "source/src")]
    fixture_check = base / "check-fixture"
    fixture_dir = base / "session-fixture"
    fixture_dir.mkdir(mode=0o700)
    fixture_copy = fixture_dir / FIXTURE.name
    shutil.copyfile(FIXTURE, fixture_copy)
    fixture_copy.chmod(0o600)
    sp.run([*compile_flags, str(Path(__file__).with_name("check-fixture.cpp")),
            str(library_file), "-o", str(fixture_check)], check=True)
    sp.run([fixture_check, fixture_dir, fixture_copy], check=True)
    print("PASS synthetic owner fixture loads and survives Explorer scenarios unchanged")

    fake = base / "fake"
    fake.mkdir()
    raw = HELPER.read_text()
    for command in ("systemctl", "findmnt", "uname", "fuser"):
        path = fake / command
        path.write_text(STUB)
        path.chmod(0o700)
    source = base / "fixture.cpp"
    source.write_text(MOCK)
    compiled = base / "fixture"
    sp.run([*compile_flags, str(source), str(library_file), "-o", str(compiled)], check=True)
    state = base / "state"
    state.mkdir()
    active = state / "active"
    calls = state / "calls"
    quit_flag = state / "quit"
    production = base / "fake-production"
    production.mkdir()
    library = production / "zero-module-lab/sessions"
    library.mkdir(parents=True)
    canary = library / "untouched"
    canary.write_text("outside staging")
    launcher = sp.Popen(["sleep", "180"])
    stage_n = 0

    def stage(arm=False):
        nonlocal stage_n
        stage_n += 1
        path = base / f"{STAGE_PREFIX}.{stage_n:08d}"
        path.mkdir(mode=0o700)
        shutil.copyfile(arm_binary if arm else compiled, path / "zero-module-lab")
        replace_copy(path, raw, arm_binary, substitute=not arm)
        return path

    def context(path, action="", scenario=""):
        return dict(os.environ, PATH=str(fake) + ":" + os.environ["PATH"], FAKE_STATE=str(state),
                    FAKE_LAUNCHER=str(launcher.pid), FAKE_RUN=str(path), FAKE_QUIT=str(quit_flag),
                    FAKE_STAGING_ROOT=str(base),
                    FAKE_ACTION=action, FAKE_SCENARIO=scenario, HOME=str(base / "fake-home"),
                    XDG_DATA_HOME=str(production), XDG_CONFIG_HOME=str(production))

    def cmd(path, *args, **kwargs):
        return sp.run(["bash", str(path / HELPER.name), *args], env=context(path, **kwargs),
                      text=True, capture_output=True, timeout=8)

    def state_ready():
        assert not quit_flag.exists()
        active.touch()
        calls.write_text("")

    def snapshot(path):
        return {str(p.relative_to(path)): (p.stat().st_ino, p.read_bytes())
                for p in path.rglob("*") if p.is_file()}

    def launch(path, *, mode="launch", action="", scenario="", stop="normal", expected=0, marker="", monitor=False):
        state_ready()
        log = state / "terminal"
        with log.open("w") as terminal:
            with sp.Popen(["bash", str(path / HELPER.name), mode], env=context(path, action, scenario),
                          stdout=terminal, stderr=sp.STDOUT, start_new_session=True) as proc:
                try:
                    if stop != "automatic":
                        def ready():
                            pid_file = path / ".active/pid"
                            if proc.poll() is not None:
                                raise AssertionError(log.read_text())
                            if pid_file.exists() and (not marker or marker in log.read_text()):
                                pid = pid_file.read_text().strip()
                                if pid:
                                    try:
                                        if Path(f"/proc/{pid}/exe").readlink() == path / "zero-module-lab":
                                            return pid
                                    except FileNotFoundError:
                                        pass
                            return None
                        pid = wait_for(ready)
                        if monitor:
                            for args, result in [(("memory", "fixture-rss"), "fixture-rss | RSS"),
                                                 (("cpu", "fixture-cpu", "1"), "fixture-cpu |")]:
                                reply = cmd(path, *args)
                                assert reply.returncode == 0, reply
                                wait_for(lambda: result in log.read_text())
                            assert "PSS" in log.read_text() and "CPU ticks" in log.read_text()
                        if stop == "normal":
                            quit_flag.touch()
                        elif stop == "interrupt":
                            assert cmd(path, "interrupt").returncode == 0
                        else:
                            assert cmd(path, "cpu", "interrupted", "30").returncode == 0
                            proc.send_signal(stop)
                    rc = proc.wait(timeout=8)
                except BaseException:
                    if proc.poll() is None:
                        os.killpg(proc.pid, signal.SIGTERM)
                        proc.wait(timeout=8)
                    raise
                finally:
                    quit_flag.unlink(missing_ok=True)
        output = log.read_text()
        assert rc == expected, (scenario, stop, rc, output)
        assert not (path / ".active").exists(), output
        if stop != "automatic":
            assert not Path(f"/proc/{pid}").exists(), output
        return output

    try:
        # Exact ARM candidate, then same-size and wrong-size copies. Never launch it.
        arm = stage(arm=True)
        assert cmd(arm, "verify").returncode == 0
        target = arm / "zero-module-lab"
        content = target.read_bytes()
        target.write_bytes(bytes([content[0] ^ 1]) + content[1:])
        assert cmd(arm, "verify").returncode != 0
        target.write_bytes(content[:-1])
        assert cmd(arm, "verify").returncode != 0
        target.write_bytes(content)
        extra_link = arm / "another-link"
        extra_link.hardlink_to(target)
        assert cmd(arm, "verify").returncode != 0
        extra_link.unlink()
        target.unlink()
        target.symlink_to(arm_binary)
        assert cmd(arm, "verify").returncode != 0
        print("PASS exact ARM64 artifact, same-size corruption, wrong size, hard-link and symlink rejection")

        for scenario in ("noexec", "readonly", "not-tmpfs"):
            result = cmd(arm, "verify", scenario=scenario)
            assert result.returncode != 0 and "executable tmpfs" in result.stderr, result
        print("PASS staging rejects noexec, read-only and non-tmpfs mounts")

        if configuration:
            config_stage = stage()
            sessions = config_stage / "data/zero-module-lab/sessions"
            for directory in (sessions.parent.parent, sessions.parent, sessions):
                directory.mkdir(mode=0o700)
            source_fixture = build / "owner-qa/fixtures/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml"
            assert digest(source_fixture) == "7f5fda223d0376dec5a0a7ed1359951d89314bda5d878987084ccb5c99a469e1"
            shutil.copy(source_fixture, sessions)
            before = snapshot(sessions)
            for _ in range(2):
                output = launch(config_stage, action="configuration", marker="CONFIGURATION REOPENED")
                assert "APPLaunch restored" in output and snapshot(sessions) == before
            assert cmd(config_stage, "cleanup").returncode == 0 and not config_stage.exists()
            assert canary.read_text() == "outside staging"
            print("PASS isolated Session config QA fixture, unchanged across relaunch and removed by cleanup")

        main = stage()
        assert "APPLaunch restored" in launch(main, action="seed", marker="FIXTURE SEEDED", monitor=True)
        assert calls.read_text() == "stop\nstart\n" and active.exists()
        saved = snapshot(main / "data")
        config = snapshot(main / "config")
        assert len(saved) == len(config) == 1
        print("PASS handoff, monitor requests on stand-in, normal exit and restoration")

        output = launch(main, action="read", marker="FIXTURE REOPENED")
        assert f'XDG_CONFIG_HOME={main}/config' in output and f'XDG_DATA_HOME={main}/data' in output
        assert snapshot(main / "data") == saved and snapshot(main / "config") == config
        print("PASS retained configuration and actual SessionStore data across restart")

        output = launch(main, mode="launch-storage-failure", action="deny", marker="FIXTURE STORAGE UNAVAILABLE")
        assert f'XDG_DATA_HOME={main}/unavailable-data' in output
        assert (main / "unavailable-data").read_bytes() == b""
        assert snapshot(main / "data") == saved and snapshot(main / "config") == config
        assert list(library.iterdir()) == [canary] and canary.read_text() == "outside staging"
        assert not (base / "fake-home").exists()
        assert "APPLaunch restored" in launch(main, action="read", marker="FIXTURE REOPENED")
        print("PASS actual storage failure, unchanged normal and production canary data, subsequent normal reopen")

        for stop, expected in (("interrupt", 143), (signal.SIGHUP, 129),
                               (signal.SIGINT, 130), (signal.SIGTERM, 143)):
            output = launch(main, stop=stop, expected=expected)
            assert calls.read_text() == "stop\nstart\n" and active.exists() and "APPLaunch restored" in output
        print("PASS controlled interruption and supervisor HUP/INT/TERM with measurements pending")

        output = launch(main, action="startup-error", stop="automatic", expected=42)
        assert "APPLaunch restored" in output
        output = launch(main, scenario="restoration-error", expected=125)
        assert "CLEANUP FAILED" in output and not active.exists()
        assert cmd(main, "cleanup").returncode != 0 and snapshot(main / "data") == saved
        print("PASS startup failure recovery and explicit restoration failure/cleanup denial")

        output = launch(main, scenario="foreign-holder", stop="automatic", expected=1)
        assert "only visible owner" in output and not calls.read_text() and active.exists()
        output = launch(main, scenario="residual-holder", stop="automatic", expected=1)
        assert "not confirmed free" in output and calls.read_text() == "stop\nstart\n"
        print("PASS extra holders rejected without killing them")

        patched = stage()
        (patched / "data").symlink_to(production, target_is_directory=True)
        output = launch(patched, stop="automatic", expected=1)
        assert "not a private directory" in output and not calls.read_text()
        fixture = stage()
        (fixture / "unavailable-data").symlink_to(canary)
        output = launch(fixture, mode="launch-storage-failure", stop="automatic", expected=1)
        assert "Unexpected storage-failure fixture" in output and not calls.read_text()
        print("PASS production-directed profile and failure-fixture symlinks rejected")

        (main / ".active").mkdir()
        assert cmd(main, "cleanup").returncode != 0 and snapshot(main / "data") == saved
        (main / ".active").rmdir()
        assert cmd(main, "cleanup", scenario="nested").returncode != 0 and snapshot(main / "data") == saved
        other = base / "other"
        other.mkdir(mode=0o700)
        shutil.copyfile(main / HELPER.name, other / HELPER.name)
        assert cmd(other, "cleanup").returncode != 0 and other.exists()
        (main / "outward-link").symlink_to(production, target_is_directory=True)
        result = cmd(main, "cleanup")
        assert result.returncode == 0, result
        assert not main.exists() and canary.read_text() == "outside staging"
        print("PASS cleanup locks, approved path, nested mounts, and outward symlink boundaries")
    finally:
        launcher.terminate()
        launcher.wait(timeout=6)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="candidate build root from the owner QA guide")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--configuration", action="store_true", help="test the packaged ZML-06E supervisor")
    modes.add_argument("--runtime", action="store_true", help="test the packaged ZML-06D supervisor")
    args = parser.parse_args()
    if args.runtime:
        HELPER = args.build.resolve() / "owner-qa/zml-06d-qa.sh"
        STAGE_PREFIX = "zml-06d-qa"
    if args.configuration:
        HELPER = args.build.resolve() / "owner-qa/zml-06e-qa.sh"
        STAGE_PREFIX = "zml-06e-qa"
    if os.getuid() == 0 or not __debug__:
        parser.error("run unprivileged with Python assertions enabled")
    with tempfile.TemporaryDirectory(prefix="zml06c-local-") as tmp:
        run_tests(Path(tmp).resolve(), args.build.resolve(), args.configuration)

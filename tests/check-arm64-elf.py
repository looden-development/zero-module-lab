"""Check the Cardputer Zero dependency and symbol versions validated in docs/BUILD.md."""

import os
import re
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def main(binary):
    metadata = subprocess.check_output(
        ["readelf", "-W", "-h", "-l", "-d", "-V", binary],
        env={**os.environ, "LC_ALL": "C"},
        text=True,
    )
    print(metadata, end="")
    require(re.search(r"^\s*Class:\s+ELF64$", metadata, re.M), "Expected ELF64")
    require(re.search(r"^\s*Data:.*little endian$", metadata, re.M), "Expected little endian")
    require(re.search(r"^\s*Machine:\s+AArch64$", metadata, re.M), "Expected AArch64")
    require(
        re.findall(r"\[Requesting program interpreter: (.+?)\]", metadata)
        == ["/lib/ld-linux-aarch64.so.1"],
        "Unexpected GNU/Linux interpreter",
    )
    require(not re.search(r"\((?:RPATH|RUNPATH)\)", metadata), "Unexpected runtime search path")

    allowed = {
        "libc.so.6": {
            "GLIBC_2.17", "GLIBC_2.25", "GLIBC_2.28", "GLIBC_2.32", "GLIBC_2.33", "GLIBC_2.34",
        },
        "libgcc_s.so.1": {"GCC_3.0"},
        "libstdc++.so.6": {
            "CXXABI_1.3", "CXXABI_1.3.9", "GLIBCXX_3.4", "GLIBCXX_3.4.9", "GLIBCXX_3.4.11",
            "GLIBCXX_3.4.19", "GLIBCXX_3.4.20", "GLIBCXX_3.4.21", "GLIBCXX_3.4.22",
            "GLIBCXX_3.4.26", "GLIBCXX_3.4.29",
        },
        "libxkbcommon.so.0": {"V_0.5.0"},
    }
    needed = set(re.findall(r"\(NEEDED\).*\[(.*?)\]", metadata))
    require(needed == allowed.keys(), f"Unexpected dynamic dependencies: {sorted(needed)}")

    library = None
    checked = set()
    for line in metadata.split("Version needs section", 1)[-1].splitlines():
        provider = re.search(r"\bFile:\s+(\S+)", line)
        if provider:
            library = provider.group(1)
            require(library in allowed, f"Unexpected version provider: {library}")
        version = re.search(r"\bName:\s+(\S+)", line)
        if version:
            name = version.group(1)
            require(name in allowed.get(library, set()), f"Unverified symbol version: {library} {name}")
            checked.add(library)
    require(checked == needed, "Missing dynamic version information")


if __name__ == "__main__":
    require(len(sys.argv) == 2, "Usage: check-arm64-elf.py EXECUTABLE")
    main(sys.argv[1])

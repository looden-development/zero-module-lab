#!/bin/sh
set -eu

destination=${1:?Usage: sh cmake/fetch-arm-xkbcommon.sh DIRECTORY}
url=https://deb.debian.org/debian/pool/main/libx/libxkbcommon
mkdir -p "$destination"
cd "$destination"

fetch() {
    package=$1
    sha256=$2
    curl --fail --location --silent --show-error --retry 2 --max-time 60 "$url/$package" -o "$package"
    printf '%s  %s\n' "$sha256" "$package" | sha256sum --check
    ar p "$package" data.tar.xz | tar -xJ
}

# Debian 13 (Trixie), the reference Cardputer Zero image's distribution.
fetch libxkbcommon-dev_1.7.0-2_arm64.deb 12bb0dda37d0314d0a1f3f3ba88a0efbdd5a1ac1cb78c9feb42fce04aa7b7dec
fetch libxkbcommon0_1.7.0-2_arm64.deb 866888d3cfeb32388dd88a2615c4f78ebf8dd7b272821a83494cba260d8fa7d1

#!/bin/sh
set -eu

destination=${1:?Usage: sh cmake/fetch-arm-toolchain.sh DIRECTORY}
archive=arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu.tar.xz
url=https://developer.arm.com/-/media/Files/downloads/gnu/14.3.rel1/binrel/$archive
sha256=ddeaff1ea60d4135acba271b0143d9f5add02b68ab9e9be39672d1965c12e82f

mkdir -p "$destination"
cd "$destination"
curl --fail --location --silent --show-error --retry 2 --max-time 240 "$url" -o "$archive"
printf '%s  %s\n' "$sha256" "$archive" | sha256sum --check
tar -xf "$archive"

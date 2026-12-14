#!/usr/bin/env bash
set -euo pipefail
umask 077
export LC_ALL=C

[[ $# == 1 ]] || { printf 'Usage: bash prepare-bundle.sh CANDIDATE_BUILD_DIR\n' >&2; exit 2; }
build=$(cd -- "$1" && pwd -P)
qa=$(cd -- "$(dirname -- "$0")" && pwd -P)
repo=$(cd -- "$qa/../../.." && pwd -P)
candidate=cdff1849978ea2aa3920702d28b732d2be7d9251
arm_sha=4a440f0ee42382583e343f65d263db8289817f7385d858c109529ce0a4d9e185
fixture=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml
bundle="$build/owner-qa"
archive="$build/zml-06c-owner-qa.zip"

[[ ! -e $archive && ! -L $archive ]] || { printf 'Archive already exists: %s\n' "$archive" >&2; exit 1; }
(cd -- "$build"; printf '%s  arm64/zero-module-lab\n' "$arm_sha" | sha256sum --check --strict)

mkdir -- "$bundle"
install -d "$bundle"/{arm64,release,fixtures,docs/qa}
install -m 700 "$build/arm64/zero-module-lab" "$bundle/arm64/"
install -m 700 "$build/release/zero-module-lab" "$bundle/release/"
install -m 700 "$qa/zml-06c-qa.sh" "$bundle/"
install -m 600 "$repo/tests/fixtures/zml-06c/$fixture" "$bundle/fixtures/"
install -m 600 "$repo"/docs/{BUILD,HARDWARE_SAFETY,LAB-SESSIONS,SESSION-EXPLORER}.md "$bundle/docs/"
install -m 600 "$repo/docs/qa/SESSION-EXPLORER-OWNER-QA.md" "$bundle/docs/qa/"
printf '%s\n' "$candidate" > "$bundle/CANDIDATE"

# Render off-screen with the candidate's automated UI test, not the application.
ppm=$(mktemp -d "$build/ppm.XXXXXXXX")
"$build/debug/zml-ui-tests" --screenshots "$ppm"
zip -q -X -j "$bundle/zml-06c-screenshots.zip" "$ppm/"*-explorer-*.ppm

(
    cd -- "$bundle"
    sha256sum CANDIDATE arm64/zero-module-lab release/zero-module-lab zml-06c-qa.sh \
        "fixtures/$fixture" docs/*.md docs/qa/*.md zml-06c-screenshots.zip > SHA256SUMS
    sha256sum --check --strict SHA256SUMS
    zip -q -X -r "$archive" CANDIDATE SHA256SUMS arm64 release zml-06c-qa.sh fixtures docs zml-06c-screenshots.zip
)
printf 'Owner QA bundle: %s\n' "$archive"

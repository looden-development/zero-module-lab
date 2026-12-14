#!/usr/bin/env bash
set -euo pipefail
umask 077
export LC_ALL=C

[[ $# == 1 ]] || { printf 'Usage: bash prepare-bundle.sh CANDIDATE_BUILD_DIR\n' >&2; exit 2; }
build=$(cd -- "$1" && pwd -P)
repo=$(cd -- "$(dirname -- "$0")/../../.." && pwd -P)
cd -- "$repo"
candidate=e6a7248fe04f2ca898403f384b7b1df51f662ccc
arm_sha=b658ea135336064b345d187bf76edeac41623a785b097aa4533ee3434b8fc7c9
arm_size=453720
binary="$build/arm64/zero-module-lab"
fixture=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.zml
bundle="$build/owner-qa"
archive="$build/zml-06d-owner-qa.zip"
template=tools/qa/zml-06c/zml-06c-qa.sh

[[ ! -e $archive && ! -L $archive ]] || { printf 'Archive already exists\n' >&2; exit 1; }
[[ $(stat -c %s -- "$binary") == "$arm_size" ]] || { printf 'Wrong candidate size\n' >&2; exit 1; }
printf '%s  %s\n' "$arm_sha" "$binary" | sha256sum --check --strict
python3 tests/check-arm64-elf.py "$binary" > /dev/null

# Pin the reviewed supervisor and specialize only staging names and binary identity.
printf '%s  %s\n' 8caf53a3aefc5a34d7a43a23436f68904de67cb3fa1fbd2168ab517bacce0251 "$template" |
    sha256sum --check --strict
mkdir -- "$bundle"
install -d "$bundle"/{arm64,fixtures,docs/qa}
install -m 700 "$binary" "$bundle/arm64/"
sed -e 's/zml-06c/zml-06d/g' -e 's/ZML-06C/ZML-06D/g' \
    -e "s/^sha=.*/sha=$arm_sha/" -e "s/455992:1/$arm_size:1/" \
    "$template" > "$bundle/zml-06d-qa.sh"
bash -n "$bundle/zml-06d-qa.sh"
python3 tests/qa/zml-06c/test-supervisor.py --runtime "$build"

install -m 600 "tests/fixtures/zml-06c/$fixture" "$bundle/fixtures/"
install -m 600 docs/{BUILD,HARDWARE_SAFETY,LAB-SESSIONS,SESSION-EXPLORER,SESSION-RUNTIME,MODULE-MOCKS,MODULE-MOCKS-07CD}.md "$bundle/docs/"
install -m 600 docs/qa/SESSION-RUNTIME-OWNER-QA.md "$bundle/docs/qa/"
printf '%s\n' "$candidate" > "$bundle/CANDIDATE"
ppm=$(mktemp -d "$build/ppm.XXXXXXXX")
"$build/debug/zml-ui-tests" --screenshots "$ppm"
zip -q -X -j "$bundle/zml-06d-screenshots.zip" "$ppm/"*-runtime-*.ppm
(
    cd -- "$bundle"
    printf '%s  arm64/zero-module-lab\n' "$arm_sha" | sha256sum --check --strict
    sha256sum CANDIDATE arm64/zero-module-lab zml-06d-qa.sh "fixtures/$fixture" \
        docs/*.md docs/qa/*.md zml-06d-screenshots.zip > SHA256SUMS
    sha256sum --check --strict SHA256SUMS
    zip -q -X -r "$archive" CANDIDATE SHA256SUMS arm64 zml-06d-qa.sh fixtures docs zml-06d-screenshots.zip
)
unzip -tq "$archive"
printf 'Owner QA bundle: %s\n' "$archive"

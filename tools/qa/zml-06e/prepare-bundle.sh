#!/usr/bin/env bash
set -euo pipefail
umask 077
export LC_ALL=C

[[ $# == 1 ]] || { printf 'Usage: bash prepare-bundle.sh CANDIDATE_BUILD_DIR\n' >&2; exit 2; }
build=$(cd -- "$1" && pwd -P)
repo=$(cd -- "$(dirname -- "$0")/../../.." && pwd -P)
cd -- "$repo"
candidate=9364f25ef4bac2735959e647de2dae62afd7e97e
arm_sha=5d09788b4e71568542984d467c30eea96edd6700f37272ed772d329f7250ad5e
arm_size=454832
supervisor_sha=bebe33187ca27d5a5733d006a64065a88c84b9cec20c3e07aaa454ebe43d872e
fixture_sha=7f5fda223d0376dec5a0a7ed1359951d89314bda5d878987084ccb5c99a469e1
binary="$build/arm64/zero-module-lab"
fixture=eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.zml
bundle="$build/owner-qa"
archive="$build/zml-06e-owner-qa.zip"
template=tools/qa/zml-06c/zml-06c-qa.sh

for path in "$archive" "$bundle"; do
    [[ ! -e $path && ! -L $path ]] || { printf 'Output already exists: %s\n' "$path" >&2; exit 1; }
done
[[ -f $binary && ! -L $binary && $(stat -c '%s:%h' -- "$binary") == "$arm_size:1" ]] ||
    { printf 'Wrong candidate size or file type\n' >&2; exit 1; }
printf '%s  %s\n' "$arm_sha" "$binary" "$fixture_sha" "tests/fixtures/zml-06e/$fixture" |
    sha256sum --check --strict
python3 tests/check-arm64-elf.py "$binary" > /dev/null

# Pin the reviewed supervisor and specialize only staging names and binary identity.
printf '%s  %s\n' 8caf53a3aefc5a34d7a43a23436f68904de67cb3fa1fbd2168ab517bacce0251 "$template" |
    sha256sum --check --strict
mkdir -- "$bundle"
install -d "$bundle"/{arm64,fixtures,docs/qa}
install -m 700 "$binary" "$bundle/arm64/"
install -m 600 "tests/fixtures/zml-06e/$fixture" "$bundle/fixtures/"
sed -e 's/zml-06c/zml-06e/g' -e 's/ZML-06C/ZML-06E/g' \
    -e "s/^sha=.*/sha=$arm_sha/" -e "s/455992:1/$arm_size:1/" \
    "$template" > "$bundle/zml-06e-qa.sh"
bash -n "$bundle/zml-06e-qa.sh"
printf '%s  %s\n' "$supervisor_sha" "$bundle/zml-06e-qa.sh" | sha256sum --check --strict
python3 tests/qa/zml-06c/test-supervisor.py --configuration "$build"

install -m 600 docs/{BUILD,HARDWARE_SAFETY,LAB-SESSIONS,SESSION-EXPLORER,SESSION-RUNTIME,MODULE-MOCKS,MODULE-MOCKS-07CD}.md "$bundle/docs/"
install -m 600 docs/qa/SESSION-CONFIGURATION-OWNER-QA.md "$bundle/docs/qa/"
printf '%s\n' "$candidate" > "$bundle/CANDIDATE"
ppm=$(mktemp -d "$build/ppm.XXXXXXXX")
"$build/debug/zml-ui-tests" --screenshots "$ppm"
frames=("$ppm/"*-config-*.ppm)
[[ ${#frames[@]} == 54 ]]
zip -q -X -j "$bundle/zml-06e-screenshots.zip" "${frames[@]}"
unzip -tq "$bundle/zml-06e-screenshots.zip"
(
    cd -- "$bundle"
    printf '%s  arm64/zero-module-lab\n' "$arm_sha" | sha256sum --check --strict
    sha256sum CANDIDATE arm64/zero-module-lab zml-06e-qa.sh "fixtures/$fixture" \
        docs/*.md docs/qa/*.md zml-06e-screenshots.zip > SHA256SUMS
    sha256sum --check --strict SHA256SUMS
    zip -q -X -r "$archive" CANDIDATE SHA256SUMS arm64 zml-06e-qa.sh fixtures docs zml-06e-screenshots.zip
)
unzip -tq "$archive"
verify=$(mktemp -d "$build/unpacked.XXXXXXXX")
unzip -q "$archive" -d "$verify"
(
    cd -- "$verify"
    sha256sum --check --strict SHA256SUMS
    [[ $(cat CANDIDATE) == "$candidate" && -x arm64/zero-module-lab ]]
    cmp "$binary" arm64/zero-module-lab
)
diff -qr "$bundle" "$verify"
printf 'Owner QA bundle: %s\n' "$archive"

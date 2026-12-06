#!/usr/bin/env bash
# zork-I-II-III-ps5 - Build the native app and pack it as a .ffpfsc image.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# We don't vendor any third-party code: the pinned ps5-native-app-boilerplate
# in $DEPS_DIR is copied into build/app-stage, its demo sources and sce_sys are
# replaced with ours (plus the generated headers), and its own pipeline does
# the rest:
#   compile -> link with SCE dynamic tables -> fake-sign eboot.bin
#   -> add clean-room sce_module/libc.prx and assets/licenses -> MkPFS -> .ffpfsc
#
# Outputs:
#   output/<TITLE_ID>/          app folder (for /data/homebrew via FTP)
#   output/<TITLE_ID>.ffpfsc    compressed PFS image for ShadowMountPlus

set -euo pipefail

repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
deps=$(cd -- "${DEPS_DIR:-"$repo/../deps"}" && pwd)
bp="$deps/ps5-native-app-boilerplate"
sdk="$deps/ps5-payload-sdk"
cache="$deps/boilerplate-cache"
stage="$repo/build/app-stage"
gen="$repo/build/gen"
output="$repo/output"

[[ -d $bp && -x $sdk/bin/prospero-clang && -f $gen/zork_stories.h && -f $gen/card_art.h ]] || {
    echo "dependencies or generated headers missing: run 'make deps'" >&2
    exit 2
}

title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' \
    "$repo/app/sce_sys/param.json")

# The boilerplate's PS5 compiler wrapper wants Clang 18 (its validated target).
if [[ -z ${PS5_CLANG:-} ]]; then
    PS5_CLANG=$(command -v clang-18 || true)
fi
[[ -n $PS5_CLANG ]] || {
    echo "clang-18 not found (sudo apt install clang-18 lld-18), or set PS5_CLANG" >&2
    exit 2
}
export PS5_CLANG

echo "==> Staging the native app build in $stage"
rm -rf -- "$stage"
mkdir -p "$stage"
tar -C "$bp" --exclude=./.git --exclude=./.deps --exclude=./build --exclude=./dist \
    --exclude=./src --exclude=./sce_sys --exclude=./assets --exclude=./tests \
    -cf - . | tar -C "$stage" -xf -

mkdir -p "$stage/src" "$stage/sce_sys"
cp "$repo"/src/*.c "$repo"/src/*.h "$gen"/*.h "$stage/src/"
cp "$repo"/app/sce_sys/* "$stage/sce_sys/"

# The licenses travel with the app (the boilerplate copies assets/ into it):
# the MIT notice must accompany every copy of the Zork story files.
mkdir -p "$stage/assets/licenses"
for n in 1 2 3; do
    cp "$deps/zork$n/LICENSE" "$stage/assets/licenses/zork$n-MIT.txt"
done
cp "$repo/LICENSE" "$stage/assets/licenses/zork-I-II-III-ps5-GPL-3.0.txt"
cp "$repo/NOTICE.md" "$stage/assets/licenses/NOTICE.md"

# The boilerplate only accepts PPSA##### title IDs; homebrew conventionally
# uses a FAKE##### ID so it never collides with a real title. Relax the check
# to any four letters + five digits in the staged copy (deps stay pristine).
sed -i -E 's/PPSA\\d\{5\}/[A-Z]{4}\\d{5}/g' "$stage"/tools/*.sh
grep -q 'PPSA\\d' "$stage"/tools/*.sh && {
    echo "failed to relax the boilerplate titleId check" >&2
    exit 1
}

# The SDK has no link stub for libSceCommonDialog, which the system text box
# needs. Give the boilerplate a view of the SDK made of links to the pinned
# one plus that stub (app/stubs/), so the SDK in $DEPS_DIR stays pristine.
overlay="$repo/build/sdk-overlay"
rm -rf -- "$overlay"
mkdir -p "$overlay/target/lib"
for entry in "$sdk"/*; do
    [[ $(basename "$entry") == target ]] || ln -s "$entry" "$overlay/"
done
for entry in "$sdk"/target/*; do
    [[ $(basename "$entry") == lib ]] || ln -s "$entry" "$overlay/target/"
done
ln -s "$sdk"/target/lib/* "$overlay/target/lib/"
"$sdk/bin/prospero-clang" -O2 -fPIC -c "$repo/app/stubs/libSceCommonDialog.c" \
    -o "$repo/build/libSceCommonDialog.o"
"$sdk/bin/prospero-lld" --shared -soname libSceCommonDialog.sprx \
    -o "$overlay/target/lib/libSceCommonDialog.so" "$repo/build/libSceCommonDialog.o"

# Keep downloads/caches out of the repo: reuse the pinned SDK (through the
# overlay) and share the boilerplate's zlib/MkPFS caches across builds.
mkdir -p "$cache/native"
ln -sfn "$overlay" "$cache/native/ps5-payload-sdk"
ln -sfn "$cache" "$stage/.deps"

echo "==> Building $title_id.ffpfsc"
make -C "$stage" ffpfsc

# Refuse to ship an eboot the console would not start (see check-eboot.py).
python3 "$repo/scripts/check-eboot.py" "$stage/build/llvm-pie.elf" "$stage/build/eboot.elf"

mkdir -p "$output"
rm -rf -- "${output:?}/$title_id" "$output/$title_id.ffpfsc"
cp -a "$stage/dist/$title_id" "$output/$title_id"
cp "$stage/dist/$title_id.ffpfsc" "$output/$title_id.ffpfsc"

echo
echo "App folder: output/$title_id/"
echo "FFPFSC:     output/$title_id.ffpfsc"

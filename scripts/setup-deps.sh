#!/usr/bin/env bash
# zork-I-II-III-ps5 - Fetch third-party dependencies OUTSIDE this repository.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Everything downloaded goes to $DEPS_DIR (default: ../deps next to the repo),
# so the repository only ever contains our own sources.
#
#   ps5-payload-sdk/              PS5 payload SDK v0.42 (prebuilt, pinned)
#   ps5-native-app-boilerplate/   native app builder + packaging (pinned)
#   boilerplate-cache/            caches used by the boilerplate (zlib, MkPFS)
#   zork1/ zork2/ zork3/          Infocom's Zork I, II, III sources + compiled stories (MIT, pinned)
#   font8x8/                      8x8 bitmap font (public domain, pinned)

set -euo pipefail

repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
deps=${DEPS_DIR:-"$repo/../deps"}
mkdir -p "$deps"
deps=$(cd -- "$deps" && pwd)

sdk_version=v0.42
sdk_url="https://github.com/ps5-payload-dev/sdk/releases/download/$sdk_version/ps5-payload-sdk.zip"
sdk_hash=8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da

# Extract a zip keeping unix permissions and symlinks (works without unzip).
extract_zip() {
    python3 -I - "$1" "$2" <<'PY'
import os, stat, sys, zipfile
archive, dest = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(archive) as z:
    for info in z.infolist():
        mode = info.external_attr >> 16
        path = os.path.realpath(os.path.join(dest, info.filename))
        if not path.startswith(os.path.realpath(dest) + os.sep):
            raise SystemExit(f"unsafe path in archive: {info.filename}")
        if info.is_dir():
            os.makedirs(path, exist_ok=True)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if stat.S_ISLNK(mode):
            if os.path.lexists(path):
                os.remove(path)
            os.symlink(z.read(info).decode(), path)
        else:
            with open(path, "wb") as out:
                out.write(z.read(info))
            if mode:
                os.chmod(path, mode & 0o777)
PY
}

# Shallow-fetch a git repository at an exact commit.
pinned_checkout() { # <dir> <url> <rev>
    local dir=$1 url=$2 rev=$3
    if [[ ! -d $dir/.git ]]; then
        echo "==> Cloning $url"
        git init --quiet "$dir"
        git -C "$dir" remote add origin "$url"
    fi
    if [[ $(git -C "$dir" rev-parse HEAD 2>/dev/null || true) != "$rev" ]]; then
        git -C "$dir" fetch --quiet --depth 1 origin "$rev"
        git -C "$dir" checkout --quiet --detach FETCH_HEAD
    fi
}

# ---- PS5 payload SDK -------------------------------------------------------
sdk="$deps/ps5-payload-sdk"
if [[ ! -f $sdk/.version || $(<"$sdk/.version") != "$sdk_version" ]]; then
    echo "==> Downloading ps5-payload-sdk $sdk_version"
    zip="$deps/ps5-payload-sdk-$sdk_version.zip"
    if [[ ! -f $zip ]]; then
        wget -q "$sdk_url" -O "$zip.part"
        mv "$zip.part" "$zip"
    fi
    echo "$sdk_hash  $zip" | sha256sum --check --strict --quiet
    rm -rf -- "$sdk"
    extract_zip "$zip" "$deps"
    echo "$sdk_version" > "$sdk/.version"
fi

# ---- sources ---------------------------------------------------------------
pinned_checkout "$deps/ps5-native-app-boilerplate" \
    https://github.com/drakmor/ps5-native-app-boilerplate.git \
    470695e0c557f99ff2df0e36e4df713c5e636526
pinned_checkout "$deps/zork1" \
    https://github.com/historicalsource/zork1.git \
    97b7b3d68c075dd9af7da499c3e9690ada3471fd
pinned_checkout "$deps/zork2" \
    https://github.com/historicalsource/zork2.git \
    3da9661098809788a99cef00f00c865c6c204f96
pinned_checkout "$deps/zork3" \
    https://github.com/historicalsource/zork3.git \
    3ec9ed412b5f3cafe65d83c727d07db1fe4a86a8
pinned_checkout "$deps/font8x8" \
    https://github.com/dhepper/font8x8.git \
    8e279d2d864e79128e96188a6b9526cfa3fbfef9
mkdir -p "$deps/boilerplate-cache"

echo "Dependencies ready in $deps"

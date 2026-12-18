#!/usr/bin/env bash
# Inject game data into an already-built, signed MikuPan APK.
#
# The files are appended to assets/binary/ INSIDE the APK as STORED (uncompressed)
# entries so the runtime can map each of them by byte range through
# AAsset_openFileDescriptor (see MikuPan_AndroidAssetsDataFolder()).
#
# Usage:
#   tools/inject_assets_binary.sh <base.apk> <game_dir> <keystore> [out.apk]
#
#   base.apk    signed APK produced by `cmake --build build-android --target MikuPan-apk`
#   game_dir    folder that contains IMG_HD.BIN and IMG_BD.BIN (Xbox game data);
#               any other files placed there are bundled too
#   keystore    signing keystore (store/key password: android, alias androiddebugkey).
#               Use the repo's mikupan-debug.keystore to keep the same signature.
#   out.apk     output path (default: <base>-game.apk)
#
# Requires: 7z (p7zip), zipalign and apksigner on PATH. Set ZIPALIGN / APKSIGNER
# env vars to point at the Android build-tools binaries if they are not on PATH.
set -euo pipefail

base=${1:?usage: inject_assets_binary.sh <base.apk> <game_dir> <keystore> [out.apk]}
gamedir=${2:?missing game_dir}
keystore=${3:?missing keystore}
out=${4:-${base%.apk}-game.apk}

[ -f "$base" ] || { echo "base APK not found: $base" >&2; exit 1; }
[ -d "$gamedir" ] || { echo "game_dir not found: $gamedir" >&2; exit 1; }
[ -f "$keystore" ] || { echo "keystore not found: $keystore" >&2; exit 1; }
[ -f "$gamedir/IMG_HD.BIN" ] || echo "warning: $gamedir/IMG_HD.BIN missing (runtime expects IMG_HD.BIN + IMG_BD.BIN)" >&2
[ -f "$gamedir/IMG_BD.BIN" ] || echo "warning: $gamedir/IMG_BD.BIN missing" >&2

ZIPALIGN=${ZIPALIGN:-zipalign}
APKSIGNER=${APKSIGNER:-apksigner}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "==> staging game data under assets/binary/ (stored)"
mkdir -p "$work/assets/binary"
cp -a "$gamedir/." "$work/assets/binary/"

echo "==> appending to APK (7z -mx=0 keeps entries uncompressed)"
cp -a "$base" "$work/unaligned.apk"
( cd "$work" && 7z a -tzip -mx=0 "$work/unaligned.apk" "assets/binary" >/dev/null )

echo "==> zipalign"
"$ZIPALIGN" -p -f 4 "$work/unaligned.apk" "$work/aligned.apk"

echo "==> signing with $keystore"
"$APKSIGNER" sign --ks "$keystore" --ks-pass pass:android --key-pass pass:android \
    --ks-key-alias androiddebugkey --out "$out" "$work/aligned.apk"
"$APKSIGNER" verify --verbose "$out"

echo "==> done: $out ($(stat -c %s "$out" 2>/dev/null || stat -f %z "$out") bytes)"

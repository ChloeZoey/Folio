#!/usr/bin/env bash
# Screenshot the app in Azahar for visual checks.
#   tools/shot.sh <out.png> [scene] [seconds]
# `scene` is passed as AUTOOPEN (see source/core/DebugOpen.cpp); the debug
# build is cleaned afterwards so normal builds are unaffected.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$1"; scene="${2:-}"; secs="${3:-8}"
if [[ -n "$scene" ]]; then ./build.sh clean >/dev/null; ./build.sh AUTOOPEN="$scene" 2>&1 | grep -E "error:|warning:" || true; fi
# Only emulators started by this script use -w, so cleanup never touches
# one the user opened with run.sh.
close_emulator() {
  pkill -KILL -f "^azahar -w .*PocketOS.3dsx" 2>/dev/null || true
  pkill -KILL -f "azahar-launcher -w .*PocketOS.3dsx" 2>/dev/null || true
}
trap close_emulator EXIT
flatpak run org.azahar_emu.Azahar -w "$PWD/PocketOS.3dsx" >/dev/null 2>&1 &
sleep "$secs"
spectacle -b -n -a -o "$out" >/dev/null 2>&1 || true
close_emulator
sleep 1
if pgrep -f "^azahar -w .*PocketOS.3dsx" >/dev/null; then echo "WARNING: emulator still running" >&2; fi
if [[ -n "$scene" ]]; then ./build.sh clean >/dev/null; ./build.sh 2>&1 | grep -E "error:|warning:" || true; fi

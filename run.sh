#!/usr/bin/env bash
# Build, then launch in the Azahar emulator (flatpak).
set -euo pipefail
cd "$(dirname "$0")"
./build.sh
exec flatpak run org.azahar_emu.Azahar "$PWD/PocketOS.3dsx"

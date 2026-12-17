#!/usr/bin/env bash
# Fetch the CIA packaging tools (not part of devkitPro) into tools/bin/.
#   makerom    - 3DSGuy/Project_CTR v0.18.4 (official release)
#   bannertool - diasurgical/bannertool 1.2.0 (fork of Steveice10's, Linux build)
#   ctrtool    - 3DSGuy/Project_CTR v1.3.0 (optional, host-only: inspects the .cia)
# makerom and bannertool run inside the devkitarm container (Debian 12,
# glibc 2.36), so they are pinned to releases built against an old enough
# glibc: makerom 0.19.0 and carstene1ns/3ds-bannertool 1.2.x need glibc 2.38.
# ctrtool 1.3.0 needs glibc 2.38 too; it is only run on the host for checks.
# Every archive is checked against the SHA-256 below before it is unpacked.
# Linux x86_64 only. No root needed; nothing is installed outside tools/bin/.
# Usage: tools/get_cia_tools.sh     (re-run is a no-op once the tools are there)
set -euo pipefail
cd "$(dirname "$0")"
BIN="$PWD/bin"

# name | url | sha256 | path of the binary inside the archive
TOOLS=(
  "makerom|https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18.4/makerom-v0.18.4-ubuntu_x86_64.zip|dd596854718c195c6e3229286be485b122921715555af8ae5cf8e9a465d9f970|makerom"
  "ctrtool|https://github.com/3DSGuy/Project_CTR/releases/download/ctrtool-v1.3.0/ctrtool-v1.3.0-ubuntu_x86_64.zip|f553194b0ab2b539457160231cf5651c554e148f17ec960fae63424e82582aa8|ctrtool"
  "bannertool|https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip|69768596f836acb3e3aeaa66e47c6ba560dde813c6dfcd33c8afc25fe29b7524|linux-x86_64/bannertool"
)

mkdir -p "$BIN"
for t in "${TOOLS[@]}"; do
  IFS='|' read -r name url sum inner <<<"$t"
  stamp="$BIN/.$name.sha256"
  if [[ -x "$BIN/$name" && -f "$stamp" && "$(cat "$stamp")" == "$sum" ]]; then
    echo "$name: up to date"
    continue
  fi
  # Each download goes into its own fresh, empty directory.
  work="$(mktemp -d)"
  trap 'rm -rf "$work"' EXIT
  archive="$work/${url##*/}"
  echo "$name: downloading ${url##*/}"
  curl -fsSL --proto '=https' -o "$archive" "$url"
  echo "$sum  $archive" | sha256sum -c --quiet - || { echo "$name: CHECKSUM MISMATCH, aborting" >&2; exit 1; }
  mkdir "$work/x"
  case "$archive" in
    *.zip)    unzip -q "$archive" "$inner" -d "$work/x" ;;
    *.tar.gz) tar -xzf "$archive" -C "$work/x" --no-same-owner "$inner" ;;
  esac
  install -m 0755 "$work/x/$inner" "$BIN/$name"
  echo "$sum" >"$stamp"
  rm -rf "$work"
  trap - EXIT
done
echo "tools in $BIN"

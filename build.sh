#!/usr/bin/env bash
# Build PocketOS inside the official devkitPro container (no host toolchain needed).
# Usage: ./build.sh            -> builds PocketOS.3dsx
#        ./build.sh clean      -> any make target/args are passed through
#        ./build.sh shell      -> interactive shell in the toolchain container
set -euo pipefail
IMAGE="docker.io/devkitpro/devkitarm:latest"
cd "$(dirname "$0")"

if ! podman image exists "$IMAGE"; then
  podman pull "$IMAGE"
fi

if [[ "${1:-}" == "shell" ]]; then
  exec podman run --rm -it -v "$PWD":/project:Z -w /project "$IMAGE" bash
fi

exec podman run --rm -v "$PWD":/project:Z -w /project "$IMAGE" \
  make -j"$(nproc)" "$@"

#!/usr/bin/env bash
# Build Folio inside the official devkitPro container (no host toolchain needed).
# Usage: ./build.sh            -> builds Folio.3dsx
#        ./build.sh clean      -> any make target/args are passed through
#        ./build.sh cia        -> also packages Folio.cia (fetches makerom and
#                                 bannertool into tools/bin/ on first use)
#        ./build.sh shell      -> interactive shell in the toolchain container
set -euo pipefail
IMAGE="docker.io/devkitpro/devkitarm:latest"
cd "$(dirname "$0")"

if ! podman image exists "$IMAGE"; then
  podman pull "$IMAGE"
fi

# The CIA tools are not part of devkitPro: tools/get_cia_tools.sh pins and
# checksums them into tools/bin/, which is mounted read-only on the PATH.
if [[ " $* " == *" cia "* ]]; then
  tools/get_cia_tools.sh >/dev/null
fi
RUN=(podman run --rm -v "$PWD":/project:z -w /project)
if [[ -d tools/bin ]]; then
  RUN+=(-v "$PWD/tools/bin":/opt/ciatools:ro,z -e PATH="/opt/ciatools:/opt/devkitpro/tools/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin")
fi

if [[ "${1:-}" == "shell" ]]; then
  exec "${RUN[@]}" -it "$IMAGE" bash
fi

exec "${RUN[@]}" "$IMAGE" make -j"$(nproc)" "$@"

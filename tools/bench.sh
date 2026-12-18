#!/usr/bin/env bash
# Stress benchmark: generates a heavy user's data (500 notes, 300 scribbles,
# 730 journal entries, 3,000 expenses, 1,000 contacts, 1,500 events...) in a
# temporary folder and times loading, saving, encryption and the per-screen
# work on the PC. See tests/bench/bench.cpp. Runs in the devkitPro container
# (it has a PC compiler; jansson and mbedtls are installed there for the run).
set -euo pipefail
cd "$(dirname "$0")/.."
IMAGE="docker.io/devkitpro/devkitarm:latest"
exec podman run --rm -v "$PWD":/project:z -w /project "$IMAGE" bash -c '
set -e
apt-get update -qq >/dev/null 2>&1 && apt-get install -y -qq libjansson-dev libmbedtls-dev >/dev/null 2>&1
out=$(mktemp -d)
g++ -std=c++17 -O2 -DFOLIO_BENCH -Wall -Wextra -Wno-unused-parameter -Itests/bench/stubs -Itests/stubs -Isource -o "$out/bench" \
  tests/bench/bench.cpp tests/bench/host_env.cpp source/apps/StressData.cpp \
  source/apps/DataStores.cpp source/apps/JournalStore.cpp source/apps/ListStore.cpp source/apps/ExpenseStore.cpp \
  source/apps/FindSearch.cpp \
  source/apps/ExpenseMath.cpp source/apps/JournalMath.cpp source/apps/ListMath.cpp source/apps/TrackerMath.cpp \
  source/core/Json.cpp source/core/PrivateStore.cpp source/core/Crypto.cpp source/core/Backup.cpp source/core/Date.cpp \
  source/core/AppVault.cpp source/apps/VaultFile.cpp \
  -ljansson -lmbedcrypto
mkdir -p "$out/data"
BENCH_ROOT="$out/data" "$out/bench" "$@"
' bench "$@"

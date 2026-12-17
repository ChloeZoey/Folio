#!/usr/bin/env bash
# Compile and run host-side unit tests (pure logic, no 3DS APIs) with the PC's g++.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
g++ -std=c++17 -Wall -Wextra -Isource tests/calc_test.cpp source/apps/CalcEngine.cpp -o "$out/calc_test"
"$out/calc_test"

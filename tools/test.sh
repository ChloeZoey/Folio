#!/usr/bin/env bash
# Compile and run host-side unit tests (pure logic, no 3DS APIs) with the PC's g++.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
CXX="g++ -std=c++17 -Wall -Wextra"
$CXX -Isource tests/calc_test.cpp source/apps/CalcEngine.cpp -o "$out/calc_test"
"$out/calc_test"
# tests/stubs comes first so core/Clock.hpp resolves to the host stub.
$CXX -Itests/stubs -Isource tests/date_test.cpp source/core/Date.cpp -o "$out/date_test"
"$out/date_test"
$CXX -Isource tests/synth_test.cpp source/core/Synth.cpp -o "$out/synth_test"
"$out/synth_test"
$CXX -Isource tests/pomodoro_test.cpp source/apps/Pomodoro.cpp -o "$out/pomodoro_test"
"$out/pomodoro_test"
$CXX -Itests/stubs -Isource tests/tracker_test.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/tracker_test"
"$out/tracker_test"
$CXX -O2 -Isource tests/handwriting_test.cpp source/hw/Handwriting.cpp -o "$out/handwriting_test"
"$out/handwriting_test"
$CXX -Isource tests/level_test.cpp source/apps/LevelMath.cpp -o "$out/level_test"
"$out/level_test"
$CXX -Isource tests/memo_test.cpp source/apps/MemoFormat.cpp -o "$out/memo_test"
"$out/memo_test"
$CXX -Isource tests/apporder_test.cpp source/apps/AppOrderMath.cpp -o "$out/apporder_test"
"$out/apporder_test"
$CXX -Itests/stubs -Isource tests/calcmodes_test.cpp source/apps/CalcModes.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/calcmodes_test"
"$out/calcmodes_test"

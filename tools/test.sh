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
$CXX -Itests/stubs -Isource tests/journal_test.cpp source/apps/JournalMath.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/journal_test"
"$out/journal_test"
$CXX -Isource tests/lists_test.cpp source/apps/ListMath.cpp -o "$out/lists_test"
"$out/lists_test"
$CXX -Itests/stubs -Isource tests/expense_test.cpp source/apps/ExpenseMath.cpp source/core/Date.cpp -o "$out/expense_test"
"$out/expense_test"
$CXX -Itests/stubs -Isource tests/calcmodes_test.cpp source/apps/CalcModes.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/calcmodes_test"
"$out/calcmodes_test"
$CXX -Itests/stubs -Isource tests/glance_test.cpp source/apps/GlanceMath.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/glance_test"
"$out/glance_test"
$CXX -Itests/stubs -Isource tests/transfer_test.cpp source/apps/TransferMath.cpp source/core/Date.cpp -o "$out/transfer_test"
"$out/transfer_test"
$CXX -O2 -Isource tests/vault_test.cpp source/apps/VaultMath.cpp -o "$out/vault_test"
"$out/vault_test"
# The vault file format needs OpenSSL's libcrypto as a stand-in for mbedtls.
if echo 'int main(){}' | g++ -x c++ - -lcrypto -o "$out/has_crypto" 2>/dev/null; then
  $CXX -Isource tests/vaultfile_test.cpp source/apps/VaultFile.cpp -lcrypto -o "$out/vaultfile_test"
  "$out/vaultfile_test"
else
  echo "vaultfile_test: skipped (needs OpenSSL's libcrypto, e.g. openssl-devel / libssl-dev)"
fi
BEAM="source/beam/Crc.cpp source/beam/Frame.cpp source/beam/Item.cpp source/beam/MiniJson.cpp source/apps/TransferMath.cpp source/apps/ListMath.cpp source/core/Date.cpp"
$CXX -Itests/stubs -Isource tests/beam_test.cpp $BEAM source/beam/Sha256.cpp source/beam/FolioLink.cpp -o "$out/beam_test"
"$out/beam_test"
$CXX -O1 -Itests/stubs -Isource tests/palm_test.cpp $BEAM source/beam/Irlap.cpp source/beam/Irlmp.cpp source/beam/Ias.cpp \
  source/beam/Tinytp.cpp source/beam/Obex.cpp source/beam/PalmBeam.cpp source/beam/PalmFormats.cpp -o "$out/palm_test"
"$out/palm_test"

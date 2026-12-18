#!/usr/bin/env bash
# Compile and run host-side unit tests (pure logic, no 3DS APIs) with the PC's g++.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
CXX="g++ -std=c++17 -Wall -Wextra"
$CXX -Itests/stubs -Isource tests/consoledefaults_test.cpp source/core/ConsoleDefaults.cpp source/core/Date.cpp -o "$out/consoledefaults_test"
"$out/consoledefaults_test"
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
# Compressed voice memos: the codec wrapper needs the PC's libopus (any 1.x;
# its headers are in tests/stubs/opus, copied from the devkitPro portlib).
olib=""
for l in -lopus -l:libopus.so.0; do
  if echo 'int main(){}' | g++ -x c++ - $l -o "$out/has_opus" 2>/dev/null; then olib=$l; break; fi
done
if [ -n "$olib" ]; then
  $CXX -O2 -D_GLIBCXX_ASSERTIONS -Itests/stubs -Isource tests/memocodec_test.cpp source/apps/MemoCodec.cpp source/apps/MemoClip.cpp $olib -o "$out/memocodec_test"
  "$out/memocodec_test"
else
  echo "memocodec_test: skipped (needs libopus, e.g. opus / libopus0)"
fi
$CXX -Isource tests/apporder_test.cpp source/apps/AppOrderMath.cpp -o "$out/apporder_test"
$CXX -Isource tests/edit_test.cpp source/ui/EditMath.cpp -o "$out/edit_test"
$CXX -O2 -Isource tests/tuner_test.cpp source/apps/TunerMath.cpp -o "$out/tuner_test"
"$out/tuner_test"
"$out/edit_test"
"$out/apporder_test"
$CXX -Itests/stubs -Isource tests/journal_test.cpp source/apps/JournalMath.cpp source/apps/TrackerMath.cpp source/core/Date.cpp -o "$out/journal_test"
"$out/journal_test"
$CXX -O1 -Isource tests/solitaire_test.cpp source/games/SolitaireLogic.cpp -o "$out/solitaire_test"
"$out/solitaire_test"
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
# Word guess: marking, word lists (reads the blocklist in tools/gen_words5.py), daily word, stats, save file.
$CXX -Isource tests/wordguess_test.cpp source/games/WordGuessLogic.cpp source/beam/MiniJson.cpp -o "$out/wordguess_test"
"$out/wordguess_test"
"$out/vault_test"
# QR codes: quirc and Nayuki's encoder are C (built as C, with the console's
# quirc settings), then the encoder round trip, the camera pipeline, the content
# parsers and the formats. `qr_test --bench` prints the pipeline's numbers.
QUIRC_DEFS="-DQUIRC_MAX_REGIONS=1024 -DQUIRC_FLOAT_TYPE=float -DQUIRC_USE_TGMATH"
for f in quirc decode identify version_db; do
  gcc -O2 -std=gnu11 $QUIRC_DEFS -c "source/third_party/quirc/$f.c" -o "$out/quirc_$f.o"
done
gcc -O2 -std=c11 -c source/third_party/qrcodegen/qrcodegen.c -o "$out/qrcodegen.o"
$CXX -O2 -Itests/stubs -Isource tests/qr_test.cpp source/qr/QrImage.cpp source/qr/QrFormats.cpp \
  source/qr/QrContent.cpp source/apps/VaultMath.cpp source/apps/TransferMath.cpp source/core/Date.cpp \
  "$out"/quirc_*.o "$out/qrcodegen.o" -lm -o "$out/qr_test"
"$out/qr_test"
# The vault file format needs OpenSSL's libcrypto as a stand-in for mbedtls.
has_crypto=false
if echo 'int main(){}' | g++ -x c++ - -lcrypto -o "$out/has_crypto" 2>/dev/null; then
  has_crypto=true
  $CXX -Isource tests/vaultfile_test.cpp source/apps/VaultFile.cpp -lcrypto -o "$out/vaultfile_test"
  "$out/vaultfile_test"
else
  echo "vaultfile_test: skipped (needs OpenSSL's libcrypto, e.g. openssl-devel / libssl-dev)"
fi
BEAM="source/beam/Crc.cpp source/beam/Frame.cpp source/beam/Item.cpp source/beam/NotePad.cpp source/beam/MiniJson.cpp source/apps/TransferMath.cpp source/apps/ListMath.cpp source/core/Date.cpp"
$CXX -Itests/stubs -Isource tests/beam_test.cpp $BEAM source/beam/Sha256.cpp source/beam/FolioLink.cpp -o "$out/beam_test"
"$out/beam_test"
$CXX -O1 -Itests/stubs -Isource tests/palm_test.cpp $BEAM source/beam/Irlap.cpp source/beam/Irlmp.cpp source/beam/Ias.cpp \
  source/beam/Tinytp.cpp source/beam/Obex.cpp source/beam/PalmBeam.cpp source/beam/PalmFormats.cpp -o "$out/palm_test"
"$out/palm_test"
# Wi-Fi Transfer's import (contacts and calendar files, uploads) and scribble PNGs.
$CXX -O1 -Itests/stubs -Isource tests/import_test.cpp $BEAM source/beam/Obex.cpp source/beam/PalmFormats.cpp \
  source/apps/TransferImport.cpp source/apps/TransferImage.cpp -o "$out/import_test"
"$out/import_test"
# Wiping secrets (a vault unlocked, edited, saved and locked leaves nothing in
# freed or live heap memory): needs libcrypto and jansson. If jansson's headers
# aren't installed (jansson-devel / libjansson-dev), JANSSON_INCLUDE=<dir with
# jansson.h> works with just the library (libjansson.so.4).
jinc=${JANSSON_INCLUDE:+-I$JANSSON_INCLUDE}
jlib=""
for l in -ljansson -l:libjansson.so.4; do
  if echo 'int main(){}' | g++ -x c++ - $l -o "$out/has_jansson" 2>/dev/null; then jlib=$l; break; fi
done
if $has_crypto && [ -n "$jlib" ] && echo '#include <jansson.h>' | g++ -x c++ $jinc -fsyntax-only - 2>/dev/null; then
  # --wrap: the test sees every malloc and free Folio's code makes.
  $CXX -O2 -Isource $jinc tests/wipe_test.cpp source/core/SecureMem.cpp source/apps/VaultFile.cpp \
    source/apps/VaultJson.cpp source/apps/VaultMath.cpp -lcrypto $jlib -Wl,--wrap=malloc,--wrap=free -o "$out/wipe_test"
  "$out/wipe_test"
else
  echo "wipe_test: skipped (needs jansson and OpenSSL's libcrypto; see tools/test.sh)"
fi

# Games: Bricks (physics, levels, saves, replays). `bricks_test --bench` times a step.
$CXX -O2 -Isource tests/bricks_test.cpp source/games/BricksLogic.cpp -o "$out/bricks_test"
"$out/bricks_test"
# Games: Sudoku (generator, solver, grading, game, saves, written digits) and Mines.
$CXX -O2 -Isource tests/sudoku_test.cpp source/games/SudokuLogic.cpp source/games/DigitInk.cpp source/hw/Handwriting.cpp -o "$out/sudoku_test"
"$out/sudoku_test"
$CXX -O2 -Isource tests/mines_test.cpp source/games/MinesLogic.cpp -o "$out/mines_test"
"$out/mines_test"

# The About screen's copy of Folio's own license must match LICENSE.
if cmp -s LICENSE romfs/licenses/folio.txt; then echo "license copy: matches"; else
  echo "license copy: romfs/licenses/folio.txt differs from LICENSE (cp LICENSE romfs/licenses/folio.txt)"; exit 1; fi

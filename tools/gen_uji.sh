#!/usr/bin/env bash
# Rebuilds source/hw/UjiGlyphs.inc, the handwriting recognizer's letter shapes
# from real handwriting, from the UJI Pen Characters (Version 2) dataset
# (CC BY 4.0; credited in source/core/Credits.cpp and romfs/licenses/):
#
#   curl -LO https://archive.ics.uci.edu/static/public/177/uji+pen+characters+version+2.zip
#   unzip uji+pen+characters+version+2.zip        # -> ujipenchars2.txt
#   tools/gen_uji.sh path/to/ujipenchars2.txt [eval-dir]
#
# With eval-dir it also writes the dataset's 20 unseen ("tst") writers as
# recorded-samples files there (uji_chars.txt: single characters, score with
# HWCLASSIFY=1; uji_words*.txt: words made of their characters), to score the
# recognizer with the handwriting test binary: HWSAMPLES=eval-dir/uji_words.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
data=${1:?usage: tools/gen_uji.sh ujipenchars2.txt [eval-dir]}
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -Isource tools/hw_templates.cpp source/hw/Handwriting.cpp -o "$out/hw_templates"
# Up to 6 shapes per character, each standing for at least 8 of the 80 samples.
"$out/hw_templates" "$data" --inc source/hw/UjiGlyphs.inc -k 6 -m 8 ${2:+--eval "$2"}

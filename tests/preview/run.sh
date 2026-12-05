#!/bin/sh
# Draws every screen to SVG (open them in a browser). Host C compiler only.
set -e
cd "$(dirname "$0")"
OUT="${1:-out}"
mkdir -p "$OUT"
cc -O1 -std=gnu11 -Wall -Wno-unused-function -Imock -o "$OUT/preview" preview.c mock_ui.c ../../source/ui_art.c ../../source/queens.c ../../source/lang.c -lm
"$OUT/preview" "$OUT"
ls "$OUT"/*.svg | wc -l | xargs echo SVG files written to "$OUT"

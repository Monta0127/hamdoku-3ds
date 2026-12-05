#!/bin/sh
# Regenerates source/puzzle_bank.h (takes ~1 minute). Host C compiler only.
set -e
cd "$(dirname "$0")/.."
TMP="${TMPDIR:-/tmp}/hamdoku-genbank.$$"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT
[ -f source/puzzle_bank.h ] || printf '#include <stdint.h>\nstatic const uint8_t *const QUEENS_BANK_DATA[11]={0};\nstatic const int QUEENS_BANK_COUNT[11]={0};\n' > source/puzzle_bank.h
cc -O2 -std=c99 -Wall -o "$TMP/gen_bank" tools/gen_bank.c tools/queens_gen.c source/queens.c
"$TMP/gen_bank" source/puzzle_bank.h "$@"

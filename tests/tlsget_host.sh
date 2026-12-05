#!/bin/sh
# Builds source/tlsget.c with a host mbedtls (same config as the 3DS build) and
# fetches a URL over real TLS.  Needs tools/build_mbedtls.sh to have run once
# (it leaves the configured source tree in build/mbedtls).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=$(ls -d "$ROOT"/build/mbedtls/mbedtls-* 2>/dev/null | head -1)
[ -n "$SRC" ] || { echo "run tools/build_mbedtls.sh first" >&2; exit 1; }
OUT=$ROOT/build/tlsget_host; mkdir -p "$OUT"
if [ ! -f "$OUT/libmbed.a" ]; then
    for f in "$SRC"/library/*.c; do
        cc -O1 -w -I"$SRC/include" -I"$SRC/library" -c "$f" -o "$OUT/$(basename "${f%.c}").o"
    done
    ar rcs "$OUT/libmbed.a" "$OUT"/*.o
fi
cc -O1 -Wall -I"$ROOT/source" -I"$SRC/include" "$ROOT/tests/tlsget_host.c" "$ROOT/source/tlsget.c" \
   "$ROOT/source/sha.c" "$OUT/libmbed.a" -o "$OUT/tlsget_host"
"$OUT/tlsget_host" "$@"

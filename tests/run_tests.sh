#!/bin/sh
# Host-side tests (no 3DS toolchain needed): hashes, Ed25519, update manifest, Queens engine + puzzle bank.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/hamdoku-tests.$$"
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT
CC="${CC:-cc}"
CFLAGS="-O1 -Wall -Wextra -std=c99"

python3 ../tools/ed25519_ref.py
python3 gen_vectors.py

$CC $CFLAGS -o "$OUT/crypto" test_crypto.c ../source/sha.c ../source/ed25519.c
"$OUT/crypto"

# signed manifest produced by the real release tool
head -c 12345 /dev/urandom > "$OUT/fake.cia"
python3 ../tools/make_update_json.py --cia "$OUT/fake.cia" --version 9.9.9 \
    --url https://example.invalid/hamdoku.cia --notes "ハムスターが増えた\n2行目" --notes-en "More hamsters\nline 2" -o "$OUT/update.json" >/dev/null
# the test expects size 1234567: patch size AND re-sign using the same tool path
python3 - "$OUT" <<'PY'
import sys, os, json, hashlib
sys.path.insert(0, "../tools")
import ed25519_ref as ed
out = sys.argv[1]
d = json.load(open(os.path.join(out, "update.json"), encoding="utf-8"))
d["size"] = 1234567
d["notes"] = "ハムスターが増えた\n2行目"
d["notes_en"] = "More hamsters\nline 2"
seed = bytes.fromhex(open("../keys/update_signing.key").read().strip())
d["sig"] = ed.sign(seed, ("hamdoku|%s|%s|%d" % (d["version"], d["sha256"], d["size"])).encode()).hex()
json.dump(d, open(os.path.join(out, "update.json"), "w", encoding="utf-8"), ensure_ascii=True, indent=1)
PY
$CC $CFLAGS -o "$OUT/manifest" test_manifest.c ../source/manifest.c ../source/ed25519.c ../source/sha.c
"$OUT/manifest" "$OUT/update.json"

$CC $CFLAGS -o "$OUT/queens" test_queens.c queens_gen.c duo_solver.c ../source/queens.c
"$OUT/queens"

mkdir -p "$OUT/save"
$CC $CFLAGS -DDATA_DIR=\"$OUT/save\" -o "$OUT/save_test" test_save.c ../source/save.c ../source/queens.c
"$OUT/save_test"

$CC $CFLAGS -o "$OUT/synth" test_synth.c ../source/synth.c -lm
"$OUT/synth"
echo "ALL HOST TESTS PASSED"

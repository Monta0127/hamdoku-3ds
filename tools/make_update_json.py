#!/usr/bin/env python3
"""Create a signed update.json for a built CIA.

  python3 tools/make_update_json.py --cia out/hamdoku.cia --version 1.0.1 \
      --url https://github.com/USER/REPO/releases/download/v1.0.1/hamdoku.cia \
      --notes "不具合の修正" --notes-en "Bug fixes" -o out/update.json
"""
import argparse, hashlib, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ed25519_ref as ed

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cia", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--url", required=True)
    ap.add_argument("--notes", default="", help="release notes (Japanese)")
    ap.add_argument("--notes-en", default="", help="release notes (English, shown when the app is set to English)")
    ap.add_argument("--key", default=os.path.join(HERE, "..", "keys", "update_signing.key"))
    ap.add_argument("-o", "--output", default="update.json")
    a = ap.parse_args()

    data = open(a.cia, "rb").read()
    sha = hashlib.sha256(data).hexdigest()
    seed = bytes.fromhex(open(a.key).read().strip())
    msg = ("hamdoku|%s|%s|%d" % (a.version, sha, len(data))).encode()
    sig = ed.sign(seed, msg).hex()
    doc = {"version": a.version, "cia_url": a.url, "sha256": sha, "size": len(data),
           "notes": a.notes, "notes_en": a.notes_en, "sig": sig}
    with open(a.output, "w", encoding="utf-8") as f:
        json.dump(doc, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print("wrote %s (version %s, %d bytes, sha256 %s...)" % (a.output, a.version, len(data), sha[:12]))

main()

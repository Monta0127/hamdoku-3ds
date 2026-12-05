#!/usr/bin/env python3
"""Give the Japanese slot of an SMDH its own text (smdhtool/bannertool fill all 16
language slots with one string). Usage: patch_smdh.py FILE SHORT LONG PUBLISHER
Layout: 'SMDH', u16 version, u16 reserved, then 16 x (short 0x80 B, long 0x100 B,
publisher 0x80 B), all UTF-16LE. Slot 0 is Japanese."""
import sys

def main():
    path, short, long_, pub = sys.argv[1:5]
    data = bytearray(open(path, 'rb').read())
    if data[:4] != b'SMDH':
        sys.exit('%s is not an SMDH file' % path)
    base = 8  # language slot 0 (Japanese)
    for off, size, text in ((0, 0x80, short), (0x80, 0x100, long_), (0x180, 0x80, pub)):
        raw = text.encode('utf-16-le')
        if len(raw) > size - 2:
            sys.exit('text too long: %r' % text)
        data[base + off: base + off + size] = raw + b'\0' * (size - len(raw))
    open(path, 'wb').write(data)

main()

#!/usr/bin/env python3
"""Print title id and title version (as stored in the TMD) of a .cia."""
import struct, sys
def info(path):
    d = open(path, 'rb').read()
    hdr, _typ, _ver, cert, tik, tmd, _meta, _content = struct.unpack('<IHHIIIIQ', d[:32])
    al = lambda x: (x + 63) & ~63
    t = d[al(hdr) + al(cert) + al(tik):][:tmd]
    sig = {0x10000: 0x23c, 0x10001: 0x13c, 0x10002: 0x7c, 0x10003: 0x23c, 0x10004: 0x13c, 0x10005: 0x7c}[struct.unpack('>I', t[:4])[0]]
    b = t[4 + sig:]
    v = struct.unpack('>H', b[0x9c:0x9e])[0]
    return b[0x4c:0x54].hex(), v
for p in sys.argv[1:]:
    tid, v = info(p)
    print('%s  title_id=%s  title_version=%d (%d.%d.%d)' % (p, tid, v, v >> 10, (v >> 4) & 63, v & 15))

#!/usr/bin/env python3
"""Rebuild IMEM images from a FF7_DIAG+FF7_IMEMDUMP Dolphin log ("IMEMD <sig> <off> <8 words>" lines).
usage: imem_extract.py dolphin.log OUTDIR   -> OUTDIR/imem_<sig>.bin (4096 bytes each). Output goes under work/, never into git."""
import os, re, sys
log, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
img = {}
for ln in open(log, errors='replace'):
    m = re.search(r'IMEMD ([0-9a-f]{8}) ([0-9a-f]{3}) ([0-9a-f]{64})', ln)
    if m: img.setdefault(m.group(1), {})[int(m.group(2), 16)] = bytes.fromhex(m.group(3))
for sig, d in sorted(img.items()):
    if len(d) != 128: print('incomplete', sig, len(d)); continue
    open(os.path.join(out, 'imem_%s.bin' % sig), 'wb').write(b''.join(d[o] for o in sorted(d)))
    print('wrote imem_%s.bin' % sig)

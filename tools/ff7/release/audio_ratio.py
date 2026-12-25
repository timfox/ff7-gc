#!/usr/bin/env python3
"""audio_ratio.py LOG...: AI DMA real-time ratio from FF7_DIAG AUDIO lines (audio-v001 method): active window =
first..last buffer with nz>0, ratio = (DMAs in window x len/4 frames / freq) / (tbms span / 1000)."""
import re, sys
for p in sys.argv[1:]:
    rows = []
    for l in open(p, errors='replace'):
        m = re.search(r'AUDIO #(\d+) .*?len=(\d+) .*?f=(\d+) .*?clip=(\d+) .*? nz=(\d+) .*?drop=(\d+) .*?aicb=(\d+) .*?tbms=(\d+)', l)
        if m: rows.append(tuple(int(x) for x in m.groups()))
    act = [r for r in rows if r[4] > 0]
    if len(act) < 2: print(p, 'no active audio window', len(rows)); continue
    a, b = act[0], act[-1]
    frames = (b[0] - a[0]) * b[1] / 4; span = b[7] - a[7]
    if span < 0: span += (1 << 32) // 40500  # 32-bit timebase wrap (tbms = tb / 40500)
    secs = span / 1000
    print(f"{p.split('/')[-1]}: DMAs {a[0]}..{b[0]} over {secs:.1f}s guest-tb, {(b[0]-a[0])/secs:.1f} DMA/s, ratio {frames/b[2]/secs:.2f} x real time, f={b[2]}, clipped samples total {sum(r[3] for r in rows)}, aicb {b[6]}, dropped {rows[-1][5]} B")

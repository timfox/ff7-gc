#!/usr/bin/env python3
"""fps_strip.py OUT.png IMG... : stack the green FPS/VI counter (bottom-left, x40 y428) of each 640x480 capture,
green pixels only (so ROM text under it disappears), 3x scale, with the file name on the left."""
import sys, os
from PIL import Image, ImageDraw
out, imgs = sys.argv[1], sys.argv[2:]
rows = []
for p in imgs:
    im = Image.open(p).convert('RGB').crop((40, 425, 280, 455)); px = im.load(); w, h = im.size
    m = Image.new('L', (w, h), 255); o = m.load()
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            if g > 170 and g - r > 40 and g - b > 40: o[x, y] = 0
    rows.append((os.path.basename(p), m.resize((w * 3, h * 3))))
W = 420 + 240 * 3; H = 90 * len(rows)
canvas = Image.new('L', (W, H), 255); d = ImageDraw.Draw(canvas)
for i, (n, m) in enumerate(rows):
    d.text((4, i * 90 + 40), n, fill=0); canvas.paste(m, (420, i * 90))
canvas.save(out)

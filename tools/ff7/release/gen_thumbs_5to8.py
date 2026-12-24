#!/usr/bin/env python3
"""64x64 RGB565 TPL thumbnails ff7menu_th05..08.tpl (slots 5-8), cropped from the owner's menu background art
(same format/code as menu-bg-v001/ff7style/tools/gen_thumbs.py, which made th01-04)."""
import struct, sys
from PIL import Image
ART = "/home/tim/gc-port/ff7/work/menu-bg-v001/art/art-v002/"
OUT = sys.argv[1]
crops = [("bg04_redxiii", (190, 250, 350, 410)), ("bg06_cid", (290, 190, 460, 360)),
         ("bg07_caitsith", (180, 50, 330, 200)), ("bg08_vincent", (410, 110, 600, 300))]
def tpl565(im):
    w, h = im.size; px = im.load(); data = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            for y in range(4):
                for x in range(4):
                    r, g, b = px[tx + x, ty + y][:3]
                    data += struct.pack(">H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    hdr = struct.pack(">IIII", 0x0020AF30, 1, 0x0C, 0x14) + struct.pack(">I", 0)
    hdr += struct.pack(">HHIIIIIIfBBBB", h, w, 4, 0x40, 1, 1, 1, 1, 0.0, 0, 0, 0, 0)
    return hdr.ljust(0x40, b"\0") + bytes(data)
for i, (n, box) in enumerate(crops, 5):
    full = Image.open(ART + n + "_640x480_v002.png").convert("RGB")
    im = full.crop(box).resize((64, 64), Image.LANCZOS)
    open("%s/ff7menu_th%02d.tpl" % (OUT, i), "wb").write(tpl565(im))
    im.resize((128, 128), Image.NEAREST).save("%s/th%02d_preview.png" % (OUT, i))

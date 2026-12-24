#!/usr/bin/env python3
"""Identify the tiny3d RSP microcode variant in a ROM, a memory dump or an overlay ELF.

usage:
  t3d_identify.py ROM.z64              libdragon ROM (main ELF, LZ4-compressed segments are unpacked)
  t3d_identify.py imem.bin             4 KB IMEM dump (or any RDRAM dump / raw binary)
  t3d_identify.py rsp_tiny3d.elf       tiny3d overlay ELF (build/rsp/rsp_tiny3d.elf of the game's tiny3d checkout);
                                       prints the routine hashes and whether the table already covers them
options:
  --table rsp_hle/t3d_variants_gen.h   variant table to match against (default: the one in this repo)
  -v                                   also list near misses (anchor found, code differs)

Exit status 0 = every routine found in a known variant, 1 = partly, 2 = nothing recognized.
To add a new variant: get its rsp_tiny3d.elf, then
  tools/t3d/t3d_variants.py --merge rsp_hle/t3d_variants_gen.h --policy tools/t3d/t3d_policy.json -o rsp_hle/t3d_variants_gen.h NEW.elf=label
(see tools/t3d/README.md)."""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import t3d_sig as S
HERE = os.path.dirname(os.path.abspath(__file__))

def load_table(path):
    txt = open(path).read(); cls = {}
    for k in S.ROUTINES:
        m = re.search(r't3d_cls_%s\[\] = \{(.*?)\n\};' % k, txt, re.S)
        L = []
        for l in (m.group(1).split('\n') if m else []):
            q = re.match(r'\s*\{ 0x([0-9a-f]+)u, (\d+), 0x([0-9a-f]+), 0x([0-9a-f]+), 0x([0-9a-f]+)u, (\d+), \{ ([^}]*) \} \}, /\* (\S+) first (\S+) (\S*)', l)
            if q: L.append(dict(nhash=int(q[1], 16), nwords=int(q[2]), arel=int(q[3], 16), erel=int(q[4], 16), aword=int(q[5], 16), flags=int(q[6]), name=q[8], first=q[9], date=q[10]))
        cls[k] = L
    vers = [(m[1], [int(x) for x in m[2].split(',')]) for m in re.finditer(r'\{ "([^"]+)", \{ ([-\d, ]+) \} \}', txt)]
    return cls, vers

def lz4_block(src, outlen):
    out = bytearray(); i = 0; n = len(src)
    while i < n and len(out) < outlen:
        t = src[i]; i += 1; ll = t >> 4
        if ll == 15:
            while True:
                b = src[i]; i += 1; ll += b
                if b != 255: break
        out += src[i:i + ll]; i += ll
        if i >= n or len(out) >= outlen: break
        off = src[i] | (src[i + 1] << 8); i += 2; ml = t & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255: break
        ml += 4; st = len(out) - off
        if off == 0 or st < 0: raise ValueError('bad lz4 offset')
        for j in range(ml): out.append(out[st + j])
    return bytes(out)

def blobs(path):
    d = open(path, 'rb').read()
    if d[:4] == b'\x7fELF' and path.endswith('.elf'): return [('elf', d)]
    if d[:4] == b'\x37\x80\x40\x12': d = bytes(d[i ^ 1] for i in range(len(d)))  # .v64 byteswap
    out = [('raw', d)]
    for m in re.finditer(rb'\x7fELF\x01\x02', d):  # libdragon main ELF inside the ROM
        e = d[m.start():]
        try:
            phoff, = struct.unpack('>I', e[0x1c:0x20]); phes, phn = struct.unpack('>HH', e[0x2a:0x2e])
            for i in range(phn):
                ty, off, va, pa, fsz, msz, fl, al = struct.unpack('>8I', e[phoff + i * phes:phoff + i * phes + 32])
                if ty != 1 or fsz == 0: continue
                seg = e[off:off + fsz]
                if fsz < msz:
                    try: seg = lz4_block(seg, msz)
                    except Exception: pass
                out.append(('elf@%x seg%d va=%08x' % (m.start(), i, va), seg))
        except struct.error: pass
    return out

def scan(data, cls):
    """find every known routine variant in data (image start unknown: try 8-aligned starts)"""
    hits, near = [], []
    wd = {}
    for k in S.ROUTINES:
        for i, c in enumerate(cls[k]): wd.setdefault(c['aword'], []).append((k, i, c))
    for p in range(0, len(data) - 3, 4):
        w = struct.unpack('>I', data[p:p + 4])[0]
        for k, i, c in wd.get(w, ()):
            p0 = p - c['arel']; ln = 4 * c['nwords']
            if p0 < 0 or p0 + ln > len(data): continue
            ok = False
            for lo in range(p0 & 7, 0x1000 - ln + 1, 8) if True else ():
                s0 = p0 - lo
                if s0 < 0: break
                img = data[s0:s0 + 0x1000]
                if len(img) < lo + ln: continue
                if S.nhash(img, lo, lo + ln) == c['nhash']: hits.append((k, i, c, p0, lo)); ok = True; break
            if not ok: near.append((k, i, c, p0))
    return hits, near

def main():
    a = sys.argv[1:]; table = os.path.join(HERE, '..', '..', 'rsp_hle', 't3d_variants_gen.h'); verbose = False; files = []
    while a:
        x = a.pop(0)
        if x == '--table': table = a.pop(0)
        elif x == '-v': verbose = True
        else: files.append(x)
    if not files: print(__doc__); return 2
    cls, vers = load_table(table); worst = 0
    for f in files:
        print('==', f)
        found = {}
        for tag, data in blobs(f):
            if tag == 'elf':
                import t3d_variants as V
                r = V.analyse(f)
                for k in S.ROUTINES:
                    if k not in r: print('  %-5s not present' % k); continue
                    m = next((c for c in cls[k] if c['nhash'] == r[k]['nhash']), None)
                    print('  %-5s nhash %08x @%03x-%03x entry %03x: %s' % (k, r[k]['nhash'], r[k]['lo'], r[k]['hi'], r[k]['entry'], ('known ' + m['name'] + ' (first ' + m['first'] + ')') if m else 'NEW (add with t3d_variants.py --merge)'))
                    if m: found[k] = cls[k].index(m)
                continue
            hits, near = scan(data, cls)
            for k, i, c, p0, lo in hits:
                if k not in found:
                    found[k] = i
                    print('  %-5s %s (first %s %s) at IMEM %03x  [%s +0x%x]%s' % (k, c['name'], c['first'], c['date'], lo, tag, p0, '  tri fast path verified' if (k == 'tri' and c['flags'] & 1) else ''))
            if verbose:
                for k, i, c, p0 in near[:20]: print('  near miss: %s anchor of %s at [%s +0x%x], code differs' % (k, c['name'], tag, p0))
        v = [(sum((4 if k in ('tri', 'vtx') else 1) for j, k in enumerate(S.ROUTINES) if found.get(k, -2) == r[j]), n) for n, r in vers]
        v = [x for x in v if x[0]]
        if v:
            best = max(v)[0]; names = [n for s, n in v if s == best]
            print('  tiny3d version(s) with these routines: %s' % ', '.join(names))
        miss = [k for k in ('tri', 'vtx') if k not in found]
        st = 0 if not miss else (1 if found else 2)
        print('  result: %s' % ('recognized' if st == 0 else ('partly recognized, unknown: ' + ', '.join(miss)) if st == 1 else 'unrecognized tiny3d version (or no tiny3d)'))
        worst = max(worst, st)
    return worst

if __name__ == '__main__': sys.exit(main())

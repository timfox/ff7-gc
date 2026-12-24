"""Relocation-normalized signatures of tiny3d RSP routines (shared by t3d_survey/t3d_variants/t3d_identify).
The C mirror is rsp_hle/t3d_match.h (t3d_norm/t3d_hash): keep them identical.
IMEM addresses here are 0..0xFFF (byte offsets); code addresses inside instructions carry 0x1000."""
import struct
ROUTINES = ('tri', 'vtx', 'strip', 'seq')
MASK_RS0 = (0x08, 0x09, 0x0d, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2b)  # addi addiu ori lb lh lw lbu lhu sb sh sw
def s16(x): return x - 0x10000 if x & 0x8000 else x
def norm(w, a, lo, hi):
    """normalize instruction word w at IMEM addr a of a routine occupying [lo, hi)"""
    op = w >> 26; rs = (w >> 21) & 31
    if op in (1, 4, 5, 6, 7):
        t = (a + 4 + (s16(w & 0xFFFF) << 2)) & 0xFFF
        return w if lo <= t < hi else (w & 0xFFFF0000)  # branch out of the routine: target masked
    if op in (2, 3):
        t = (w << 2) & 0xFFC
        return (w & 0xFC000000) | (0x2000000 | (t - lo) >> 2 if lo <= t < hi else 0)
    if op in MASK_RS0 and rs == 0:
        v = w & 0xFFFF
        if 0x1000 <= v < 0x2000 and lo <= (v & 0xFFF) < hi: return (w & 0xFFFF0000) | 0x8000 | ((v & 0xFFF) - lo)
        return w & 0xFFFF0000
    if op == 0x0f: return w & 0xFFFF0000
    if op in (0x32, 0x3a) and rs == 0: return w & 0xFFFFFF80
    return w
def fnv(words):
    h = 2166136261
    for w in words: h = ((h ^ w) * 16777619) & 0xFFFFFFFF   # word-wise FNV-1a
    return h
def words(img, lo, hi): return [struct.unpack('>I', img[a:a + 4])[0] for a in range(lo, hi, 4)]
def nhash(img, lo, hi): return fnv([norm(w, lo + 4 * i, lo, hi) for i, w in enumerate(words(img, lo, hi))])
def ehash(img, lo, hi): return fnv(words(img, lo, hi))
def syms_from_nm(text):
    d = {}
    for l in text.split('\n'):
        p = l.split()
        if len(p) >= 3: d.setdefault(p[2], int(p[0], 16))
    return d
def ranges(s):
    """routine -> (lo, hi, entry) in IMEM byte offsets, from an ELF symbol table (addresses 0x04001xxx)"""
    c = {k: v & 0xFFF for k, v in s.items() if (v & 0xFFFFF000) in (0x04001000, 0xa4001000)}
    r = {}
    if 'RDPQ_Triangle_Send_Async' in c and 'RDPQ_Triangle_Send_End' in c:
        a, e = c['RDPQ_Triangle_Send_Async'], c['RDPQ_Triangle_Send_End']
        nx = min([v for k, v in c.items() if v > e and not k.startswith('LABEL_')] or [e + 0x40])
        r['tri'] = (a, nx, a)
    a = c.get('LOOP_TRAIL', c.get('LOOP_START'))
    if a is not None and 'LOOP_START' in c:
        e = c.get('loadCurrentMVPMat')
        e = e + 4 if e is not None and e > a else min([v for k, v in c.items() if v > a and k.startswith('T3DCmd_')] or [a + 0x100])
        r['vtx'] = (a, e, c['LOOP_START'])
    if 'T3DCmd_TriDraw_Strip' in c and 'STRIP_LOOP_END' in c: r['strip'] = (c['T3DCmd_TriDraw_Strip'], c['STRIP_LOOP_END'] + 8, c['T3DCmd_TriDraw_Strip'])
    if 'T3DCmd_TriDraw_Seq' in c and 'SEQ_LOOP_END' in c: r['seq'] = (c['T3DCmd_TriDraw_Seq'], c['SEQ_LOOP_END'] + 8, c['T3DCmd_TriDraw_Seq'])
    return r
def anchor(img, lo, hi):
    """first word that is position-independent, not a nop and unique inside the routine"""
    ws = words(img, lo, hi)
    for i, w in enumerate(ws):
        if w and norm(w, lo + 4 * i, lo, hi) == w and ws.count(w) == 1 and (w >> 26) not in (1, 2, 3, 4, 5, 6, 7): return 4 * i, w
    return 0, ws[0]
# DMEM / constant parameters of the triangle fast path: (name, symbol or None, opcode, rt, rs) located in the tri routine
TRI_PARAMS = (('TBO', 'RDPQ_TRI_BUFF_OFFSET', 0x25, None, 0), ('TC', 'TRI_COMMAND', 0x23, None, 0), ('SYNC', 'RDPQ_SYNCFULL_ONGOING', 0x24, None, 0),
              ('CUR', 'RDPQ_CURRENT', 0x23, None, 0), ('SENT', 'RDPQ_SENTINEL', 0x23, None, 0), ('BUF', None, 0x09, 19, 23), ('TOG', None, 0x0e, 23, 23))
def tri_params(img, lo, hi, s):
    out = []
    for name, sym, op, rt, rs in TRI_PARAMS:
        want = (s[sym] & 0xFFF) if sym and sym in s else None
        rel = 0xFFFF
        for i, w in enumerate(words(img, lo, hi)):
            if w >> 26 == op and ((w >> 21) & 31) == rs and (rt is None or ((w >> 16) & 31) == rt) and (want is None or (w & 0xFFFF) == want):
                rel = 4 * i; break
        out.append(rel)
    return out

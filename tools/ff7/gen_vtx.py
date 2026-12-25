#!/usr/bin/env python3
"""Pre-decode the tiny3d vertex loop (LOOP_TRAIL..pointLight, IMEM 0x808..0xbb4) into C.
Unlike gen_tri.py there is NO liveness pruning: every instruction keeps its full architectural effect, so the
routine can leave to the interpreter at ANY branch/jump target with exact state (pc stored in ff7_vtx_exitpc).
Vector ALU ops with an inline form use rsp_hle/ff7_tri_ops.h with all outputs live; everything else calls the cxd4 primitive.
usage: gen_vtx.py rsp_tiny3d.elf out.h"""
import os, struct, subprocess, sys, tempfile
elf, out = sys.argv[1], sys.argv[2]
OBJCOPY = os.environ.get('OBJCOPY', 'mips64-elf-objcopy')
BASE, END, ENTRY = 0x1808, 0x1bb8, 0x1814
with tempfile.TemporaryDirectory() as td:
    b = os.path.join(td, 't.bin')
    subprocess.check_call([OBJCOPY, '-O', 'binary', '-j', '.text', elf, b])
    data = open(b, 'rb').read()
W = lambda a: struct.unpack('>I', data[a - 0x1000:a - 0x1000 + 4])[0]
words = {a: W(a) for a in range(BASE, END, 4)}
sig = 0
for a in range(BASE, END, 4): sig = (sig * 31 + words[a]) & 0xFFFFFFFF
s16 = lambda x: x - 0x10000 if x & 0x8000 else x
IN = lambda t: BASE <= t < END
def f(w): return (w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63)
def is_br(w):
    op, rs, rt, rd, sa, fn = f(w)
    return op in (1, 2, 3, 4, 5, 6, 7) or (op == 0 and fn in (8, 9))
delay = {a + 4 for a, w in words.items() if is_br(w)}
labels = set()
for a, w in words.items():
    op, rs, rt, rd, sa, fn = f(w)
    if op in (4, 5, 6, 7, 1): labels.add(a + 4 + (s16(w & 0xFFFF) << 2))
    elif op in (2, 3): labels.add(((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000)
    if op in (3,) or (op == 0 and fn == 9): labels.add(a + 8)
    if op in (9, 13) and rs == 0 and rt == 31 and IN(0x1000 | (w & 0xFFF)) and (w & 0xFFFF) >= 0x800: labels.add(w & 0xFFFF)  # li ra,<code addr>
for a, w in words.items():
    op, rs, rt, rd, sa, fn = f(w)
    if op == 2 or (op == 0 and fn == 8): labels.add(a + 8)
labels = {t for t in labels if IN(t) and t not in delay}
LAT = {0: 'VMULF', 4: 'VMUDL', 5: 'VMUDM', 6: 'VMUDN', 7: 'VMUDH', 8: 'VMACF', 12: 'VMADL', 13: 'VMADM', 14: 'VMADN', 15: 'VMADH',
       16: 'VADD', 17: 'VSUB', 20: 'VADDC', 21: 'VSUBC', 32: 'VLT', 35: 'VGE', 36: 'VCL', 37: 'VCH', 39: 'VMRG', 40: 'VAND', 42: 'VOR'}
MACS = {'VMULF','VMUDL','VMUDM','VMUDN','VMUDH','VMACF','VMADL','VMADM','VMADN','VMADH'}
stat = dict(alu=0, inl=0, other=0, lanes=0, dead=0, unk=set())
SPEC = os.environ.get('FF7_VTX_SPEC', '1') == '1'  # call the exact cxd4 LWC2/SWC2 handler with constant args (no table dispatch/decode)
OPT = os.environ.get('FF7_VTX_OPT', '1') == '1'
FLAGLOC = os.environ.get('FF7_VTX_FLAGLOC', '1') == '1'  # VCO/VCC/VCE flags in function-local arrays (stored to the globals at exits and around generic COP2)
MOVINL = os.environ.get('FF7_VTX_MOVINL', '1') == '1'  # inline MTC2 / CFC2(VCC)
VCHF = os.environ.get('FF7_VTX_VCHF', '1') == '1'  # sign-split VCH lane macro (LF_VCH, differentially tested by tools/ff7/test_vch.c)
DIVINL = os.environ.get('FF7_VTX_DIVINL', '1') == '1'  # inline the divide-group COP2 ops
def sel(e, i):
    if e < 2: return i
    if e < 4: return (i & ~1) | (e & 1)
    if e < 8: return (i & 4) | (e - 4)
    return e - 8
LANES = range(8)
FL = ('co', 'ne', 'clip', 'comp', 'vce')
ALL_FLAGS = {(k, i) for k in FL for i in LANES}
ALL_ACC = {(k, i) for k in ('aL', 'aM', 'aH') for i in LANES}
ALLV = {('v', r, i) for r in range(32) for i in LANES}
EXIT_ALL = ALLV | ALL_FLAGS | ALL_ACC | {('div',)}
RELAX = os.environ.get('FF7_VTX_RELAX', '1') == '1'  # ACC/flags/DIV are dead at RSPQ_Loop (every later command writes them before reading)
EXIT_RSPQ = {('v', r, i) for r in (0, 30, 31) for i in LANES} | (set() if RELAX else ALL_FLAGS | ALL_ACC | {('div',)})
BIT = {'v': 1, 'aL': 2, 'aM': 4, 'aH': 8, 'co': 16, 'ne': 32, 'comp': 64, 'clip': 128, 'vce': 256}
def alu_items(name, e, vd, vs, vt, i):
    R = [('v', vs, i), ('v', vt, sel(e, i))]; Wr = [('v', vd, i)]
    n = name
    if n in ('VMULF', 'VMUDL', 'VMUDM', 'VMUDN', 'VMUDH', 'VMACF', 'VMADL', 'VMADM', 'VMADN', 'VMADH'):
        Wr += [('aL', i), ('aM', i), ('aH', i)]
        if n.startswith('VMA'): R += [('aL', i), ('aM', i), ('aH', i)]
    elif n in ('VADD', 'VSUB'): R += [('co', i)]; Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n in ('VADDC', 'VSUBC'): Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n in ('VLT', 'VGE'): R += [('ne', i), ('co', i)]; Wr += [('aL', i), ('comp', i), ('ne', i), ('co', i), ('clip', i)]
    elif n == 'VMRG': R += [('comp', i)]; Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n in ('VOR', 'VAND'): Wr += [('aL', i)]
    elif n == 'VCL': R += [(k, i) for k in FL]; Wr += [('aL', i)] + [(k, i) for k in FL]
    elif n == 'VCH': Wr += [('aL', i)] + [(k, i) for k in FL]
    return R, Wr
CFLG = {0: ('co', 'ne'), 1: ('clip', 'comp')}
def classify(w):
    """-> dict(cls, reads, writes(kill set), maxw(possible writes), name..)"""
    op, rs, rt, rd, sa, fn = f(w)
    if op == 0x12:
        if rs & 0x10:
            e = rs & 15; vt, vs, vd = rt, rd, sa
            if fn in LAT: return dict(cls='alu', name=LAT[fn], e=e, vt=vt, vs=vs, vd=vd)
            if 48 <= fn <= 55:
                de = rd & 7
                return dict(cls='div', reads={('v', vt, x) for x in LANES} | {('div',)}, kill={('v', vd, de)} | {('aL', x) for x in LANES})
            stat['unk'] = stat.get('unk', set()) | {fn}
            return dict(cls='unk', reads={('v', vs, x) for x in LANES} | {('v', vt, x) for x in LANES} | {('v', vd, x) for x in LANES} | ALL_FLAGS | {('div',)})
        e = (w >> 7) & 15
        fl = [(k, i) for k in {0: ('co', 'ne'), 1: ('clip', 'comp')}.get(rd & 3, ('vce',)) for i in LANES]
        if rs == 0: return dict(cls='move', reads={('v', rd, e >> 1)}, kill=set(), keep=True)
        if rs == 4: return dict(cls='move', reads=set(), kill={('v', rd, e >> 1)}, keep=False) if e % 2 == 0 else dict(cls='unk', reads={('v', rd, x) for x in LANES})
        if rs == 2: return dict(cls='move', reads=set(fl), kill=set(), keep=True)
        if rs == 6: return dict(cls='move', reads=set(), kill=set(fl), keep=True)
        raise Exception('cop2 move %08x' % w)
    if op in (0x32, 0x3a):
        sub = rd; e = (w >> 7) & 15; vt = rt; l0 = e >> 1
        if op == 0x32:
            n = {0: 1, 1: 1, 2: 2, 3: 4}.get(sub)
            if sub in (6, 7, 8, 9) and e == 0: return dict(cls='load', maxw={('v', vt, x) for x in LANES}, kill={('v', vt, x) for x in LANES})
            if n is not None and e % 2 == 0 and l0 + n <= 8 and sub != 0:
                L = {('v', vt, l0 + k) for k in range(n)}; return dict(cls='load', maxw=L, kill=L)
            return dict(cls='load', maxw={('v', vt, x) for x in LANES}, kill=set())
        # stores: lanes read
        if sub in (0, 1, 2, 3):
            nb = {0: 1, 1: 2, 2: 4, 3: 8}[sub]
            lanes = {((e + k) >> 1) & 7 for k in range(nb)}
        else: lanes = set(LANES)
        return dict(cls='store', reads={('v', vt, x) for x in lanes})
    return dict(cls='scalar')
def T(w, live, info=None):
    c = classify(w); k = c['cls']
    if k == 'scalar': return live
    if k == 'alu':
        lanes = [i for i in LANES if any(x in live for x in alu_items(c['name'], c['e'], c['vd'], c['vs'], c['vt'], i)[1])]
        if not OPT: lanes = list(LANES)
        nl = set(live)
        for i in lanes: nl -= set(alu_items(c['name'], c['e'], c['vd'], c['vs'], c['vt'], i)[1])
        for i in lanes: nl |= set(alu_items(c['name'], c['e'], c['vd'], c['vs'], c['vt'], i)[0])
        if info is not None:
            info['lanes'] = lanes
            info['mask'] = {i: sum((BIT[x[0]] for x in alu_items(c['name'], c['e'], c['vd'], c['vs'], c['vt'], i)[1] if x in live or not OPT)) for i in lanes}
        return nl
    if k == 'div': return (live - c['kill']) | c['reads']
    if k == 'move':
        if not c['keep'] and not any(x in live for x in c['kill']) and OPT:
            if info is not None: info['dead'] = True
            return live
        return (live - c['kill']) | c['reads']
    if k == 'load':
        if OPT and not any(x in live for x in c['maxw']):
            if info is not None: info['dead'] = True
            return live
        return (live - c['kill']) | c.get('reads', set())
    if k == 'store': return live | c['reads']
    return live | c['reads']
L = []
def emit(s): L.append('    ' + s)
SC = {9: 'ADDIU', 8: 'ADDIU', 12: 'ANDI', 13: 'ORI', 14: 'XORI', 15: 'LUI', 0x20: 'LB', 0x21: 'LH', 0x24: 'LBU', 0x25: 'LHU', 0x23: 'LW', 0x28: 'SB', 0x29: 'SH', 0x2b: 'SW', 10: 'SLTI', 11: 'SLTIU'}
# ---------- CFG + loop-aware liveness over units (branch + its delay slot = one unit) ----------
units = []   # addr list in order
a = BASE
while a < END:
    if a in delay: a += 4; continue
    units.append(a); a += 8 if is_br(words[a]) else 4
def exitset(t): return EXIT_RSPQ if (t & 0xFFF) == 0x3c else EXIT_ALL
unit_ds = {}
def succs(a):
    """list of ('u', addr) or ('x', liveset)"""
    w = words[a]; op, rs, rt, rd, sa, fn = f(w)
    def tg(t): return ('u', t) if (IN(t) and t in labels) else ('x', exitset(t))
    nxt = lambda n: ('u', n) if n < END else ('x', EXIT_ALL)
    if not is_br(w): return [nxt(a + 4)]
    if op in (4, 5, 6, 7) or op == 1: return [tg(a + 4 + (s16(w & 0xFFFF) << 2)), nxt(a + 8)]
    if op in (2, 3): return [tg(((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000)]
    return [('u', l) for l in sorted(labels)] + [('x', EXIT_ALL)]
liveIn = {a: set() for a in units}
SUCC = {a: succs(a) for a in units}
def unit_T(a, live_out, rec=None):
    live = set()
    for s in SUCC[a]: live |= (liveIn[s[1]] if s[0] == 'u' else s[1])
    w = words[a]
    if is_br(w):
        ds = words[a + 4]
        inf = {} if rec is not None else None
        live = T(ds, live, inf)
        if rec is not None: rec[a + 4] = inf
    else:
        inf = {} if rec is not None else None
        live = T(w, live, inf)
        if rec is not None: rec[a] = inf
    return live
for it in range(200):
    ch = False
    for a in reversed(units):
        nl = unit_T(a, None)
        if nl != liveIn[a]: liveIn[a] = nl; ch = True
    if not ch: break
else: raise Exception('liveness did not converge')
INFO = {}
for a in units: unit_T(a, None, INFO)
def instr(a, w):
    op, rs, rt, rd, sa, fn = f(w)
    inf = INFO.get(a, {})
    if op == 0:
        if fn in (8, 9, 13): raise Exception('jump/break in slot at %x' % a)
        emit('SPECIAL(0x%08x, 0);' % w)
    elif op in SC: emit('%s(0x%08x);' % (SC[op], w))
    elif op == 0x10: raise Exception('cop0 at %x' % a)
    elif op == 0x32 or op == 0x3a:
        if inf.get('dead'): stat['dead'] += 1; return
        if SPEC:
            ld = ('LBV','LSV','LLV','LDV','LQV','LRV','LPV','LUV','LHV','LFV',None,'LTV'); st = ('SBV','SSV','SLV','SDV','SQV','SRV','SPV','SUV','SHV','SFV','SWV','STV')
            nm = (ld if op == 0x32 else st)[rd] if rd < 12 else None
            if nm:
                off = w & 0x7F; off = off - 128 if off & 0x40 else off
                emit('%s(%d, %d, %d, %d);' % (nm, rt, (w >> 7) & 15, off, rs)); return
        emit(('MWC2_load(0x%08x);' if op == 0x32 else 'MWC2_store(0x%08x);') % w)
    elif op == 0x12:
        c = classify(w)
        if c['cls'] == 'alu':
            stat['alu'] += 1
            lanes = inf['lanes']
            if not lanes: stat['dead'] += 1; return
            stat['lanes'] += len(lanes)
            e, vt, vs, vd = c['e'], c['vt'], c['vs'], c['vd']
            tls = sorted({sel(e, i) for i in lanes})
            emit('{ i16 ' + ', '.join('t%d = VR[%d][%d]' % (x, vt, x) for x in tls) + ';')
            for i in sorted(lanes): emit('  %s_%s(%d, %d, %d, %d, t%d);' % ('LV' if c['name'] in MACS else ('LF' if VCHF and c['name'] == 'VCH' else 'LN'), c['name'], inf['mask'][i], vd, vs, i, sel(e, i)))
            emit('}')
        elif c['cls'] == 'move' and inf.get('dead'): stat['dead'] += 1
        elif c['cls'] == 'div' and DIVINL and fn in (48, 49, 50, 51, 52, 53, 54):
            # exact inline of cxd4 VRCP/VRCPL/VRCPH/VMOV/VRSQ/VRSQL/VRSQH (same do_div): no COP2 dispatch, no vector copies
            stat['div'] = stat.get('div', 0) + 1
            e = (w >> 21) & 15; vt = rt; vd = sa; ln = rd & 7; el = e & 7
            sq = 'SP_DIV_SQRT_YES' if fn >= 52 else 'SP_DIV_SQRT_NO'
            if fn in (48, 52):
                emit('DivIn = (i32)VR[%d][%d]; do_div(DivIn, %s, SP_DIV_PRECISION_SINGLE);' % (vt, el, sq))
            elif fn in (49, 53):
                emit('if (DPH == SP_DIV_PRECISION_SINGLE) DivIn = (s32)(s16)(VR[%d][%d]); else DivIn |= (s32)(u16)(VR[%d][%d] & 0xFFFFu);' % (vt, el, vt, el))
                emit('do_div(DivIn, %s, DPH);' % sq)
            elif fn in (50, 54):
                emit('DivIn = VR[%d][%d] << 16;' % (vt, el))
            for i in LANES: emit('ACCLOC_MM[%d] += ACCLOC_L[%d] >> 16; ACCLOC_L[%d] = (u16)VR[%d][%d];' % (i, i, i, vt, sel(e, i)))
            if fn == 51: emit('VR[%d][%d] = VR[%d][%d];' % (vd, ln, vt, sel(e, ln)))
            elif fn in (50, 54): emit('VR[%d][%d] = (i16)(DivOut >> 16); DPH = SP_DIV_PRECISION_DOUBLE;' % (vd, ln))
            else: emit('VR[%d][%d] = (i16)DivOut; DPH = SP_DIV_PRECISION_SINGLE;' % (vd, ln))
        elif c['cls'] == 'move' and MOVINL and rs == 4 and ((w >> 7) & 15) % 2 == 0:
            # MTC2 touches only VR bytes: exact cxd4 handler with constant args (no COP2 dispatch, no flag spill)
            stat['mtc2'] = stat.get('mtc2', 0) + 1
            emit('MTC2(%d, %d, %d);' % (rt, rd, (w >> 7) & 15))
        elif c['cls'] == 'move' and MOVINL and rs == 2 and (rd & 3) == 1:
            # CFC2 VCC: same expression as cxd4 get_VCC (scalar build) but on the local flag arrays
            stat['cfc2'] = stat.get('cfc2', 0) + 1
            if rt:
                bits = ' | '.join('(cf_%s[%d] << %d)' % ('clip' if k >= 8 else 'comp', k % 8, k) for k in range(15, -1, -1))
                emit('SR[%d] = (s16)(u16)(%s);' % (rt, bits))
        else:
            stat['other'] += 1
            if c['cls'] == 'unk': emit('ACC_STORE_ALL();')
            emit('CF_STORE();')
            emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
            emit('CF_RELOAD();')
            if c['cls'] == 'div': emit('ACC_RELOAD_L();')
            elif c['cls'] == 'unk': emit('ACC_RELOAD_ALL();')
    else: raise Exception('unhandled %08x at %x' % (w, a))
RUN = []
FUSE = os.environ.get('FF7_VTX_FUSE', '1') == '1'
def flush_run():
    """Emit pending vector ALU ops lane-major (lane 0 of every op, then lane 1, ...). Legal when no op reads, across lanes, a register
    that another op in the group writes (or that it writes itself); such ops start a new group. Accumulators/flags/VR lane i are only
    touched by lane i, so each lane's accumulator can live in registers. Scalar ops are moved ahead of the group (they commute)."""
    global RUN
    groups, cur, W, X = [], [], set(), set()
    for it in RUN:
        c, inf = it
        cross = {c['vt']} if any(sel(c['e'], i) != i for i in inf['lanes']) else set()
        if cross & (W | {c['vd']}) or c['vd'] in X:
            groups.append(cur); cur, W, X = [], set(), set()
        cur.append(it); W.add(c['vd']); X |= cross
    if cur: groups.append(cur)
    for g in groups:
        for i in LANES:
            for c, inf in g:
                if i not in inf['lanes']: continue
                emit('{ i16 t = VR[%d][%d]; %s_%s(%d, %d, %d, %d, t); }' % (c['vt'], sel(c['e'], i), 'LV' if c['name'] in MACS else ('LF' if VCHF and c['name'] == 'VCH' else 'LN'), c['name'], inf['mask'][i], c['vd'], c['vs'], i))
    RUN = []
def cond(w):
    op, rs, rt, rd, sa, fn = f(w)
    if op == 4: return 'SR[%d] == SR[%d]' % (rs, rt)
    if op == 5: return 'SR[%d] != SR[%d]' % (rs, rt)
    if op == 6: return '(s32)SR[%d] <= 0' % rs
    if op == 7: return '(s32)SR[%d] > 0' % rs
    if op == 1 and rt == 0: return '(s32)SR[%d] < 0' % rs
    if op == 1 and rt == 1: return '(s32)SR[%d] >= 0' % rs
    raise Exception('cond %08x' % w)
def go(t, pc_at):
    if IN(t) and t in labels: return 'goto L%x;' % t
    if RELAX and (t & 0xFFF) == 0x3c: return '{ ff7_vtx_exitpc = 0x3c; return; }'
    return '{ ACC_STORE_ALL(); CF_STORE(); ff7_vtx_exitpc = 0x%x; return; }' % (t & 0xFFF)
a = BASE
while a < END:
    w = words[a]
    if a in labels: flush_run(); L.append('L%x:' % a); L.append('VBLK(%d);' % ((a - BASE) >> 2))
    if a in delay: a += 4; continue      # emitted with its branch (a label here would have been dropped)
    op, rs, rt, rd, sa, fn = f(w)
    if is_br(w):
        flush_run()
        ds = words.get(a + 4)
        if ds is None: raise Exception('branch at region end %x' % a)
        emit('/* %x */' % a)
        if op in (4, 5, 6, 7) or op == 1:
            if op == 1 and rt not in (0, 1): raise Exception('regimm link at %x' % a)
            t = a + 4 + (s16(w & 0xFFFF) << 2)
            emit('{ u32 c = (%s);' % cond(w)); instr(a + 4, ds)
            emit('  if (c) %s }' % go(t, a))
        elif op == 2:
            t = ((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000
            instr(a + 4, ds); emit(go(t, a))
        elif op == 3:
            t = ((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000
            emit('SR[31] = 0x%x;' % ((a + 8) & 0xFFC)); instr(a + 4, ds); emit(go(t, a))
        else:  # jr / jalr
            emit('{ u32 t = SR[%d] & 0xFFC;' % rs)
            if fn == 9 and rd: emit('  SR[%d] = 0x%x;' % (rd, (a + 8) & 0xFFC))
            instr(a + 4, ds)
            emit('  switch (t) {')
            for l in sorted(labels): emit('  case 0x%x: goto L%x;' % (l & 0xFFF, l))
            emit('  default: ACC_STORE_ALL(); CF_STORE(); ff7_vtx_exitpc = t; return; } }')
        a += 8
        if op in (2, 3) or (op == 0 and fn == 8):
            pass
        continue
    cl = classify(w)
    if FUSE and cl['cls'] == 'alu':
        inf = INFO.get(a, {})
        if inf.get('lanes'): stat['alu'] += 1; stat['lanes'] += len(inf['lanes']); RUN.append((cl, inf))
        else: stat['dead'] += 1
    elif FUSE and cl['cls'] == 'scalar' and not (op == 0 and fn == 13): instr(a, w)
    elif FUSE and ((cl['cls'] == 'move' or cl['cls'] == 'load') and INFO.get(a, {}).get('dead')): stat['dead'] += 1
    else: flush_run(); instr(a, w)
    a += 4
flush_run()
L.append('    ACC_STORE_ALL(); CF_STORE(); ff7_vtx_exitpc = 0x%x; return;' % (END & 0xFFF))
body = '\n'.join(L)
body = body.replace('    /* ', '    /* ')
R8 = range(8)
PRE = ''
if FLAGLOC:
    PRE += 'static inline void ff7_cf_st(const i16 *a, const i16 *b, const i16 *c, const i16 *d, const i16 *e) { memcpy(cf_ne, a, 16); memcpy(cf_co, b, 16); memcpy(cf_clip, c, 16); memcpy(cf_comp, d, 16); memcpy(cf_vce, e, 16); }\n'
    PRE += 'static inline void ff7_cf_ld(i16 *a, i16 *b, i16 *c, i16 *d, i16 *e) { memcpy(a, cf_ne, 16); memcpy(b, cf_co, 16); memcpy(c, cf_clip, 16); memcpy(d, cf_comp, 16); memcpy(e, cf_vce, 16); }\n'
    PRE += '#define CF_DECL i16 cfl_ne[8], cfl_co[8], cfl_clip[8], cfl_comp[8], cfl_vce[8]\n#define CF_RELOAD() ff7_cf_ld(cfl_ne, cfl_co, cfl_clip, cfl_comp, cfl_vce)\n#define CF_STORE() ff7_cf_st(cfl_ne, cfl_co, cfl_clip, cfl_comp, cfl_vce)\n'
    PRE += '#define cf_ne cfl_ne\n#define cf_co cfl_co\n#define cf_clip cfl_clip\n#define cf_comp cfl_comp\n#define cf_vce cfl_vce\n'
else:
    PRE += '#define CF_DECL\n#define CF_RELOAD() ((void)0)\n#define CF_STORE() ((void)0)\n'
PRE += '#undef FACC_L\n#define FACC_L ACCLOC_L\n#undef ALW_\n#define ALW_(M, i, v) do { if ((M) & 2) { ACCLOC_MM[i] += ACCLOC_L[i] >> 16; ACCLOC_L[i] = (u16)(v); } } while (0)\n'
PRE += '#define ACC_STORE_ALL() do { u32 mm; ' + ' '.join('mm=ACCLOC_MM[%d]+(ACCLOC_L[%d]>>16); VACC_L[%d]=(i16)ACCLOC_L[%d]; VACC_M[%d]=(i16)mm; VACC_H[%d]=(i16)(mm>>16);' % (i,i,i,i,i,i) for i in R8) + ' } while (0)\n'
PRE += '#define ACC_RELOAD_ALL() do { ' + ' '.join('ACCLOC_L[%d]=(u16)VACC_L[%d]; ACCLOC_MM[%d]=((u32)(u16)VACC_H[%d]<<16)|(u32)(u16)VACC_M[%d];' % (i,i,i,i,i) for i in R8) + ' } while (0)\n'
PRE += '#define ACC_RELOAD_L() do { ' + ' '.join('ACCLOC_MM[%d]+=ACCLOC_L[%d]>>16; ACCLOC_L[%d]=(u16)VACC_L[%d];' % (i,i,i,i) for i in R8) + ' } while (0)\n'
POST = ('#undef cf_ne\n#undef cf_co\n#undef cf_clip\n#undef cf_comp\n#undef cf_vce\n' if FLAGLOC else '') + '#undef FACC_L\n#undef ALW_\n#define FACC_L VACC_L\n#define ALW_(M, i, v) do { if ((M) & 2) FACC_L[i] = (v); } while (0)\n'
with open(out, 'w') as fh:
    fh.write('/* GENERATED by tools/ff7/gen_vtx.py from rsp_tiny3d.elf - do not edit */\n')
    fh.write('#define FF7_VTX_SIG 0x%08xu\n#define FF7_VTX_BASE 0x%x\n#define FF7_VTX_END 0x%x\n#define FF7_VTX_ENTRY 0x%x\n#ifdef FF7_DIAG\nunsigned int ff7_vblk[256];\n#ifdef FF7_VTXPROF\nunsigned long long ff7_vtick[256]; unsigned int ff7_vlt; int ff7_vli;\n#define VBLK(i) do { unsigned int t_ = ff7_tb(); ff7_vblk[i]++; ff7_vtick[ff7_vli] += t_ - ff7_vlt; ff7_vli = (i); ff7_vlt = ff7_tb(); } while (0)\n#else\n#define VBLK(i) (ff7_vblk[i]++)\n#endif\n#else\n#define VBLK(i) ((void)0)\n#endif\n' % (sig, BASE - 0x1000, END - 0x1000, ENTRY - 0x1000))
    fh.write('#include "ff7_tri_ops.h"\nunsigned int ff7_vtx_exitpc;\n' + PRE + 'static void ff7_vtx_native(void)\n{\n    u32 ACCLOC_L[8], ACCLOC_MM[8];\n    CF_DECL;\n    ACC_RELOAD_ALL(); CF_RELOAD();\n    goto L%x;\n%s\n}\n' % (ENTRY, body) + POST)
print('ok sig %08x labels %d %s' % (sig, len(labels), stat))

#!/usr/bin/env python3
"""Pre-decode the tiny3d RDPQ_Triangle_Send_Async RSP microcode (straight-line, hot) into C.
Scalar/memory/COP0 ops call the cxd4 primitives with constant words; vector ALU ops are emitted as inline
per-lane code (rsp_hle/ff7_tri_ops.h) with a backward lane-liveness pass removing dead lanes/outputs.
usage: gen_tri.py rsp_tiny3d.elf out.h  (needs mips64-elf-objcopy in PATH or OBJCOPY env)"""
import os, struct, subprocess, sys, tempfile
elf, out = sys.argv[1], sys.argv[2]
OPT = os.environ.get('FF7_TRI_OPT', '1') == '1'
KEEP = os.environ.get('FF7_TRI_KEEP', '')
OBJCOPY = os.environ.get('OBJCOPY', 'mips64-elf-objcopy')
BASE, END = 0x1280, 0x1678
with tempfile.TemporaryDirectory() as td:
    b = os.path.join(td, 't.bin')
    subprocess.check_call([OBJCOPY, '-O', 'binary', '-j', '.text', elf, b])
    data = open(b, 'rb').read()
W = lambda a: struct.unpack('>I', data[a - 0x1000:a - 0x1000 + 4])[0]
words = {a: W(a) for a in range(BASE, END, 4)}
sig = 0
for a in range(BASE, 0x16f0, 4): sig = (sig * 31 + W(a)) & 0xFFFFFFFF
s16 = lambda x: x - 0x10000 if x & 0x8000 else x
targets, delay = set(), set()
for a, w in words.items():
    op = w >> 26
    if op in (4, 5, 6, 7) or op == 1:
        targets.add(a + 4 + (s16(w & 0xFFFF) << 2)); delay.add(a + 4)
    elif op in (2, 3) or (op == 0 and (w & 0x3F) == 8): delay.add(a + 4)
LANES = range(8)
def sel(e, i):
    if e < 2: return i
    if e < 4: return (i & ~1) | (e & 1)
    if e < 8: return (i & 4) | (e - 4)
    return e - 8
ALL_FLAGS = [(k, i) for k in ('co', 'ne', 'clip', 'comp', 'vce') for i in LANES]
ALL_ACC = [(k, i) for k in ('aL', 'aM', 'aH') for i in LANES]
# ---- linear op list in execution order (delay slot before its branch) ----
ops = []   # dict(kind, addr, w, ...)
a = BASE
while a < END:
    w = words[a]
    if a in targets: ops.append(dict(kind='label', addr=a))
    if a in delay and a != BASE: a += 4; continue
    op = w >> 26
    if op in (4, 5):
        t = a + 4 + (s16(w & 0xFFFF) << 2)
        ops.append(dict(kind='cond', addr=a, w=w, t=t))
        ops.append(dict(kind='ins', addr=a + 4, w=words[a + 4]))
        ops.append(dict(kind='br', addr=a, t=t))
    elif op == 0 and (w & 63) == 8:
        ops.append(dict(kind='ins', addr=a + 4, w=words[a + 4])); ops.append(dict(kind='br', addr=a, t=0x1258, always=True))
    else:
        ops.append(dict(kind='ins', addr=a, w=w))
    a += 4
def fields(w): return (w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63)
# ---- classify vector ops: returns dict with lane read/write item lists ----
def v_info(o):
    w = o['w']; op, rs, rt, rd, sa, f = fields(w)
    if op == 0x12:
        if rs & 0x10:   # COP2 compute
            e = (w >> 21) & 15; vt, vs, vd = rt, rd, sa
            o.update(cls='alu', f=f, e=e, vt=vt, vs=vs, vd=vd)
            LAT = {0: 'VMULF', 4: 'VMUDL', 5: 'VMUDM', 6: 'VMUDN', 7: 'VMUDH', 8: 'VMACF', 12: 'VMADL', 13: 'VMADM', 14: 'VMADN', 15: 'VMADH',
                   16: 'VADD', 17: 'VSUB', 20: 'VADDC', 21: 'VSUBC', 32: 'VLT', 35: 'VGE', 39: 'VMRG', 42: 'VOR', 29: 'VSAW'}
            if f in (48, 49, 50, 51, 52, 53, 54, 55):
                o['cls'] = 'div'; lane = (w >> 21) & 7 if False else ((w >> 21) & 15) & 7
                o['reads'] = [('v', vt, x) for x in LANES]; o['writes'] = [('v', vd, (w >> 11) & 7)] + [('aL', x) for x in LANES]; return
            if f not in LAT: raise Exception('vector op %d at %x' % (f, o['addr']))
            o['name'] = LAT[f]
            return
        o['cls'] = 'move'; e = (w >> 7) & 15
        if rs == 0: o.update(reads=[('v', rd, e >> 1)], writes=[]) ; assert e % 2 == 0
        elif rs == 4: o.update(reads=[], writes=[('v', rd, e >> 1)]); assert e % 2 == 0
        elif rs == 2: o.update(reads=[x for x in ALL_FLAGS if x[0] in {0: ('co', 'ne'), 1: ('clip', 'comp')}.get(rd & 3, ('vce',))], writes=[])
        elif rs == 6: o.update(reads=[], writes=[x for x in ALL_FLAGS if x[0] in {0: ('co', 'ne'), 1: ('clip', 'comp')}.get(rd & 3, ('vce',))])
        else: raise Exception('cop2 move')
        return
    if op in (0x32, 0x3a):
        sub = rd; e = (w >> 7) & 15; vt = rt; assert e % 2 == 0
        n = {1: 1, 2: 2, 3: 4}.get(sub)
        if sub == 7: n = 8; assert e == 0
        if n is None: raise Exception('ls sub %d at %x' % (sub, o['addr']))
        lanes = [('v', vt, (e >> 1) + k) for k in range(n)]
        assert lanes[-1][2] < 8
        if op == 0x32: o.update(cls='load', reads=[], writes=lanes)
        else: o.update(cls='store', reads=lanes, writes=[])
        return
    o['cls'] = 'scalar'
def alu_items(o, i):
    """(reads, writes) item lists for lane i of an ALU op"""
    n, e, vd, vs, vt = o['name'], o['e'], o['vd'], o['vs'], o['vt']
    R, Wr = [], []
    tl = sel(e, i)
    if n == 'VSAW':
        el = (e ^ 8)
        return [({0: 'aH', 1: 'aM', 2: 'aL'}[el], i)], [('v', vd, i)]
    R += [('v', vs, i), ('v', vt, tl)]
    Wr += [('v', vd, i)]
    if n in ('VMULF', 'VMUDL', 'VMUDM', 'VMUDN', 'VMUDH', 'VMACF', 'VMADL', 'VMADM', 'VMADN', 'VMADH'):
        Wr += [('aL', i), ('aM', i), ('aH', i)]
        if n.startswith('VMA'): R += [('aL', i), ('aM', i), ('aH', i)]
    elif n in ('VADD', 'VSUB'): R += [('co', i)]; Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n in ('VADDC', 'VSUBC'): Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n in ('VLT', 'VGE'): R += [('ne', i), ('co', i)]; Wr += [('aL', i), ('comp', i), ('ne', i), ('co', i), ('clip', i)]
    elif n == 'VMRG': R += [('comp', i)]; Wr += [('aL', i), ('ne', i), ('co', i)]
    elif n == 'VOR': Wr += [('aL', i)]
    return R, Wr
for o in ops:
    if o['kind'] == 'ins': v_info(o)
# ---- liveness ----
EXIT_LIVE = set(ALL_FLAGS) | set(ALL_ACC) | {('div',)} | {('v', r, i) for r in (0, 30, 31) for i in LANES}
if not OPT: EXIT_LIVE |= {('v', r, i) for r in range(32) for i in LANES}
live_after = [None] * len(ops)
live_before = [None] * len(ops)
lab_live = {}
live = set(EXIT_LIVE)
keep = {}   # op idx -> set of live lanes (alu) / bool
for idx in range(len(ops) - 1, -1, -1):
    o = ops[idx]; k = o['kind']
    live_after[idx] = set(live)
    if k == 'label': lab_live[o['addr']] = set(live)
    elif k == 'br':
        t = o['t']; tl = EXIT_LIVE if t == 0x1258 else lab_live.get(t)
        if tl is None: tl = EXIT_LIVE
        live = (set(tl) if o.get('always') else (live | tl))
    elif k == 'ins':
        c = o['cls']
        if c == 'alu':
            lanes = set()
            nl = set(live)
            for i in LANES:
                R, Wr = alu_items(o, i)
                if any(x in live for x in Wr):
                    lanes.add(i)
            o['lanes'] = lanes if (OPT and 'vr' not in KEEP) else set(LANES)
            o['mask'] = {}
            for i in lanes:
                for x in alu_items(o, i)[1]: nl.discard(x)
            for i in lanes:
                nl |= set(alu_items(o, i)[0])
            # kills must be computed after determining which lanes are live; writes of dead lanes are not performed so no kill needed
            live = nl
        elif c in ('div',):
            live = (live - set(o['writes'])) | set(o['reads']) | {('div',)}
        elif c == 'move':
            if o['writes'] and not any(x in live for x in o['writes']) and o['writes'][0][0] == 'v': o['dead'] = True
            else:
                live = (live - set(o['writes'])) | set(o['reads'])
        elif c == 'load':
            if not any(x in live for x in o['writes']): o['dead'] = True
            else: live = (live - set(o['writes'])) | set(o['reads'])
        elif c == 'store': live = live | set(o['reads'])
        # scalar: nothing (always kept)
    live_before[idx] = set(live)
for _i in range(len(ops)):
    pass
# re-run alu masks with the live-after sets
def mask_for(o, i, la):
    if not OPT: return 255
    R, Wr = alu_items(o, i)
    m = 0
    if 'acc' in KEEP: m |= 14
    if 'flags' in KEEP: m |= 240
    names = o['name']
    bit = {('v',): 1, 'aL': 2, 'aM': 4, 'aH': 8, 'co': 16, 'ne': 32, 'comp': 64, 'clip': 128}
    for x in Wr:
        if x in la: m |= (1 if x[0] == 'v' else bit[x[0]])
    return m
# ---- emit ----
L = ['u32 c;']
def emit(s): L.append('    ' + s)
def stmt(a, w):
    op = w >> 26
    if op == 0: return 'SPECIAL(0x%08x, 0);' % w
    if op == 0x10: return 'COP0(0x%08x);' % w
    names = {9: 'ADDIU', 12: 'ANDI', 13: 'ORI', 14: 'XORI', 15: 'LUI', 0x24: 'LBU', 0x25: 'LHU', 0x23: 'LW', 0x28: 'SB', 0x29: 'SH', 0x2b: 'SW', 10: 'SLTI', 11: 'SLTIU'}
    if op in names: return '%s(0x%08x);' % (names[op], w)
    raise Exception('unhandled %08x at %x' % (w, a))
def cond(w):
    op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
    return {4: 'SR[%d] == SR[%d]', 5: 'SR[%d] != SR[%d]'}[op] % (rs, rt)
def tgt(t):
    if t == 0x1258: return 'EXIT'
    if BASE <= t < END: return 'L%x' % t
    return 'BAIL'
stats = dict(alu=0, lanes=0, dead=0)
TR = []
def trl(idx, addr):
    lb = live_before[idx]
    vr = [sum(1 << i for i in LANES if ('v', r, i) in lb) for r in range(32)]
    ac = [sum(1 << i for i in LANES if (k, i) in lb) for k in ('aH', 'aM', 'aL')]
    fl = [sum(1 << i for i in LANES if (k, i) in lb) for k in ('co', 'ne', 'clip', 'comp', 'vce')]
    TR.append((vr, ac, fl))
    return 'TRCL(0x%x, %d);' % (addr, len(TR) - 1)
for idx, o in enumerate(ops):
    k = o['kind']; la = live_after[idx]
    if k == 'label': L.append('L%x:' % o['addr'])
    elif k == 'cond': emit(trl(idx, o['addr'])); emit('c = (%s);' % cond(o['w']))
    elif k == 'br': emit('if (%s) { ff7_tri_exitpc = 0x%x; goto %s; }' % ('1' if o.get('always') else 'c', o['addr'], tgt(o['t'])))
    else:
        w = o['w']; c = o['cls']
        emit(trl(idx, o['addr']))
        if c == 'scalar': emit(stmt(o['addr'], w))
        elif o.get('dead'): stats['dead'] += 1
        elif c == 'alu':
            stats['alu'] += 1
            if not o['lanes']: stats['dead'] += 1; continue
            n = o['name']; e = o['e']; vd, vs, vt = o['vd'], o['vs'], o['vt']
            if n == 'VSAW':
                for i in sorted(o['lanes']):
                    emit('LN_VSAW(%d, %d, %d, %d);' % (mask_for(o, i, la), vd, e ^ 8, i))
                stats['lanes'] += len(o['lanes']); continue
            tls = sorted({sel(e, i) for i in o['lanes']})
            emit('{ i16 ' + ', '.join('t%d = VR[%d][%d]' % (x, vt, x) for x in tls) + ';')
            for i in sorted(o['lanes']):
                emit('  LN_%s(%d, %d, %d, %d, t%d);' % (n, mask_for(o, i, la), vd, vs, i, sel(e, i)))
            emit('}')
            stats['lanes'] += len(o['lanes'])
        elif c == 'div': emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
        elif c == 'move': emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
        elif c == 'load': emit('MWC2_load(0x%08x);' % w)
        elif c == 'store': emit('MWC2_store(0x%08x);' % w)
L.append('EXIT:'); emit('return 0;'); L.append('BAIL:'); emit('return -1;')
with open(out, 'w') as f:
    f.write('/* GENERATED by tools/ff7/gen_tri.py from rsp_tiny3d.elf - do not edit */\n')
    f.write('#define FF7_TRI_SIG 0x%08xu\n#define FF7_TRI_BASE 0x%x\n' % (sig, BASE - 0x1000))
    f.write('#ifdef FF7_TRIVERIFY\nstatic const u8 tri_lv_vr[%d][32] = {' % len(TR) + ','.join('{' + ','.join(str(x) for x in t[0]) + '}' for t in TR) + '};\nstatic const u8 tri_lv_ac[%d][3] = {' % len(TR) + ','.join('{' + ','.join(str(x) for x in t[1]) + '}' for t in TR) + '};\nstatic const u8 tri_lv_fl[%d][5] = {' % len(TR) + ','.join('{' + ','.join(str(x) for x in t[2]) + '}' for t in TR) + '};\n#endif\n')
    f.write('#include "ff7_tri_ops.h"\nunsigned int ff7_tri_exitpc;\nstatic int ff7_tri_native(void)\n{\n' + '\n'.join(L) + '\n}\n')
print('ok sig %08x, %d lines, opt=%s %s' % (sig, len(L), OPT, stats))

#!/usr/bin/env python3
"""Pre-decode the tiny3d vertex loop (LOOP_TRAIL..pointLight, IMEM 0x808..0xbb4) into C.
Unlike gen_tri.py there is NO liveness pruning: every instruction keeps its full architectural effect, so the
routine can leave to the interpreter at ANY branch/jump target with exact state (pc stored in ff7_vtx_exitpc).
Vector ALU ops with an inline form use rsp_hle/ff7_tri_ops.h with all outputs live; everything else calls the cxd4 primitive.
usage: gen_vtx.py rsp_tiny3d.elf out.h"""
import os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 't3d'))
import t3d_sig
elf, out = sys.argv[1], sys.argv[2]
OBJCOPY = os.environ.get('OBJCOPY', 'mips64-elf-objcopy')
NM = os.environ.get('NM', OBJCOPY.replace('objcopy', 'nm'))
with tempfile.TemporaryDirectory() as td:
    b = os.path.join(td, 't.bin')
    subprocess.check_call([OBJCOPY, '-O', 'binary', '-j', '.text', elf, b])
    data = open(b, 'rb').read()
# region from the symbols (LOOP_TRAIL..loadCurrentMVPMat+4, entry LOOP_START), same definition as the variant table
_lo, _hi, _en = t3d_sig.ranges(t3d_sig.syms_from_nm(subprocess.run([NM, '-n', elf], capture_output=True, text=True).stdout))['vtx']
BASE, END, ENTRY = 0x1000 | _lo, 0x1000 | _hi, 0x1000 | _en
_img = data + b'\0' * (0x1000 - len(data))
NHASH = t3d_sig.nhash(_img, _lo, _hi)
# Relocation slots: every word the normalized signature masks is read back from the matched IMEM copy at run time
# (T3V[k], filled by t3d_vtx_reloc), so the same generated code runs any libdragon layout of this tiny3d variant.
SLOTS = []   # (kind, rel): 0 imm16 of the word at rel, 1 imm7, 2 branch target, 3 jump target, 4 code address base+rel
def slot(kind, rel):
    if (kind, rel) not in SLOTS: SLOTS.append((kind, rel))
    return 'T3V[%d]' % SLOTS.index((kind, rel))
def masked(a, w): return t3d_sig.norm(w, a & 0xFFF, _lo, _hi) != w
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
OPT = os.environ.get('FF7_VTX_OPT', '1') == '1'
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
EXIT_RSPQ = ALL_FLAGS | ALL_ACC | {('div',)} | {('v', r, i) for r in (0, 30, 31) for i in LANES}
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
    if op == 0x10: return [('x', EXIT_ALL)]   # cop0 (mfc0/mtc0): left to the interpreter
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
def vertex_io(w):
    # Specialize only the two known Tiny3D layouts. Relocated offsets
    # and any vector access outside their record formats stay generic.
    op, base, v, kind, _, _ = f(w)
    element = (w >> 7) & 15
    offset = ((w + 64) & 127) - 64
    if kind in (6, 7):
        addr = 'SR[%d] + %d' % (base, 8 * offset)
        if op == 0x32 and element == 0:
            emit('t3d_vtx_unpack(%s, VR[%d], %d);' % (addr, v, 14 - kind))
            return True
        if op == 0x3a and kind == 7 and element in (0, 4):
            emit('t3d_vtx_color(%s, VR[%d], %d);' % (addr, v, element))
            return True
    if (op == 0x32 and kind in (3, 4)) or (op == 0x3a and kind in (1, 2, 3)):
        size = 1 << kind
        if element % 2 == 0 and element + size <= 16:
            emit('t3d_vtx_%s(SR[%d] + %d, &VR[%d][%d], %d, 0x%08x);' %
                 ('read' if op == 0x32 else 'write', base, size * offset, v, element // 2, size, w))
            return True
    return False

def instr(a, w):
    op, rs, rt, rd, sa, fn = f(w)
    inf = INFO.get(a, {})
    if op == 0:
        if fn in (8, 9, 13): raise Exception('jump/break in slot at %x' % a)
        emit('SPECIAL(0x%08x, 0);' % w)
    elif op in SC:
        if masked(a, w): emit('%s(0x%08xu | %s);' % (SC[op], w & 0xFFFF0000, slot(0, a - BASE)))
        else: emit('%s(0x%08x);' % (SC[op], w))
    elif op == 0x10: raise Exception('cop0 at %x' % a)
    elif op == 0x32 or op == 0x3a:
        if inf.get('dead'): stat['dead'] += 1; return
        if masked(a, w): emit(('MWC2_load(0x%08xu | %s);' if op == 0x32 else 'MWC2_store(0x%08xu | %s);') % (w & 0xFFFFFF80, slot(1, a - BASE)))
        elif OPT and NHASH in (0xf06163ec, 0x3a9cd35c) and vertex_io(w): return
        else: emit(('MWC2_load(0x%08x);' if op == 0x32 else 'MWC2_store(0x%08x);') % w)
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
            for i in sorted(lanes): emit('  %s_%s(%d, %d, %d, %d, t%d);' % ('LV' if c['name'] in MACS else 'LN', c['name'], inf['mask'][i], vd, vs, i, sel(e, i)))
            emit('}')
        elif c['cls'] == 'move' and inf.get('dead'): stat['dead'] += 1
        else:
            stat['other'] += 1
            if c['cls'] == 'unk': emit('ACC_STORE_ALL();')
            emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
            if c['cls'] == 'div': emit('ACC_RELOAD_L();')
            elif c['cls'] == 'unk': emit('ACC_RELOAD_ALL();')
    else: raise Exception('unhandled %08x at %x' % (w, a))
def cond(w):
    op, rs, rt, rd, sa, fn = f(w)
    if op == 4: return 'SR[%d] == SR[%d]' % (rs, rt)
    if op == 5: return 'SR[%d] != SR[%d]' % (rs, rt)
    if op == 6: return '(s32)SR[%d] <= 0' % rs
    if op == 7: return '(s32)SR[%d] > 0' % rs
    if op == 1 and rt == 0: return '(s32)SR[%d] < 0' % rs
    if op == 1 and rt == 1: return '(s32)SR[%d] >= 0' % rs
    raise Exception('cond %08x' % w)
RSPQ_SLOT = []
def go(t, pc_at):
    if IN(t) and t in labels: return 'goto L%x;' % t
    if IN(t): x = slot(4, t - BASE)
    else:
        x = slot(3 if (words[pc_at] >> 26) in (2, 3) else 2, pc_at - BASE)
        if (t & 0xFFF) == 0x3c and not RSPQ_SLOT: RSPQ_SLOT.append(SLOTS.index((3 if (words[pc_at] >> 26) in (2, 3) else 2, pc_at - BASE)))
    return '{ ACC_STORE_ALL(); ff7_vtx_exitpc = %s; return; } /* gen %x */' % (x, t & 0xFFF)
a = BASE
while a < END:
    w = words[a]
    if a in labels: L.append('L%x:' % a)
    if a in delay: a += 4; continue      # emitted with its branch (a label here would have been dropped)
    # Class 14 has an unsigned light dot product. The interleaved LBU is
    # independent of the vector result. No entry may bypass the first op.
    if NHASH == 0xf06163ec and a == BASE + 0x8c:
        assert [words[a + i] for i in range(0, 16, 4)] == [0x4a812741, 0x927a000f, 0x4aa12749, 0x4ac12749]
        assert not any(a + i in labels for i in (4, 8, 12))
        emit('t3d_light_dot(ACCLOC_L, ACCLOC_MM);')
        instr(a + 4, words[a + 4])
        a += 16
        continue
    # The two products project one pair of vertices. All interleaved DMEM
    # operations read the original vectors, and stay in their original order.
    if OPT and NHASH in (0xf06163ec, 0x3a9cd35c) and w == 0x4ae23744:
        block = [0x4ae23744, 0xeac20b11, 0x4ae22f4d, 0xeaa20f11,
                 0x4aeb308e, 0xeaab0f10, 0xeaa43a01, 0x4aeb2acf,
                 0xca882000, 0x0346d025, 0x4a0e1144, 0x4a0e594d,
                 0xeac61803, 0xa2ad0007, 0x4a0d118e, 0xeac43801,
                 0x4a0d594f, 0xebc107a4, 0x4bfe614f]
        assert all(words[a + 4*i] == x for i, x in enumerate(block))
        assert not any(a + 4*i in labels for i in range(1, len(block)))
        for i in (1, 3, 5, 6, 8, 9, 12, 13, 15, 17):
            instr(a + 4*i, block[i])
        emit('t3d_project_pair();')
        a += 4 * len(block)
        continue
    # The paired clip sequence uses a VCH/VCL pair for each set of
    # coordinates. Only the second set of flags survives the CFC2 reads.
    # The next VMUDH resets ACC and no branch can skip into the block.
    if OPT and NHASH in (0xf06163ec, 0x3a9cd35c) and w == 0x4aed6f65:
        block = [0x4aed6f65, 0xeac51802, 0xca843802, 0x4aee7764,
                 0x484c0800, 0x4aed2f65, 0xca831803, 0x4b655c32,
                 0x4aee3764, 0xcbad1800, 0x4b665a31, 0x000c6902,
                 0x318e070b, 0x4be55c32, 0x4be67a31, 0x484b0800,
                 0xcbad1c00, 0x4be07c32, 0x4bfe6747]
        assert all(words[a + 4*i] == x for i, x in enumerate(block))
        assert not any(a + 4*i in labels for i in range(1, len(block)))
        assert all(not (m & 3) for i in (0, 3, 5, 8) for m in INFO[a + 4*i]['mask'].values())
        emit('t3d_clip_pair();')
        for i in (1, 2, 6, 9, 11, 12, 16):
            instr(a + 4*i, block[i])
        a += 4 * (len(block) - 1)
        continue
    op, rs, rt, rd, sa, fn = f(w)
    if is_br(w):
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
            emit('SR[31] = %s;' % slot(4, a + 8 - BASE)); instr(a + 4, ds); emit(go(t, a))
        else:  # jr / jalr
            emit('{ u32 t = SR[%d] & 0xFFC;' % rs)
            if fn == 9 and rd: emit('  SR[%d] = %s;' % (rd, slot(4, a + 8 - BASE)))
            instr(a + 4, ds)
            emit('  switch ((t - t3d_vtx_cd) & 0xFFF) {')
            for l in sorted(labels): emit('  case 0x%x: goto L%x;' % (l & 0xFFF, l))
            emit('  default: ACC_STORE_ALL(); ff7_vtx_exitpc = t; return; } }')
        a += 8
        if op in (2, 3) or (op == 0 and fn == 8):
            pass
        continue
    if op == 0x10:   # cop0 is not decoded: hand this instruction to the interpreter with exact state
        emit('{ ACC_STORE_ALL(); ff7_vtx_exitpc = %s; return; } /* cop0 at %x */' % (slot(4, a - BASE), a & 0xFFF)); a += 4; continue
    instr(a, w); a += 1 * 4
L.append('    ACC_STORE_ALL(); ff7_vtx_exitpc = %s; return;' % slot(4, END - BASE))
body = '\n'.join(L)
def slotval(k, r):
    a = BASE + r; w = words.get(a, 0)
    if k == 0: return w & 0xFFFF
    if k == 1: return w & 0x7F
    if k == 2: return (a + 4 + (s16(w & 0xFFFF) << 2)) & 0xFFF
    if k == 3: return (w << 2) & 0xFFC
    return a & 0xFFF
body = body.replace('    /* ', '    /* ')
R8 = range(8)
PRE = '#undef FACC_L\n#define FACC_L ACCLOC_L\n#undef ALW_\n#define ALW_(M, i, v) do { if ((M) & 2) { ACCLOC_MM[i] += ACCLOC_L[i] >> 16; ACCLOC_L[i] = (u16)(v); } } while (0)\n'
PRE += '#define ACC_STORE_ALL() do { u32 mm; ' + ' '.join('mm=ACCLOC_MM[%d]+(ACCLOC_L[%d]>>16); VACC_L[%d]=(i16)ACCLOC_L[%d]; VACC_M[%d]=(i16)mm; VACC_H[%d]=(i16)(mm>>16);' % (i,i,i,i,i,i) for i in R8) + ' } while (0)\n'
PRE += '#define ACC_RELOAD_ALL() do { ' + ' '.join('ACCLOC_L[%d]=(u16)VACC_L[%d]; ACCLOC_MM[%d]=((u32)(u16)VACC_H[%d]<<16)|(u32)(u16)VACC_M[%d];' % (i,i,i,i,i) for i in R8) + ' } while (0)\n'
PRE += '#define ACC_RELOAD_L() do { ' + ' '.join('ACCLOC_MM[%d]+=ACCLOC_L[%d]>>16; ACCLOC_L[%d]=(u16)VACC_L[%d];' % (i,i,i,i) for i in R8) + ' } while (0)\n'
POST = '#undef FACC_L\n#undef ALW_\n#define FACC_L VACC_L\n#define ALW_(M, i, v) do { if ((M) & 2) FACC_L[i] = (v); } while (0)\n'
VID = os.environ.get('T3D_VTX_ID', '')   # set for an extra variant: names get a t3d_vx<ID>_ prefix (rsp_hle/ff7_vtx.h T3D_VTX_EXTRA)
P = 't3d_vx%s_' % VID if VID else ''
SR_ = ', '.join('0x%x' % r for k, r in SLOTS); SK_ = ', '.join(str(k) for k, r in SLOTS); SV_ = ', '.join('0x%x' % slotval(k, r) for k, r in SLOTS)
with open(out, 'w') as fh:
    fh.write('/* GENERATED by tools/ff7/gen_vtx.py from %s - do not edit */\n' % os.path.basename(elf))
    if not VID:
        fh.write('#define FF7_VTX_SIG 0x%08xu\n#define FF7_VTX_BASE 0x%x\n#define FF7_VTX_END 0x%x\n#define FF7_VTX_ENTRY 0x%x\n' % (sig, BASE - 0x1000, END - 0x1000, ENTRY - 0x1000))
        fh.write('#define FF7_VTX_NHASH 0x%08xu /* relocation-normalized class (tools/t3d/t3d_sig.py) */\n#define T3D_VTX_NSLOT %d\n#define T3D_VTX_RSPQ_SLOT %d\n' % (NHASH, len(SLOTS), RSPQ_SLOT[0] if RSPQ_SLOT else -1))
        fh.write('static const u16 t3d_vtx_srel[%d] = { %s };\nstatic const u8 t3d_vtx_skind[%d] = { %s };\n' % (len(SLOTS), SR_, len(SLOTS), SK_))
        fh.write('static u16 T3V[%d] = { %s }; /* values for the build this was generated from; t3d_vtx_reloc() rewrites them */\nstatic s32 t3d_vtx_cd; /* matched base - generated base */\n' % (len(SLOTS), SV_))
        fh.write('#include "ff7_tri_ops.h"\nunsigned int ff7_vtx_exitpc;\n' + PRE + 'static void ff7_vtx_native(void)\n{\n    u32 ACCLOC_L[8], ACCLOC_MM[8];\n    ACC_RELOAD_ALL();\n    goto L%x;\n%s\n}\n' % (ENTRY, body) + POST)
        fh.write('static const t3d_vtx_desc t3d_vx_main_desc = { FF7_VTX_NHASH, FF7_VTX_BASE, FF7_VTX_END, FF7_VTX_ENTRY, T3D_VTX_NSLOT, T3D_VTX_RSPQ_SLOT, t3d_vtx_srel, t3d_vtx_skind, T3V, &t3d_vtx_cd, ff7_vtx_native };\n')
    else:
        fh.write('static const u16 %ssrel[%d] = { %s };\nstatic const u8 %sskind[%d] = { %s };\nstatic u16 %sT3V[%d] = { %s };\nstatic s32 %scd;\n' % (P, len(SLOTS), SR_, P, len(SLOTS), SK_, P, len(SLOTS), SV_, P))
        fh.write('#define T3V %sT3V\n#define t3d_vtx_cd %scd\n' % (P, P))
        fh.write(PRE.replace('#define ACC_STORE_ALL', '#undef ACC_STORE_ALL\n#undef ACC_RELOAD_ALL\n#undef ACC_RELOAD_L\n#define ACC_STORE_ALL') + 'static void %snative(void)\n{\n    u32 ACCLOC_L[8], ACCLOC_MM[8];\n    ACC_RELOAD_ALL();\n    goto L%x;\n%s\n}\n' % (P, ENTRY, body) + POST)
        fh.write('#undef T3V\n#undef t3d_vtx_cd\n')
        fh.write('static const t3d_vtx_desc %sdesc = { 0x%08xu, 0x%x, 0x%x, 0x%x, %d, %d, %ssrel, %sskind, %sT3V, &%scd, %snative };\n' % (P, NHASH, BASE - 0x1000, END - 0x1000, ENTRY - 0x1000, len(SLOTS), RSPQ_SLOT[0] if RSPQ_SLOT else -1, P, P, P, P, P))
print('ok sig %08x nhash %08x slots %d labels %d %s' % (sig, NHASH, len(SLOTS), len(labels), stat))

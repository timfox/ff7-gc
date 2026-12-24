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
       16: 'VADD', 17: 'VSUB', 20: 'VADDC', 21: 'VSUBC', 32: 'VLT', 35: 'VGE', 39: 'VMRG', 42: 'VOR'}
def sel(e, i):
    if e < 2: return i
    if e < 4: return (i & ~1) | (e & 1)
    if e < 8: return (i & 4) | (e - 4)
    return e - 8
L = []
def emit(s): L.append('    ' + s)
SC = {9: 'ADDIU', 8: 'ADDIU', 12: 'ANDI', 13: 'ORI', 14: 'XORI', 15: 'LUI', 0x20: 'LB', 0x21: 'LH', 0x24: 'LBU', 0x25: 'LHU', 0x23: 'LW', 0x28: 'SB', 0x29: 'SH', 0x2b: 'SW', 10: 'SLTI', 11: 'SLTIU'}
stat = dict(alu=0, inl=0, other=0, scalar=0)
def instr(a, w):
    op, rs, rt, rd, sa, fn = f(w)
    stat['scalar'] += 0
    if op == 0:
        if fn in (8, 9, 13): raise Exception('jump/break in slot at %x' % a)
        emit('SPECIAL(0x%08x, 0);' % w)
    elif op in SC: emit('%s(0x%08x);' % (SC[op], w))
    elif op == 0x10: raise Exception('cop0 at %x' % a)
    elif op == 0x32: emit('MWC2_load(0x%08x);' % w)
    elif op == 0x3a: emit('MWC2_store(0x%08x);' % w)
    elif op == 0x12:
        if (rs & 0x10) and fn in LAT:
            e = rs & 15; vt, vs, vd = rt, rd, sa
            stat['alu'] += 1; stat['inl'] += 1
            tls = sorted({sel(e, i) for i in range(8)})
            emit('{ i16 ' + ', '.join('t%d = VR[%d][%d]' % (x, vt, x) for x in tls) + ';')
            for i in range(8): emit('  LN_%s(255, %d, %d, %d, t%d);' % (LAT[fn], vd, vs, i, sel(e, i)))
            emit('}')
        else:
            stat['other'] += 1
            emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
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
def go(t, pc_at):
    if IN(t) and t in labels: return 'goto L%x;' % t
    return '{ ff7_vtx_exitpc = 0x%x; return; }' % (t & 0xFFF)
a = BASE
while a < END:
    w = words[a]
    if a in labels: L.append('L%x:' % a)
    if a in delay: a += 4; continue      # emitted with its branch (a label here would have been dropped)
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
            emit('SR[31] = 0x%x;' % ((a + 8) & 0xFFC)); instr(a + 4, ds); emit(go(t, a))
        else:  # jr / jalr
            emit('{ u32 t = SR[%d] & 0xFFC;' % rs)
            if fn == 9 and rd: emit('  SR[%d] = 0x%x;' % (rd, (a + 8) & 0xFFC))
            instr(a + 4, ds)
            emit('  switch (t) {')
            for l in sorted(labels): emit('  case 0x%x: goto L%x;' % (l & 0xFFF, l))
            emit('  default: ff7_vtx_exitpc = t; return; } }')
        a += 8
        if op in (2, 3) or (op == 0 and fn == 8):
            pass
        continue
    instr(a, w); a += 1 * 4
L.append('    ff7_vtx_exitpc = 0x%x; return;' % (END & 0xFFF))
body = '\n'.join(L)
body = body.replace('    /* ', '    /* ')
with open(out, 'w') as fh:
    fh.write('/* GENERATED by tools/ff7/gen_vtx.py from rsp_tiny3d.elf - do not edit */\n')
    fh.write('#define FF7_VTX_SIG 0x%08xu\n#define FF7_VTX_BASE 0x%x\n#define FF7_VTX_END 0x%x\n#define FF7_VTX_ENTRY 0x%x\n' % (sig, BASE - 0x1000, END - 0x1000, ENTRY - 0x1000))
    fh.write('#include "ff7_tri_ops.h"\nunsigned int ff7_vtx_exitpc;\nstatic void ff7_vtx_native(void)\n{\n    goto L%x;\n%s\n}\n' % (ENTRY, body))
print('ok sig %08x labels %d %s' % (sig, len(labels), stat))

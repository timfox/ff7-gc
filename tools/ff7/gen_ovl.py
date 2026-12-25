#!/usr/bin/env python3
"""Pre-decode a libdragon RSP overlay image (ELF .text) into C for the cxd4 glue (rsp_hle/ff7_ovl.h).

Generalises gen_vtx.py: NO liveness pruning, every instruction keeps its full architectural effect,
and EVERY executable instruction address is an entry point (switch on pc), so the interpreter can hand
over at any instruction boundary and get it back with exact state at any exit:
  - COP0 (DMA, semaphore, SP_STATUS polls, SET_INTR) and BREAK are never run natively: the native code
    returns with pc = that instruction, the interpreter executes it (with its MFC0 timeout / yield logic),
    and the next instruction is an entry point again. Branches whose delay slot holds one of those exit
    at the branch.
  - jr/jalr targets go through a switch over all entry points; unknown targets exit.
  - --load ADDR: the text is position independent (only relative branches) and is loaded at IMEM ADDR
    instead of its link address 0x1000 (libdragon Opus FFT sub-overlays at FFT_OVERLAY_FUNC).
  - --hi ADDR: only the link range [0x1000, ADDR) is generated (and signed); jumps past it exit.
Vector ALU ops: by default every one goes through the same cxd4 COP2_C2[] primitive the interpreter
uses (with the element broadcast pre-decoded), so results are the interpreter's by construction;
--inline uses the inline lane macros of rsp_hle/ff7_tri_ops.h for the common multiply/add ops.
Loads/stores call the cxd4 LWC2/SWC2 primitives directly with decoded operands.
usage: gen_ovl.py overlay.elf out.h PREFIX [--load 0x1740] [--hi 0x1740] [--inline]"""
import argparse, os, struct, subprocess, sys, tempfile
ap = argparse.ArgumentParser()
ap.add_argument('elf'); ap.add_argument('out'); ap.add_argument('P')
ap.add_argument('--load', type=lambda x: int(x, 0), default=0x1000)
ap.add_argument('--hi', type=lambda x: int(x, 0), default=0)
ap.add_argument('--inline', action='store_true')
ap.add_argument('--imem', nargs=2, type=lambda x: int(x, 0), metavar=('LO', 'HI'), help='ELF arg is a 4 KB IMEM dump (work/speed-v001/dumps, never in git): translate IMEM [LO,HI)')
ap.add_argument('--cop0', action='store_true', help='run MFC0/MTC0 natively through the interpreter COP0() (stop after a DMA into IMEM or SP halt/yield)')
ap.add_argument('--generic', default='', help='comma list of ls,sc,vu: emit the interpreter\'s generic decode calls for that class (debug)')
A = ap.parse_args()
GEN = set(x for x in A.generic.split(',') if x)
elf, out, P = A.elf, A.out, A.P
OBJCOPY = os.environ.get('OBJCOPY', 'mips64-elf-objcopy')
LINK = 0x1000
if A.imem:
    data = open(elf, 'rb').read()
    if len(data) != 0x1000: sys.exit('IMEM dump must be 4096 bytes')
    data = data[A.imem[0]:A.imem[1]]; LINK = 0x1000 + A.imem[0]; A.load = LINK
else:
    with tempfile.TemporaryDirectory() as td:
        b = os.path.join(td, 't.bin')
        subprocess.check_call([OBJCOPY, '-O', 'binary', '-j', '.text', elf, b])
        data = open(b, 'rb').read()
n = len(data) & ~3
if A.hi: n = min(n, A.hi - LINK)
BASE = A.load
END = BASE + n
if END > 0x2000: sys.exit('text does not fit in IMEM')
REL = BASE != LINK
words = {BASE + o: struct.unpack('>I', data[o:o + 4])[0] for o in range(0, n, 4)}
sig = 0
for a in range(BASE, END, 4): sig = (sig * 31 + words[a]) & 0xFFFFFFFF
s16 = lambda x: x - 0x10000 if x & 0x8000 else x
def f(w): return (w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63)
def is_br(w):
    op, rs, rt, rd, sa, fn = f(w)
    return op in (1, 2, 3, 4, 5, 6, 7) or (op == 0 and fn in (8, 9))
def no_native_slot(w):
    op, rs, rt, rd, sa, fn = f(w)
    return op == 0x10 or (op == 0 and fn == 13)   # COP0, BREAK
def no_native(w):
    op, rs, rt, rd, sa, fn = f(w)
    return (op == 0x10 and not A.cop0) or (op == 0 and fn == 13)
if REL:
    for a, w in words.items():
        if f(w)[0] in (2, 3): sys.exit('absolute j/jal at %x in a relocated overlay' % a)
delay = {a + 4 for a, w in words.items() if is_br(w)}
bad_br = {a for a, w in words.items() if is_br(w) and (a + 4 not in words or no_native_slot(words[a + 4]))}
labels = {a for a, w in words.items() if a not in delay and not no_native(w) and a not in bad_br}
LAT = {0: 'VMULF', 4: 'VMUDL', 5: 'VMUDM', 6: 'VMUDN', 7: 'VMUDH', 8: 'VMACF', 12: 'VMADL', 13: 'VMADM', 14: 'VMADN', 15: 'VMADH',
       16: 'VADD', 17: 'VSUB', 20: 'VADDC', 21: 'VSUBC', 32: 'VLT', 35: 'VGE', 39: 'VMRG', 42: 'VOR'}
LWN = ['LBV', 'LSV', 'LLV', 'LDV', 'LQV', 'LRV', 'LPV', 'LUV', 'LHV', 'LFV', None, 'LTV']
SWN = ['SBV', 'SSV', 'SLV', 'SDV', 'SQV', 'SRV', 'SPV', 'SUV', 'SHV', 'SFV', 'SWV', 'STV']
def sel(e, i):
    if e < 2: return i
    if e < 4: return (i & ~1) | (e & 1)
    if e < 8: return (i & 4) | (e - 4)
    return e - 8
L = []
def emit(s): L.append('    ' + s)
SC = {0x20: 'LB', 0x21: 'LH', 0x24: 'LBU', 0x25: 'LHU', 0x23: 'LW', 0x28: 'SB', 0x29: 'SH', 0x2b: 'SW', 10: 'SLTI', 11: 'SLTIU'}
RR = {0o40: '+', 0o41: '+', 0o42: '-', 0o43: '-', 0o44: '&', 0o45: '|', 0o46: '^'}
stat = dict(alu=0, inl=0, other=0, exits=0)
def EXIT(pc): return '{ ff7_%s_exitpc = 0x%x; return; }' % (P, pc & 0xFFF)
def instr(a, w):
    op, rs, rt, rd, sa, fn = f(w)
    imm = w & 0xFFFF
    if op == 0 and 'sc' in GEN:
        if fn in (8, 9, 13): raise Exception('jump/break in slot at %x' % a)
        emit('SPECIAL(0x%08x, 0);' % w); return
    if op in (8, 9, 12, 13, 14, 15) and 'sc' in GEN:
        emit('%s(0x%08x);' % ({8: 'ADDIU', 9: 'ADDIU', 12: 'ANDI', 13: 'ORI', 14: 'XORI', 15: 'LUI'}[op], w)); return
    if op in (0x32, 0x3a) and 'ls' in GEN:
        emit('MWC2_%s(0x%08x);' % ('load' if op == 0x32 else 'store', w)); return
    if op == 0x12 and 'vu' in GEN:
        emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w)); return
    if op == 0:
        if fn in (8, 9, 13): raise Exception('jump/break in slot at %x' % a)
        if rd == 0 and fn in (0, 2, 3, 4, 6, 7, 0o40, 0o41, 0o42, 0o43, 0o44, 0o45, 0o46, 0o47, 0o52, 0o53): return  # writes $zero only
        if fn == 0: emit('SR[%d] = SR[%d] << %d;' % (rd, rt, sa))
        elif fn == 2: emit('SR[%d] = (u32)SR[%d] >> %d;' % (rd, rt, sa))
        elif fn == 3: emit('SR[%d] = (u32)((s32)SR[%d] >> %d);' % (rd, rt, sa))
        elif fn == 4: emit('SR[%d] = SR[%d] << (SR[%d] & 31);' % (rd, rt, rs))
        elif fn == 6: emit('SR[%d] = (u32)SR[%d] >> (SR[%d] & 31);' % (rd, rt, rs))
        elif fn == 7: emit('SR[%d] = (u32)((s32)SR[%d] >> (SR[%d] & 31));' % (rd, rt, rs))
        elif fn in RR: emit('SR[%d] = SR[%d] %s SR[%d];' % (rd, rs, RR[fn], rt))
        elif fn == 0o47: emit('SR[%d] = ~(SR[%d] | SR[%d]);' % (rd, rs, rt))
        elif fn == 0o52: emit('SR[%d] = (s32)SR[%d] < (s32)SR[%d];' % (rd, rs, rt))
        elif fn == 0o53: emit('SR[%d] = (u32)SR[%d] < (u32)SR[%d];' % (rd, rs, rt))
        else: emit('SPECIAL(0x%08x, 0);' % w)
    elif op in (8, 9, 12, 13, 14, 15):
        if rt == 0: return
        if op in (8, 9): emit('SR[%d] = SR[%d] + (u32)%d;' % (rt, rs, s16(imm)))
        elif op == 12: emit('SR[%d] = SR[%d] & 0x%x;' % (rt, rs, imm))
        elif op == 13: emit('SR[%d] = SR[%d] | 0x%x;' % (rt, rs, imm))
        elif op == 14: emit('SR[%d] = SR[%d] ^ 0x%x;' % (rt, rs, imm))
        else: emit('SR[%d] = 0x%xu;' % (rt, imm << 16))
    elif op in SC: emit('%s(0x%08x);' % (SC[op], w))
    elif op in (0x32, 0x3a):
        el = (w >> 7) & 15; off = w & 127
        off = off - 128 if off & 64 else off
        tab = LWN if op == 0x32 else SWN
        nm = tab[rd] if rd < len(tab) else None
        if nm: emit('%s(%d, %d, %d, %d);' % (nm, rt, el, off, rs))
        else: emit('MWC2_%s(0x%08x);' % ('load' if op == 0x32 else 'store', w))
    elif op == 0x12:
        if (rs & 0x10):
            e = rs & 15; vt, vs, vd = rt, rd, sa
            stat['alu'] += 1
            if A.inline and fn in LAT:
                stat['inl'] += 1
                tls = sorted({sel(e, i) for i in range(8)})
                emit('{ i16 ' + ', '.join('t%d = VR[%d][%d]' % (x, vt, x) for x in tls) + ';')
                for i in range(8): emit('  LN_%s(255, %d, %d, %d, t%d);' % (LAT[fn], vd, vs, i, sel(e, i)))
                emit('}')
            else:
                # exactly the interpreter's COP2 case 020..037 path (non-SSE2), broadcast pre-decoded
                if e < 2: src = '&VR[%d][0]' % vt; pre = ''
                else:
                    src = 'ff7_ovl_sh'
                    pre = ' '.join('ff7_ovl_sh[%d] = VR[%d][%d];' % (i, vt, sel(e, i)) for i in range(8)) + ' '
                emit('{ inst_word = 0x%08x; fvu_dst = &VR[%d][0]; %sCOP2_C2[%d](&VR[%d][0], %s); if (fvu_direct) fvu_direct = 0; else vector_copy(&VR[%d][0], &V_result[0]); }'
                     % (w, vd, pre, fn, vs, src, vd))
        else:
            stat['other'] += 1
            emit('inst_word = 0x%08x; COP2(0x%08x);' % (w, w))
    else:
        stat['exits'] += 1
        emit(EXIT(a))
def cond(w):
    op, rs, rt, rd, sa, fn = f(w)
    if op == 4: return 'SR[%d] == SR[%d]' % (rs, rt)
    if op == 5: return 'SR[%d] != SR[%d]' % (rs, rt)
    if op == 6: return '(s32)SR[%d] <= 0' % rs
    if op == 7: return '(s32)SR[%d] > 0' % rs
    if op == 1 and rt in (0, 16): return '(s32)SR[%d] < 0' % rs
    if op == 1 and rt in (1, 17): return '(s32)SR[%d] >= 0' % rs
    raise Exception('cond %08x' % w)
def go(t):
    t = (t & 0xFFF) | 0x1000
    if t in labels: return 'goto L%x;' % t
    stat['exits'] += 1
    return EXIT(t)
a = BASE
while a < END:
    w = words[a]
    if a in labels: L.append('L%x:' % a)
    if a in delay and not (a - 4 in bad_br):
        a += 4; continue          # emitted together with its branch
    op, rs, rt, rd, sa, fn = f(w)
    if no_native(w) or a in bad_br:
        emit(EXIT(a)); a += 4; continue
    if is_br(w):
        ds = words[a + 4]
        emit('/* %x */' % a)
        if op in (4, 5, 6, 7) or op == 1:
            if op == 1 and rt not in (0, 1, 16, 17): raise Exception('regimm %08x at %x' % (w, a))
            t = a + 4 + (s16(w & 0xFFFF) << 2)
            emit('{ u32 c = (%s);' % cond(w))
            if op == 1 and rt in (16, 17): emit('  SR[31] = 0x%x;' % ((a + 8) & 0xFFC))
            instr(a + 4, ds)
            emit('  if (c) %s }' % go(t))
        elif op == 2:
            t = ((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000
            instr(a + 4, ds); emit(go(t))
        elif op == 3:
            t = ((w & 0x3FFFFFF) << 2) & 0xFFC | 0x1000
            emit('SR[31] = 0x%x;' % ((a + 8) & 0xFFC)); instr(a + 4, ds); emit(go(t))
        else:  # jr / jalr
            emit('{ u32 t = SR[%d] & 0xFFC;' % rs)
            if fn == 9 and rd: emit('  SR[%d] = 0x%x;' % (rd, (a + 8) & 0xFFC))
            instr(a + 4, ds)
            emit('  ff7_%s_exitpc = t; goto DISPATCH; }' % P)
        a += 8
        continue
    if op == 0x10:
        emit('/* %x */' % a)
        emit('COP0(0x%08x); if (ff7_imem_gen != g0 || (GET_RCP_REG(SP_STATUS_REG) & SP_STATUS_HALT)) { ff7_aot_halt = (GET_RCP_REG(SP_STATUS_REG) & SP_STATUS_HALT) != 0; ff7_%s_exitpc = 0x%x; return; }' % (w, P, (a + 4) & 0xFFF))
        a += 4; continue
    instr(a, w); a += 4
L.append('    ' + EXIT(END))
lbl = [0] * 1024
for t in labels: lbl[(t >> 2) & 1023] = 1
cases = '\n'.join('    case 0x%x: goto L%x;' % (t & 0xFFF, t) for t in sorted(labels))
with open(out, 'w') as fh:
    fh.write('/* GENERATED by tools/ff7/gen_ovl.py from %s (%s) - do not edit */\n' % (os.path.basename(elf), ' '.join(sys.argv[4:])))
    fh.write('#define FF7_%s_SIG 0x%08xu\n#define FF7_%s_BASE 0x%x\n#define FF7_%s_END 0x%x\n' % (P.upper(), sig, P.upper(), BASE - 0x1000, P.upper(), END - 0x1000))
    fh.write('static const unsigned char ff7_%s_entry[1024] = {%s};\n' % (P, ','.join(map(str, lbl))))
    fh.write('static unsigned int ff7_%s_exitpc;\n' % P)
    fh.write('static void ff7_%s_native(u32 pc)\n{\n    u32 g0 = ff7_imem_gen; (void)g0;\n    ff7_%s_exitpc = pc;\nDISPATCH:\n    switch (ff7_%s_exitpc) {\n%s\n    default: return;\n    }\n%s\n}\n'
             % (P, P, P, cases, '\n'.join(L)))
print('ok %s sig %08x imem %x..%x entries %d %s' % (P, sig, BASE - 0x1000, END - 0x1000, len(labels), stat))

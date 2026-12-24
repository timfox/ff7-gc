/* Plain RSP scalar interpreter used as a debugging reference for non-OSTask
 * microcode (libdragon rspq). Scalar unit + vector load/store + mfc2/mtc2 only;
 * vector ALU ops are counted and skipped (not implemented yet). Correct enough
 * to run the rspq kernel loop, slow, not meant for playable speed. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "hle_internal.h"
#include "hle_external.h"
#include "rsp_interp.h"
#include "../main/ff7_diag.h"

#define SPS_HALT 0x1
#define SPS_BROKE 0x2
#define SPS_INTR_ON_BREAK 0x40

unsigned int rsp_interp_vec_skipped;
int rsp_interp_ran;
unsigned int rsp_interp_last_instr;
unsigned int rsp_interp_last_pc;

static uint32_t rd32(const uint8_t *p) { return ((uint32_t)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3]; }
static void wr32(uint8_t *p, uint32_t v) { p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v; }

struct rsp_t {
    struct hle_t *h;
    uint32_t r[32];
    uint8_t v[32][16];
    uint16_t vctl[3];
    int64_t acc[8];
    uint32_t dpc_reg[8];
    uint32_t pc;
    int halted;
};

static void sp_dma(struct rsp_t *s, uint32_t len, int to_rdram)
{
    struct hle_t *h = s->h;
    uint32_t length = (len & 0xfff) + 1;
    uint32_t count = ((len >> 12) & 0xff) + 1;
    uint32_t skip = (len >> 20) & 0xfff;
    uint32_t mem = *h->sp_mem_addr & 0x1ff8;
    uint32_t dram = *h->sp_dram_addr & 0xfffff8;
    uint32_t bank = mem & 0x1000;
    length = (length + 7) & ~7u;
    for (uint32_t c = 0; c < count; c++) {
        for (uint32_t i = 0; i < length; i++) {
            uint32_t m = bank | ((mem + i) & 0xfff);
            uint8_t *mp = (m & 0x1000) ? &h->imem[m & 0xfff] : &h->dmem[m & 0xfff];
            uint32_t d = dram + i;
            if (d >= 0x800000) { if (!to_rdram) *mp = 0; continue; }
            if (to_rdram) h->dram[d] = *mp; else *mp = h->dram[d];
        }
        mem = (mem + length) & 0xfff; dram += length + skip;
    }
    *h->sp_mem_addr = bank | (mem & 0xfff);
    *h->sp_dram_addr = dram;
}

static void status_write(struct rsp_t *s, uint32_t w)
{
    struct hle_t *h = s->h;
    uint32_t *st = h->sp_status;
    if ((w & 3) == 1) *st &= ~SPS_HALT, s->halted = 0;
    if ((w & 3) == 2) { *st |= SPS_HALT; s->halted = 1; }
    if (w & 4) *st &= ~SPS_BROKE;
    if ((w & 0x18) == 0x08) *h->mi_intr &= ~MI_INTR_SP;
    if ((w & 0x18) == 0x10) *h->mi_intr |= MI_INTR_SP;
    if ((w & 0x60) == 0x20) *st &= ~0x20u;
    if ((w & 0x60) == 0x40) *st |= 0x20;
    if ((w & 0x180) == 0x080) *st &= ~SPS_INTR_ON_BREAK;
    if ((w & 0x180) == 0x100) *st |= SPS_INTR_ON_BREAK;
    for (int i = 0; i < 8; i++) {          /* signals 0..7 at status bits 7..14 */
        uint32_t clr = 1u << (9 + 2*i), set = 1u << (10 + 2*i), bit = 1u << (7 + i);
        if (i == 0) { clr = 1u << 9; set = 1u << 10; }
        if ((w & (clr|set)) == clr) *st &= ~bit;
        if ((w & (clr|set)) == set) *st |= bit;
    }
}

static uint32_t cop0_read(struct rsp_t *s, int n)
{
    struct hle_t *h = s->h;
    switch (n) {
    case 0: return *h->sp_mem_addr;
    case 1: return *h->sp_dram_addr;
    case 2: return *h->sp_rd_length;
    case 3: return *h->sp_wr_length;
    case 4: return *h->sp_status;
    case 5: return 0;   /* dma full */
    case 6: return 0;   /* dma busy */
    case 7: { uint32_t v = *h->sp_semaphore; *h->sp_semaphore = 1; return v; }
    default: return s->dpc_reg[n & 7];
    }
}

static void cop0_write(struct rsp_t *s, int n, uint32_t v)
{
    struct hle_t *h = s->h;
    switch (n) {
    case 0: *h->sp_mem_addr = v & 0x1ff8; break;
    case 1: *h->sp_dram_addr = v & 0xfffff8; break;
    case 2: *h->sp_rd_length = v; sp_dma(s, v, 0); break;
    case 3: *h->sp_wr_length = v; sp_dma(s, v, 1); break;
    case 4: status_write(s, v); break;
    case 7: *h->sp_semaphore = 0; break;
    default: s->dpc_reg[n & 7] = v; break;   /* RDP command list: not executed here */
    }
}

static void vec_ls(struct rsp_t *s, uint32_t op, int store)
{
    uint8_t *dmem = s->h->dmem;
    int base = (op >> 21) & 31, vt = (op >> 16) & 31, f = (op >> 11) & 31, e = (op >> 7) & 15;
    int off = op & 0x7f; if (off & 0x40) off -= 0x80;
    uint8_t *vr = s->v[vt];
    static const int shift[] = {0,1,2,3,4,4,3,3,3,3,0,0};
    if (f > 11) { rsp_interp_vec_skipped++; return; }
    uint32_t a = (s->r[base] + (off << shift[f]));
    switch (f) {
    case 0: case 1: case 2: case 3: {                 /* B S L D */
        int n = 1 << f;
        for (int i = 0; i < n; i++) {
            uint8_t *m = &dmem[(a + i) & 0xfff]; int k = (e + i) & 15;
            if (store) *m = vr[k]; else vr[k] = *m;
        }
        break; }
    case 4: {                                          /* Q */
        int n = 16 - (a & 15);
        for (int i = 0; i < n; i++) {
            uint8_t *m = &dmem[(a + i) & 0xfff]; int k = (e + i) & 15;
            if (store) *m = vr[k]; else vr[k] = *m;
        }
        break; }
    case 5: {                                          /* R */
        int n = a & 15, b = a & ~15u;
        for (int i = 0; i < n; i++) {
            uint8_t *m = &dmem[(b + i) & 0xfff]; int k = (16 - n + i + e) & 15;
            if (store) *m = vr[k]; else vr[(16 - n + i) & 15] = *m;
        }
        break; }
    default: rsp_interp_vec_skipped++; break;          /* P U H F W T */
    }
}

/* ---- vector unit (VU): subset needed by libdragon rspq/rdpq kernels ---- */
static int64_t sx48(int64_t a) { return (a << 16) >> 16; }
static int32_t sclamp(int64_t x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : (int32_t)x; }
static uint16_t clamp_lo(int64_t acc) { int64_t x = acc >> 16; return x < -32768 ? 0 : x > 32767 ? 0xffff : (uint16_t)acc; }
static uint16_t clamp_u(int64_t acc) { int64_t x = acc >> 16; return x < 0 ? 0 : x > 32767 ? 0xffff : (uint16_t)x; }
static uint16_t vlane(struct rsp_t *s, int r, int i) { return (s->v[r][2*i] << 8) | s->v[r][2*i+1]; }
static void vset(struct rsp_t *s, int r, int i, uint16_t x) { s->v[r][2*i] = x >> 8; s->v[r][2*i+1] = x; }
static int bsel(int e, int i)
{
    if (e < 2) return i;
    if (e < 4) return (i & ~1) | (e & 1);
    if (e < 8) return (i & ~3) | (e & 3);
    return e & 7;
}

static void vec_alu(struct rsp_t *s, uint32_t op)
{
    int e = (op >> 21) & 15, vt = (op >> 16) & 31, vs = (op >> 11) & 31, vd = (op >> 6) & 31, f = op & 63;
    uint16_t vco = s->vctl[0], vcc = s->vctl[1];
    uint16_t nco = vco, ncc = vcc;
    uint16_t res[8], tl[8];
    for (int i = 0; i < 8; i++) tl[i] = vlane(s, vt, bsel(e, i));
    if (f == 0x1d) {                                    /* VSAR */
        for (int i = 0; i < 8; i++) { int sh = e == 8 ? 32 : e == 9 ? 16 : 0; res[i] = (e >= 8 && e <= 10) ? (uint16_t)(s->acc[i] >> sh) : 0; }
        for (int i = 0; i < 8; i++) vset(s, vd, i, res[i]);
        return;
    }
    if (f == 0x33) {                                    /* VMOV */
        int de = vs & 7;
        vset(s, vd, de, tl[de]);
        for (int i = 0; i < 8; i++) s->acc[i] = (s->acc[i] & ~0xffffLL) | tl[i];
        return;
    }
    if (f == 0x37) return;                              /* VNOP */
    if (f >= 0x30 || f == 2 || f == 3 || f == 0xa || f == 0xb || (f >= 0x24 && f <= 0x26)) {
        rsp_interp_vec_skipped++; return;               /* RCP/RSQ, RND*, MULQ/MACQ, VCL/VCH/VCR */
    }
    for (int i = 0; i < 8; i++) {
        int32_t a = (int16_t)vlane(s, vs, i), b = (int16_t)tl[i];
        uint32_t au = (uint16_t)a, bu = (uint16_t)b;
        int64_t *ac = &s->acc[i];
        int car = (vco >> i) & 1, ne = (vco >> (8 + i)) & 1;
        int64_t r;
        switch (f) {
        case 0x00: *ac = sx48((int64_t)a * b * 2 + 0x8000); res[i] = sclamp(*ac >> 16); break;
        case 0x01: *ac = sx48((int64_t)a * b * 2 + 0x8000); res[i] = clamp_u(*ac); break;
        case 0x04: *ac = (int64_t)((au * bu) >> 16); res[i] = clamp_lo(*ac); break;
        case 0x05: *ac = sx48((int64_t)a * (int64_t)bu); res[i] = sclamp(*ac >> 16); break;
        case 0x06: *ac = sx48((int64_t)au * b); res[i] = clamp_lo(*ac); break;
        case 0x07: *ac = sx48(((int64_t)a * b) << 16); res[i] = sclamp(*ac >> 16); break;
        case 0x08: *ac = sx48(*ac + (int64_t)a * b * 2); res[i] = sclamp(*ac >> 16); break;
        case 0x09: *ac = sx48(*ac + (int64_t)a * b * 2); res[i] = clamp_u(*ac); break;
        case 0x0c: *ac = sx48(*ac + (int64_t)((au * bu) >> 16)); res[i] = clamp_lo(*ac); break;
        case 0x0d: *ac = sx48(*ac + (int64_t)a * (int64_t)bu); res[i] = sclamp(*ac >> 16); break;
        case 0x0e: *ac = sx48(*ac + (int64_t)au * b); res[i] = clamp_lo(*ac); break;
        case 0x0f: *ac = sx48(*ac + (((int64_t)a * b) << 16)); res[i] = sclamp(*ac >> 16); break;
        case 0x10: r = a + b + car; *ac = (*ac & ~0xffffLL) | (r & 0xffff); res[i] = sclamp(r); break;
        case 0x11: r = a - b - car; *ac = (*ac & ~0xffffLL) | (r & 0xffff); res[i] = sclamp(r); break;
        case 0x13: r = a < 0 ? -(int64_t)b : a == 0 ? 0 : b; *ac = (*ac & ~0xffffLL) | (r & 0xffff); res[i] = sclamp(r); break;
        case 0x14: r = (int64_t)au + bu; *ac = (*ac & ~0xffffLL) | (r & 0xffff); res[i] = r; nco = (nco & ~(1 << i)) | (((r >> 16) & 1) << i); break;
        case 0x15: r = (int64_t)au - bu; *ac = (*ac & ~0xffffLL) | (r & 0xffff); res[i] = r;
                   nco = (nco & ~(1 << i)) | ((r < 0) << i); nco = (nco & ~(1 << (8 + i))) | (((r & 0xffff) != 0) << (8 + i)); break;
        case 0x20: { int c = a < b || (a == b && ne && car); res[i] = c ? a : b; ncc = (ncc & ~(1 << i)) | (c << i); break; }
        case 0x21: { int c = a == b && !ne; res[i] = c ? a : b; ncc = (ncc & ~(1 << i)) | (c << i); break; }
        case 0x22: { int c = a != b || ne; res[i] = c ? a : b; ncc = (ncc & ~(1 << i)) | (c << i); break; }
        case 0x23: { int c = a > b || (a == b && !(ne && car)); res[i] = c ? a : b; ncc = (ncc & ~(1 << i)) | (c << i); break; }
        case 0x27: res[i] = ((vcc >> i) & 1) ? a : b; break;
        case 0x28: res[i] = a & b; break;
        case 0x29: res[i] = ~(a & b); break;
        case 0x2a: res[i] = a | b; break;
        case 0x2b: res[i] = ~(a | b); break;
        case 0x2c: res[i] = a ^ b; break;
        case 0x2d: res[i] = ~(a ^ b); break;
        default: res[i] = vlane(s, vd, i); break;
        }
        if (f >= 0x20 && f <= 0x2d) *ac = (*ac & ~0xffffLL) | res[i];
    }
    if (f >= 0x20 && f <= 0x23) { ncc &= 0x00ff; nco = 0; }
    if (f == 0x10 || f == 0x11 || f == 0x13 || f == 0x27) nco = (f == 0x13 || f == 0x27) ? nco : 0;
    if (f == 0x10 || f == 0x11) nco = 0;
    if (f == 0x27) nco = 0;
    s->vctl[0] = nco; s->vctl[1] = ncc;
    for (int i = 0; i < 8; i++) vset(s, vd, i, res[i]);
}

static void do_break(struct rsp_t *s)
{
    struct hle_t *h = s->h;
    *h->sp_status |= SPS_BROKE | SPS_HALT;
    s->halted = 1;
    if (*h->sp_status & SPS_INTR_ON_BREAK) *h->mi_intr |= MI_INTR_SP;
}

unsigned int rsp_interp_run(struct hle_t *h, unsigned int max_instr)
{
    static unsigned int kick_ctr; unsigned int kicknum = kick_ctr++;
    static struct rsp_t s;           /* regs persist across kicks, as on hardware */
    s.h = h; s.halted = 0; rsp_interp_ran = 1;
    s.pc = *h->sp_pc & 0xffc;
#ifdef FF7_DIAG
    if (kicknum == 8) {
        uint32_t ptr = rd32(&h->dmem[0x1dc]) & 0x7fffff;
        ff7_diag_printf("K8 ptr=%06x dmem1dc=%08x gp(r28)=%x", ptr, rd32(&h->dmem[0x1dc]), s.r[28]);
        for (int o = 0; o < 0x100; o += 16)
            ff7_diag_printf("K8 dmem%03x: %08x %08x %08x %08x", 0xa0 + o, rd32(&h->dmem[0xa0+o]), rd32(&h->dmem[0xa4+o]), rd32(&h->dmem[0xa8+o]), rd32(&h->dmem[0xac+o]));
        for (int o = -0x40; o < 0x60; o += 16)
            ff7_diag_printf("K8 ram%06x: %08x %08x %08x %08x", ptr + o, rd32(&h->dram[ptr+o]), rd32(&h->dram[ptr+o+4]), rd32(&h->dram[ptr+o+8]), rd32(&h->dram[ptr+o+12]));
    }
#endif
    s.r[0] = 0;
    unsigned int n = 0;
    uint32_t npc = s.pc + 4; int delay = 0; uint32_t target = 0;
    (void)delay;
    while (!s.halted && n < max_instr) {
        uint32_t pc = s.pc, op = rd32(&h->imem[pc & 0xfff]);
        rsp_interp_last_pc = pc; rsp_interp_last_instr = op;
        uint32_t nn = (npc + 4) & 0xffc, next = npc & 0xffc;
        int rs = (op >> 21) & 31, rt = (op >> 16) & 31, rd = (op >> 11) & 31, sa = (op >> 6) & 31;
        int32_t simm = (int16_t)op; uint32_t uimm = op & 0xffff;
        uint32_t *R = s.r;
        int branch = 0; uint32_t btarget = 0;
        switch (op >> 26) {
        case 0x00:
            switch (op & 63) {
            case 0x00: R[rd] = R[rt] << sa; break;
            case 0x02: R[rd] = R[rt] >> sa; break;
            case 0x03: R[rd] = (int32_t)R[rt] >> sa; break;
            case 0x04: R[rd] = R[rt] << (R[rs] & 31); break;
            case 0x06: R[rd] = R[rt] >> (R[rs] & 31); break;
            case 0x07: R[rd] = (int32_t)R[rt] >> (R[rs] & 31); break;
            case 0x08: branch = 1; btarget = R[rs] & 0xffc; break;
            case 0x09: { uint32_t t = R[rs] & 0xffc; R[rd] = next + 0; branch = 1; btarget = t; R[rd] = (npc + 4) & 0xffc; break; }
            case 0x0d: do_break(&s); break;
            case 0x20: case 0x21: R[rd] = R[rs] + R[rt]; break;
            case 0x22: case 0x23: R[rd] = R[rs] - R[rt]; break;
            case 0x24: R[rd] = R[rs] & R[rt]; break;
            case 0x25: R[rd] = R[rs] | R[rt]; break;
            case 0x26: R[rd] = R[rs] ^ R[rt]; break;
            case 0x27: R[rd] = ~(R[rs] | R[rt]); break;
            case 0x2a: R[rd] = (int32_t)R[rs] < (int32_t)R[rt]; break;
            case 0x2b: R[rd] = R[rs] < R[rt]; break;
            default: break;
            }
            break;
        case 0x01: {
            int c = (int32_t)R[rs]; int taken = 0, link = 0;
            switch (rt) { case 0: taken = c < 0; break; case 1: taken = c >= 0; break;
                          case 16: taken = c < 0; link = 1; break; case 17: taken = c >= 0; link = 1; break; }
            if (link) R[31] = (npc + 4) & 0xffc;
            if (taken) { branch = 1; btarget = (npc + (simm << 2)) & 0xffc; }
            break; }
        case 0x02: branch = 1; btarget = (op << 2) & 0xffc; break;
        case 0x03: R[31] = (npc + 4) & 0xffc; branch = 1; btarget = (op << 2) & 0xffc; break;
        case 0x04: if (R[rs] == R[rt]) { branch = 1; btarget = (npc + (simm << 2)) & 0xffc; } break;
        case 0x05: if (R[rs] != R[rt]) { branch = 1; btarget = (npc + (simm << 2)) & 0xffc; } break;
        case 0x06: if ((int32_t)R[rs] <= 0) { branch = 1; btarget = (npc + (simm << 2)) & 0xffc; } break;
        case 0x07: if ((int32_t)R[rs] > 0) { branch = 1; btarget = (npc + (simm << 2)) & 0xffc; } break;
        case 0x08: case 0x09: R[rt] = R[rs] + simm; break;
        case 0x0a: R[rt] = (int32_t)R[rs] < simm; break;
        case 0x0b: R[rt] = R[rs] < (uint32_t)simm; break;
        case 0x0c: R[rt] = R[rs] & uimm; break;
        case 0x0d: R[rt] = R[rs] | uimm; break;
        case 0x0e: R[rt] = R[rs] ^ uimm; break;
        case 0x0f: R[rt] = uimm << 16; break;
        case 0x10:
            if (rs == 0) R[rt] = cop0_read(&s, rd);
            else if (rs == 4) cop0_write(&s, rd, R[rt]);
            break;
        case 0x12:
            if (op & 0x2000000) vec_alu(&s, op);
            else if (rs == 0) { uint8_t *p = s.v[rd]; int e = (op >> 7) & 15;
                R[rt] = (int32_t)(int16_t)((p[e] << 8) | p[(e + 1) & 15]); }
            else if (rs == 4) { uint8_t *p = s.v[rd]; int e = (op >> 7) & 15;
                p[e] = R[rt] >> 8; if (e < 15) p[e + 1] = R[rt]; }
            else if (rs == 2) R[rt] = (int32_t)(int16_t)(rd < 3 ? s.vctl[rd] : 0);
            else if (rs == 6) { if (rd < 3) s.vctl[rd] = R[rt]; }
            break;
        case 0x20: R[rt] = (int8_t)h->dmem[(R[rs] + simm) & 0xfff]; break;
        case 0x21: { uint32_t a = R[rs] + simm; R[rt] = (int16_t)((h->dmem[a & 0xfff] << 8) | h->dmem[(a + 1) & 0xfff]); break; }
        case 0x23: { uint32_t a = R[rs] + simm; uint32_t v = 0; for (int i = 0; i < 4; i++) v = (v << 8) | h->dmem[(a + i) & 0xfff]; R[rt] = v; break; }
        case 0x24: R[rt] = h->dmem[(R[rs] + simm) & 0xfff]; break;
        case 0x25: { uint32_t a = R[rs] + simm; R[rt] = (h->dmem[a & 0xfff] << 8) | h->dmem[(a + 1) & 0xfff]; break; }
        case 0x27: { uint32_t a = R[rs] + simm; uint32_t v = 0; for (int i = 0; i < 4; i++) v = (v << 8) | h->dmem[(a + i) & 0xfff]; R[rt] = v; break; }
        case 0x28: h->dmem[(R[rs] + simm) & 0xfff] = R[rt]; break;
        case 0x29: { uint32_t a = R[rs] + simm; h->dmem[a & 0xfff] = R[rt] >> 8; h->dmem[(a + 1) & 0xfff] = R[rt]; break; }
        case 0x2b: { uint32_t a = R[rs] + simm; for (int i = 0; i < 4; i++) h->dmem[(a + i) & 0xfff] = R[rt] >> (24 - 8 * i); break; }
        case 0x32: vec_ls(&s, op, 0); break;
        case 0x3a: vec_ls(&s, op, 1); break;
        default: break;
        }
        R[0] = 0;
        FF7_DIAG_CALL(ff7_diag_rsp_trace(kicknum, n, pc, op, ((op & 0xfc00003f) == 8) ? R[rs] : R[rt]));
        n++;
        /* advance: s.pc -> npc -> (branch ? btarget : npc+4) */
        (void)nn; (void)target; (void)wr32;
        if (branch) { s.pc = npc & 0xffc; npc = btarget; }
        else { s.pc = npc & 0xffc; npc = (npc + 4) & 0xffc; }
        /* delay slot semantics: after a branch, the next instr (delay slot) executes at old npc, then jumps */
        (void)delay;
    }
    *h->sp_pc = s.pc & 0xffc;
    if (!s.halted) { *h->sp_status |= SPS_HALT; }   /* instruction budget exhausted */
    return n;
}

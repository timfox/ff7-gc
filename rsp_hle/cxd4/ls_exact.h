/*
 * Exact RSP vector load/store semantics for the cases cxd4 does not implement
 * (odd elements, unaligned addresses, LFV/SFV/LTV/STV/SWV corner cases).
 *
 * cxd4 handles the common aligned cases with fast hand-written code and used to
 * print a message and skip the instruction for everything else.  libdragon's
 * Opus decoder (lfv) and mixer (unaligned sqv) hit those paths, which silently
 * dropped DMEM writes / vector loads and produced full-scale garbage in the mix.
 *
 * Semantics follow the ares N64 RSP interpreter (ares-emulator/ares,
 * ares/n64/rsp/interpreter-vpu.cpp, ISC license), which is validated against
 * hardware test ROMs.  Byte n of a vector register is the n-th byte in
 * big-endian order (byte 0 = high byte of element 0); DMEM addresses wrap at 4 KB.
 */
#ifndef CXD4_LS_EXACT_H
#define CXD4_LS_EXACT_H

#define EX_RB(a)     ((unsigned)DMEM[BES((a) & 0xFFFu)])
#define EX_WB(a, v)  (DMEM[BES((a) & 0xFFFu)] = (u8)(v))

static inline unsigned ex_vb(unsigned v, unsigned n)
{
    const u16 x = (u16)VR[v][(n & 15) >> 1];
    return (n & 1) ? (x & 0xFFu) : (x >> 8);
}
static inline void ex_svb(unsigned v, unsigned n, unsigned b)
{
    u16 x = (u16)VR[v][(n & 15) >> 1];
    if (n & 1) x = (u16)((x & 0xFF00u) | (b & 0xFFu));
    else       x = (u16)((x & 0x00FFu) | ((b & 0xFFu) << 8));
    VR[v][(n & 15) >> 1] = (i16)x;
}
#define EX_EL(v, n)  ((u16)VR[v][(n) & 7])

/* Byte-run loads: LSV/LLV/LDV (size 2/4/8), LBV (size 1). */
static NOINLINE void ex_load_run(unsigned vt, unsigned e, signed offset, unsigned base, unsigned size)
{
    u32 a = SR[base] + (u32)(offset * (signed)size);
    unsigned o, end = e + size; if (end > 16) end = 16;
    for (o = e; o < end; o++) ex_svb(vt, o, EX_RB(a++));
}
static NOINLINE void ex_store_run(unsigned vt, unsigned e, signed offset, unsigned base, unsigned size)
{
    u32 a = SR[base] + (u32)(offset * (signed)size);
    unsigned o;
    for (o = e; o < e + size; o++) EX_WB(a++, ex_vb(vt, o));
}

static NOINLINE void ex_LQV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    int o, end = 16 + (int)e - (int)(a & 15); if (end > 16) end = 16;
    for (o = (int)e; o < end; o++) ex_svb(vt, (unsigned)o, EX_RB(a++));
}
static NOINLINE void ex_LRV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    int o = 16 - ((int)(a & 15) - (int)e);
    a &= ~15u;
    for (; o < 16; o++) ex_svb(vt, (unsigned)o, EX_RB(a++));
}
static NOINLINE void ex_LPUV(unsigned vt, unsigned e, signed offset, unsigned base, unsigned shift)
{   /* LPV (shift 8) / LUV (shift 7) */
    u32 a = SR[base] + (u32)(offset * 8);
    const int idx = (int)(a & 7) - (int)e;
    unsigned k;
    a &= ~7u;
    for (k = 0; k < 8; k++) VR[vt][k] = (i16)(u16)(EX_RB(a + ((idx + (int)k) & 15)) << shift);
}
static NOINLINE void ex_LHV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    const int idx = (int)(a & 7) - (int)e;
    unsigned k;
    a &= ~7u;
    for (k = 0; k < 8; k++) VR[vt][k] = (i16)(u16)(EX_RB(a + ((idx + (int)k * 2) & 15)) << 7);
}
static NOINLINE void ex_LFV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    const int idx = (int)(a & 7) - (int)e;
    u16 tmp[8];
    unsigned k, o, end = e + 8; if (end > 16) end = 16;
    a &= ~7u;
    for (k = 0; k < 4; k++) {
        tmp[k + 0] = (u16)(EX_RB(a + ((idx + (int)k * 4 + 0) & 15)) << 7);
        tmp[k + 4] = (u16)(EX_RB(a + ((idx + (int)k * 4 + 8) & 15)) << 7);
    }
    for (o = e; o < end; o++) ex_svb(vt, o, (o & 1) ? (tmp[o >> 1] & 0xFFu) : (tmp[o >> 1] >> 8));
}
static NOINLINE void ex_LTV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    const u32 begin = a & ~7u;
    unsigned i, vtbase = vt & ~7u, vtoff = e >> 1;
    a = begin + ((e + (a & 8)) & 15);
    for (i = 0; i < 8; i++) {
        ex_svb(vtbase + vtoff, i * 2 + 0, EX_RB(a)); a++; if (a == begin + 16) a = begin;
        ex_svb(vtbase + vtoff, i * 2 + 1, EX_RB(a)); a++; if (a == begin + 16) a = begin;
        vtoff = (vtoff + 1) & 7;
    }
}

static NOINLINE void ex_SQV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    unsigned o, end = e + (16 - (a & 15));
    for (o = e; o < end; o++) EX_WB(a++, ex_vb(vt, o));
}
static NOINLINE void ex_SRV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    unsigned o, end = e + (a & 15), b = 16 - (a & 15);
    a &= ~15u;
    for (o = e; o < end; o++) EX_WB(a++, ex_vb(vt, o + b));
}
static NOINLINE void ex_SPUV(unsigned vt, unsigned e, signed offset, unsigned base, int is_suv)
{
    u32 a = SR[base] + (u32)(offset * 8);
    unsigned o;
    for (o = e; o < e + 8; o++) {
        const int lo = (o & 15) < 8;
        if (lo != is_suv) EX_WB(a++, ex_vb(vt, (o & 7) << 1));   /* SPV low half / SUV high half */
        else              EX_WB(a++, EX_EL(vt, o) >> 7);
    }
}
static NOINLINE void ex_SHV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    const unsigned idx = a & 7;
    unsigned k;
    a &= ~7u;
    for (k = 0; k < 8; k++) {
        const unsigned b = e + k * 2;
        EX_WB(a + ((idx + k * 2) & 15), (ex_vb(vt, b) << 1) | (ex_vb(vt, b + 1) >> 7));
    }
}
static NOINLINE void ex_SFV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    static const signed char order[16][4] = {
        {0,1,2,3}, {6,7,4,5}, {-1}, {-1}, {1,2,3,0}, {7,4,5,6}, {-1}, {-1},
        {4,5,6,7}, {-1}, {-1}, {3,0,1,2}, {5,6,7,4}, {-1}, {-1}, {0,1,2,3},
    };
    u32 a = SR[base] + (u32)(offset * 16);
    const unsigned b = a & 7;
    unsigned k;
    a &= ~7u;
    for (k = 0; k < 4; k++)
        EX_WB(a + ((b + k * 4) & 15), order[e][0] < 0 ? 0 : (EX_EL(vt, order[e][k]) >> 7));
}
static NOINLINE void ex_STV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    unsigned r, start = vt & ~7u, el = 16 - (e & ~1u), b = (a & 7) - (e & ~1u);
    a &= ~7u;
    for (r = start; r < start + 8; r++) {
        EX_WB(a + (b++ & 15), ex_vb(r, el++ & 15));
        EX_WB(a + (b++ & 15), ex_vb(r, el++ & 15));
    }
}
static NOINLINE void ex_SWV(unsigned vt, unsigned e, signed offset, unsigned base)
{
    u32 a = SR[base] + (u32)(offset * 16);
    unsigned o, b = a & 7;
    a &= ~7u;
    for (o = e; o < e + 16; o++) EX_WB(a + (b++ & 15), ex_vb(vt, o));
}

#ifdef FF7_DIAG
unsigned int ff7_ls_exact_hits[32];
#define EX_HIT(i) (ff7_ls_exact_hits[(i) & 31]++)
#else
#define EX_HIT(i) ((void)0)
#endif

#endif

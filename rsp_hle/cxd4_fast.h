/* Fused 8-lane replacements for the hottest cxd4 vector ops (portable C, no SSE).
 * The vendored generic code runs ~10 separate lane loops with temporary arrays per op, which is
 * very slow on Gekko. These compute the same result in one pass over the lanes. They are
 * installed over COP2_C2[] in cxd4_init() and checked bit-for-bit against the originals by
 * ff7_fastvu_selftest() in FF7_DIAG builds. Included at the end of cxd4_core.c (same TU). */

typedef void (*fvu_fn)(v16, v16);

/* Fast ops write their result straight to *fvu_dst (the destination VR) and set fvu_direct so that
 * the COP2 dispatcher skips its V_result -> VR[vd] copy. */

/* 48-bit accumulator lane in two words: lo = ACC[31:0], hi = ACC[47:32] (low 16 bits significant). */
#define FVU_LOAD(i)   u32 lo = ((u32)(u16)VACC_M[i] << 16) | (u32)(u16)VACC_L[i]; u32 hi = (u32)(u16)VACC_H[i]
#define FVU_STORE(i)  do { VACC_L[i] = (i16)lo; VACC_M[i] = (i16)(lo >> 16); VACC_H[i] = (i16)hi; } while (0)
/* ACC += sign-extended 32-bit x */
#define FVU_ADD(x)    do { s32 _x = (x); u32 _t = lo + (u32)_x; hi += ((_x < 0) ? 0xFFFFu : 0u) + (_t < lo); lo = _t; } while (0)
/* acc[47:16] as signed 32-bit */
#define FVU_V()       ((s32)(((hi & 0xFFFFu) << 16) | (lo >> 16)))
static inline i16 fvu_cam(s32 v) { return ((u32)v + 0x8000u > 0xFFFFu) ? (i16)((v >> 31) ^ 0x7FFF) : (i16)v; }
static inline i16 fvu_cal(s32 v, u32 lo) { return ((u32)v + 0x8000u > 0xFFFFu) ? (i16)~(v >> 31) : (i16)lo; }


/* Split accumulator form: L = ACC[15:0] (u32 0..65535), M = ACC[47:16] as a wrapping 32-bit word.
 * Adding a 32-bit signed x: L += x&0xFFFF; M += (x>>16) + carry(L). The 48-bit wrap is the 32-bit wrap of M. */
#define FVU2_LOAD(i)  u32 L = (u32)(u16)VACC_L[i]; u32 M = ((u32)(u16)VACC_H[i] << 16) | (u32)(u16)VACC_M[i]
#define FVU2_ADD(x)   do { s32 _x = (x); u32 _t = L + ((u32)_x & 0xFFFFu); M += (u32)(_x >> 16) + (_t >> 16); L = _t & 0xFFFFu; } while (0)
#define FVU2_STORE(i) do { VACC_L[i] = (i16)L; VACC_M[i] = (i16)M; VACC_H[i] = (i16)((s32)M >> 16); } while (0)

#define FVU_BEGIN  i16 *d = fvu_dst; int i; fvu_direct = 1; for (i = 0; i < N; i++)

static void fvu_VMULF(v16 vs, v16 vt) { FVU_BEGIN {
    s32 p = (s32)vs[i] * (s32)vt[i]; s32 m = (p + 0x4000) >> 15;   /* ACC = 2p + 0x8000 */
    VACC_L[i] = (i16)((u32)p << 1) ^ (i16)0x8000; VACC_M[i] = (i16)m; VACC_H[i] = (i16)(m >> 16);
    d[i] = (m > 32767) ? 0x7FFF : (i16)m; } }
static void fvu_VMUDL(v16 vs, v16 vt) { FVU_BEGIN {
    u32 p = (u32)(u16)vs[i] * (u32)(u16)vt[i]; VACC_L[i] = (i16)(p >> 16); VACC_M[i] = 0; VACC_H[i] = 0; d[i] = (i16)(p >> 16); } }
static void fvu_VMUDM(v16 vs, v16 vt) { FVU_BEGIN {
    s32 p = (s32)vs[i] * (s32)(u16)vt[i]; VACC_L[i] = (i16)p; VACC_M[i] = (i16)(p >> 16); VACC_H[i] = (p < 0) ? -1 : 0; d[i] = (i16)(p >> 16); } }
static void fvu_VMUDN(v16 vs, v16 vt) { FVU_BEGIN {
    s32 p = (s32)(u16)vs[i] * (s32)vt[i]; VACC_L[i] = (i16)p; VACC_M[i] = (i16)(p >> 16); VACC_H[i] = (p < 0) ? -1 : 0; d[i] = (i16)p; } }
static void fvu_VMUDH(v16 vs, v16 vt) { FVU_BEGIN {
    s32 p = (s32)vs[i] * (s32)vt[i]; VACC_L[i] = 0; VACC_M[i] = (i16)p; VACC_H[i] = (i16)(p >> 16); d[i] = fvu_cam(p); } }
static void fvu_VMACF(v16 vs, v16 vt) { FVU_BEGIN {
    s32 p = (s32)vs[i] * (s32)vt[i]; FVU2_LOAD(i);
    { u32 _t = L + (((u32)p << 1) & 0xFFFFu); M += (u32)(p >> 15) + (_t >> 16); L = _t & 0xFFFFu; }
    FVU2_STORE(i); d[i] = fvu_cam((s32)M); } }
static void fvu_VMADL(v16 vs, v16 vt) { FVU_BEGIN {
    FVU2_LOAD(i); FVU2_ADD((s32)(((u32)(u16)vs[i] * (u32)(u16)vt[i]) >> 16)); FVU2_STORE(i); d[i] = fvu_cal((s32)M, L); } }
static void fvu_VMADM(v16 vs, v16 vt) { FVU_BEGIN {
    FVU2_LOAD(i); FVU2_ADD((s32)vs[i] * (s32)(u16)vt[i]); FVU2_STORE(i); d[i] = fvu_cam((s32)M); } }
static void fvu_VMADN(v16 vs, v16 vt) { FVU_BEGIN {
    FVU2_LOAD(i); FVU2_ADD((s32)(u16)vs[i] * (s32)vt[i]); FVU2_STORE(i); d[i] = fvu_cal((s32)M, L); } }
static void fvu_VMADH(v16 vs, v16 vt) { FVU_BEGIN {
    FVU2_LOAD(i); M += (u32)((s32)vs[i] * (s32)vt[i]); FVU2_STORE(i); d[i] = fvu_cam((s32)M); } }

static inline i16 fvu_sat(s32 v) { return ((u32)v + 0x8000u > 0xFFFFu) ? (i16)((v >> 31) ^ 0x7FFF) : (i16)v; }
static void fvu_VADD(v16 vs, v16 vt) { FVU_BEGIN {
    s32 s = (s32)vs[i] + (s32)vt[i] + (s32)cf_co[i]; VACC_L[i] = (i16)s; d[i] = fvu_sat(s); cf_ne[i] = 0; cf_co[i] = 0; } }
static void fvu_VSUB(v16 vs, v16 vt) { FVU_BEGIN {
    s32 s = (s32)vs[i] - (s32)vt[i] - (s32)cf_co[i]; VACC_L[i] = (i16)s; d[i] = fvu_sat(s); cf_ne[i] = 0; cf_co[i] = 0; } }
static void fvu_VADDC(v16 vs, v16 vt) { FVU_BEGIN {
    s32 s = (s32)(u16)vs[i] + (s32)(u16)vt[i]; VACC_L[i] = (i16)(vs[i] + vt[i]); d[i] = VACC_L[i]; cf_ne[i] = 0; cf_co[i] = (i16)(s >> 16); } }
static void fvu_VSUBC(v16 vs, v16 vt) { FVU_BEGIN {
    s32 q = (s32)(u16)vs[i] - (s32)(u16)vt[i]; VACC_L[i] = (i16)(vs[i] - vt[i]); d[i] = VACC_L[i]; cf_ne[i] = (vs[i] != vt[i]); cf_co[i] = (q < 0); } }

/* merge(): fail + cmp*(pass - fail) in i16 arithmetic, exactly like cxd4's merge() */
#define FVU_MERGE(cmp, pass, fail) ((i16)((i16)(fail) + (i16)(cmp) * (i16)((i16)(pass) - (i16)(fail))))
static void fvu_VLT(v16 vs, v16 vt) { FVU_BEGIN {
    i16 eq = (vs[i] == vt[i]) & (cf_ne[i] & cf_co[i]);
    i16 comp = (vs[i] < vt[i]) | eq;
    VACC_L[i] = d[i] = FVU_MERGE(comp, vs[i], vt[i]);
    cf_comp[i] = comp; cf_ne[i] = 0; cf_co[i] = 0; cf_clip[i] = 0; } }
static void fvu_VGE(v16 vs, v16 vt) { FVU_BEGIN {
    i16 eq = (vs[i] == vt[i]) & ((cf_ne[i] & cf_co[i]) ^ 1);
    i16 comp = (vs[i] > vt[i]) | eq;
    VACC_L[i] = d[i] = FVU_MERGE(comp, vs[i], vt[i]);
    cf_comp[i] = comp; cf_ne[i] = 0; cf_co[i] = 0; cf_clip[i] = 0; } }
static void fvu_VCL(v16 vs, v16 vt) { FVU_BEGIN {
    u16 VB = (u16)vs[i], VC = (u16)vt[i];
    i16 sn = cf_co[i], eq = cf_ne[i] ^ 1;
    VC = (u16)(VC ^ (u16)(-sn)); VC = (u16)(VC + sn);
    i16 diff = (i16)(VB - VC);
    i16 uz = (i16)(((int)VB + (int)(u16)vt[i] - 65536) >> 31);
    i16 lz = (diff == 0);
    i16 gen = lz | uz, len = lz & uz;
    gen = gen & cf_vce[i];
    len = len & (cf_vce[i] ^ 1);
    len = len | gen;
    gen = (VB >= VC);
    i16 le = FVU_MERGE(eq & sn, len, cf_comp[i]);
    i16 ge = FVU_MERGE(eq & (sn ^ 1), gen, cf_clip[i]);
    i16 c3 = FVU_MERGE(sn, le, ge);
    VACC_L[i] = d[i] = FVU_MERGE(c3, (i16)VC, vs[i]);
    cf_ne[i] = 0; cf_co[i] = 0; cf_clip[i] = ge; cf_comp[i] = le; cf_vce[i] = 0; } }
static void fvu_VCH(v16 vs, v16 vt) { FVU_BEGIN {
    i16 t = vt[i], s = vs[i];
    i16 cch = (t == -32768) ? ~0 : 0;
    i16 VC = t, sn = s ^ t;
    sn = (sn < 0) ? ~0 : 0;
    VC ^= sn;
    i16 vce = (s == VC); vce &= sn;
    VC -= sn & ~cch;
    i16 eq = (s == VC); eq |= vce;
    i16 diff = sn | s;
    i16 ge = (diff >= t);
    sn = (u16)(sn) >> 15;
    i16 df2 = (VC >= s);
    i16 le = (t < 0);
    le = FVU_MERGE(sn, df2, le);
    VC ^= (VC ^ t) & cch;
    i16 comp = FVU_MERGE(sn, le, ge);
    VACC_L[i] = d[i] = FVU_MERGE(comp, VC, s);
    cf_vce[i] = vce; cf_clip[i] = ge; cf_comp[i] = le; cf_ne[i] = eq ^ 1; cf_co[i] = sn; } }

static const struct { int op; fvu_fn fn; } fvu_table[] = {
    { 000, fvu_VMULF }, { 004, fvu_VMUDL }, { 005, fvu_VMUDM }, { 006, fvu_VMUDN }, { 007, fvu_VMUDH },
    { 010, fvu_VMACF }, { 014, fvu_VMADL }, { 015, fvu_VMADM }, { 016, fvu_VMADN }, { 017, fvu_VMADH },
    { 020, fvu_VADD }, { 021, fvu_VSUB }, { 024, fvu_VADDC }, { 025, fvu_VSUBC },
    { 040, fvu_VLT }, { 043, fvu_VGE }, { 044, fvu_VCL }, { 045, fvu_VCH },
};
#define FVU_COUNT ((int)(sizeof fvu_table / sizeof fvu_table[0]))

#ifdef FF7_DIAG
static unsigned int fvu_rng = 0x1234567u;
static unsigned int fvu_rand(void) { fvu_rng = fvu_rng * 1664525u + 1013904223u; return fvu_rng >> 8; }
static i16 fvu_flag(void) { static const i16 f[4] = { 0, 1, -1, 0 }; return f[fvu_rand() & 3]; }
static i16 fvu_rv(void)
{ /* bias toward edge values so clamps and carries are exercised */
    switch (fvu_rand() & 7) { case 0: return (i16)0x8000; case 1: return 0x7FFF; case 2: return 0; case 3: return -1; default: return (i16)fvu_rand(); }
}
/* Returns number of mismatching (op, trial) pairs. */
static int ff7_fastvu_selftest(void(**orig)(v16, v16))
{
    int k, t, i, bad = 0;
    i16 sv[N], tv[N];
    for (k = 0; k < FVU_COUNT; k++) {
        int op = fvu_table[k].op, badop = 0;
        for (t = 0; t < 6000; t++) {
            i16 a_L[N], a_M[N], a_H[N], r_ref[N], co[N], ne[N], cl[N], cp[N], ce[N], cl2[N], cp2[N], ce2[N], scratch[N];
            i16 b_L[N], b_M[N], b_H[N], r_new[N], co2[N], ne2[N];
            for (i = 0; i < N; i++) {
                sv[i] = fvu_rv(); tv[i] = fvu_rv();
                VACC_L[i] = fvu_rv(); VACC_M[i] = fvu_rv(); VACC_H[i] = (fvu_rand() & 3) ? ((fvu_rand() & 1) ? 0 : -1) : fvu_rv();
                cf_co[i] = fvu_rand() & 1; cf_ne[i] = fvu_rand() & 1; cf_clip[i] = fvu_flag(); cf_comp[i] = fvu_flag(); cf_vce[i] = fvu_flag(); V_result[i] = 0x5555;
            }
            memcpy(a_L, VACC_L, sizeof a_L); memcpy(a_M, VACC_M, sizeof a_M); memcpy(a_H, VACC_H, sizeof a_H);
            memcpy(co, cf_co, sizeof co); memcpy(ne, cf_ne, sizeof ne); memcpy(cl, cf_clip, sizeof cl); memcpy(cp, cf_comp, sizeof cp); memcpy(ce, cf_vce, sizeof ce);
            orig[op](sv, tv);
            memcpy(r_ref, V_result, sizeof r_ref);
            memcpy(b_L, VACC_L, sizeof b_L); memcpy(b_M, VACC_M, sizeof b_M); memcpy(b_H, VACC_H, sizeof b_H);
            memcpy(co2, cf_co, sizeof co2); memcpy(ne2, cf_ne, sizeof ne2); memcpy(cl2, cf_clip, sizeof cl2); memcpy(cp2, cf_comp, sizeof cp2); memcpy(ce2, cf_vce, sizeof ce2);
            memcpy(VACC_L, a_L, sizeof a_L); memcpy(VACC_M, a_M, sizeof a_M); memcpy(VACC_H, a_H, sizeof a_H);
            memcpy(cf_co, co, sizeof co); memcpy(cf_ne, ne, sizeof ne); memcpy(cf_clip, cl, sizeof cl); memcpy(cf_comp, cp, sizeof cp); memcpy(cf_vce, ce, sizeof ce);
            for (i = 0; i < N; i++) V_result[i] = 0x5555;
            fvu_dst = scratch; fvu_direct = 0;
            fvu_table[k].fn(sv, tv);
            if (!fvu_direct) bad += 1000; fvu_direct = 0;
            memcpy(r_new, scratch, sizeof r_new);
            if (memcmp(r_ref, r_new, sizeof r_ref) || memcmp(b_L, VACC_L, sizeof b_L) || memcmp(b_M, VACC_M, sizeof b_M) ||
                memcmp(b_H, VACC_H, sizeof b_H) || memcmp(co2, cf_co, sizeof co2) || memcmp(ne2, cf_ne, sizeof ne2) ||
                memcmp(cl2, cf_clip, sizeof cl2) || memcmp(cp2, cf_comp, sizeof cp2) || memcmp(ce2, cf_vce, sizeof ce2)) {
                if (!badop) ff7_diag_printf("FASTVU MISMATCH op=%02o trial=%d lane0 s=%d t=%d ref=%d new=%d", op, t, sv[0], tv[0], r_ref[0], r_new[0]);
                badop = 1; bad++;
            }
        }
    }
    return bad;
}
#endif

#ifdef FF7_DIAG
/* Check the unrolled element-broadcast code in COP2() against the original per-lane formulas using VAND (vs = all ones). */
static int ff7_shuffle_selftest(void)
{
    int e, i, t, bad = 0;
    for (t = 0; t < 200; t++) for (e = 0; e < 16; e++) {
        u32 iw = (022u << 26) | ((u32)(e | 0x10) << 21) | (1u << 16) | (2u << 11) | (3u << 6) | 050u;
        i16 want[N];
        for (i = 0; i < N; i++) { VR[1][i] = fvu_rv(); VR[2][i] = -1; }
        for (i = 0; i < N; i++) {
            if (e == 0 || e == 1) want[i] = VR[1][i];
            else if (e < 4) want[i] = VR[1][(i & 0xE) + (e & 1)];
            else if (e < 8) want[i] = VR[1][(i & 0xC) + (e & 3)];
            else want[i] = VR[1][e % N];
        }
        COP2(iw);
        for (i = 0; i < N; i++) if (VR[3][i] != want[i]) { bad++; break; }
    }
    return bad;
}
/* Guest-timebase microbenchmark (mftb ticks are 12 Gekko cycles): cost of one dispatch of each op. */
static void ff7_rsp_bench(void)
{
    static const struct { const char *n; u32 iw; int kind; } t[] = {
        { "ADDIU", (010u<<26)|(1<<21)|(2<<16)|1, 0 }, { "LW", (043u<<26)|(1<<21)|(2<<16)|4, 0 }, { "SW", (053u<<26)|(1<<21)|(2<<16)|4, 0 },
        { "LSV", (062u<<26)|(0<<21)|(1<<16)|(1<<11)|(0<<7)|2, 1 }, { "SSV", (072u<<26)|(0<<21)|(1<<16)|(1<<11)|(0<<7)|2, 1 },
        { "LLV", (062u<<26)|(0<<21)|(1<<16)|(2<<11)|(0<<7)|2, 1 }, { "SLV", (072u<<26)|(0<<21)|(1<<16)|(2<<11)|(0<<7)|2, 1 },
        { "LDV", (062u<<26)|(0<<21)|(1<<16)|(3<<11)|(0<<7)|2, 1 }, { "SDV", (072u<<26)|(0<<21)|(1<<16)|(3<<11)|(0<<7)|2, 1 },
        { "LQV", (062u<<26)|(0<<21)|(1<<16)|(4<<11)|(0<<7)|2, 1 }, { "SQV", (072u<<26)|(0<<21)|(1<<16)|(4<<11)|(0<<7)|2, 1 },
        { "LPV", (062u<<26)|(0<<21)|(1<<16)|(6<<11)|(0<<7)|2, 1 }, { "LUV", (062u<<26)|(0<<21)|(1<<16)|(7<<11)|(0<<7)|2, 1 },
        { "SUV", (072u<<26)|(0<<21)|(1<<16)|(7<<11)|(0<<7)|2, 1 },
    };
    unsigned int k, f, reps = 20000, r, t0, dt;
    ff7_diag_printf("RSPBENCH (Gekko cycles per op, %u reps):", reps);
    for (k = 0; k < sizeof t / sizeof t[0]; k++) {
        t0 = ff7_tb();
        for (r = 0; r < reps; r++) { if (t[k].kind == 0) { u32 iw = t[k].iw; switch (iw >> 26) { case 010: ADDIU(iw); break; case 043: LW(iw); break; default: SW(iw); } } else if ((t[k].iw >> 26) == 062) MWC2_load(t[k].iw); else MWC2_store(t[k].iw); }
        dt = ff7_tb() - t0;
        ff7_diag_printf("  %s %u", t[k].n, dt * 12 / reps);
    }
    {
        static const unsigned int es[] = { 0x10, 0x12, 0x14, 0x18 };
        unsigned int ei;
        for (ei = 0; ei < 4; ei++) {
            char b[200]; int o = 0;
            for (f = 0; f < 64; f++) {
                u32 iw = (022u<<26) | (es[ei] << 21) | (1 << 16) | (2 << 11) | (3 << 6) | f;
                if (f == 070) continue;
                t0 = ff7_tb();
                for (r = 0; r < reps / 4; r++) COP2(iw);
                dt = ff7_tb() - t0;
                if (dt * 12 / (reps / 4) > 60 && o < 170) o += snprintf(b + o, sizeof b - o, "%02o=%u ", f, dt * 12 / (reps / 4));
                if (o > 150) { ff7_diag_printf("  cop2 e=%x: %s", es[ei], b); o = 0; }
            }
            if (o) ff7_diag_printf("  cop2 e=%x: %s", es[ei], b);
        }
    }
}
#endif

static void ff7_fastvu_install(void)
{
    static void (*orig[64])(v16, v16);
    int k;
    for (k = 0; k < FVU_COUNT; k++) orig[fvu_table[k].op] = COP2_C2[fvu_table[k].op];
#ifdef FF7_DIAG
    {
        int bad = ff7_fastvu_selftest(orig);
        ff7_diag_printf("FASTVU selftest: %d ops x 6000 random trials, %d mismatches", FVU_COUNT, bad);
        ff7_diag_printf("SHUFFLE selftest: 16 element modes x 200 trials, %d mismatches", ff7_shuffle_selftest());
        if (bad) return;   /* keep the reference implementations */
    }
#endif
    for (k = 0; k < FVU_COUNT; k++) COP2_C2[fvu_table[k].op] = fvu_table[k].fn;
#ifdef FF7_DIAG
    ff7_rsp_bench();
#endif
}

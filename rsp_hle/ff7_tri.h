#include <math.h>
/* Native (pre-decoded) RDPQ_Triangle_Send_Async for the tiny3d RSP overlay.
 * ff7_tri_gen.h is generated from the overlay ELF by tools/ff7/gen_tri.py: the straight-line triangle
 * setup microcode with every instruction word folded to a constant, so the hot path skips fetch and
 * dispatch. Semantics come from the same cxd4 primitives as the interpreter.
 * Only taken when the IMEM region matches the signature and the triangle needs no clipping and the RDP
 * buffer cannot overflow; everything else runs in the interpreter as before.
 * FF7_TRIVERIFY: run the interpreter AND the native version on the same state and compare (the
 * interpreter result is the one kept). Included at the end of cxd4_core.c (same TU). */
#ifdef FF7_TRIVERIFY
#define TRN 256
static i16 tri_tvr[TRN][32][8], tri_tvacc[TRN][3][8], tri_tfl[TRN][5][8]; static u32 tri_trace_pc[TRN], tri_tsr[TRN][32], tri_tdh[TRN];
static u32 tri_dmem_hash(void) { u32 h = 2166136261u; const u32 *p = (const u32 *)DMEM; int q; for (q = 0; q < 1024; q++) h = (h ^ p[q]) * 16777619u; return h; }
static int tri_trace_n, tri_chk_mode, tri_chk_i, tri_chk_bad;
void ff7_trace_step(u32 pc)
{
    int r;
    if (tri_trace_n >= TRN) return;
    for (r = 0; r < 32; r++) memcpy(tri_tvr[tri_trace_n][r], VR[r], 16);
    memcpy(tri_tvacc[tri_trace_n], VACC, 48);
    memcpy(tri_tfl[tri_trace_n][0], cf_ne, 16); memcpy(tri_tfl[tri_trace_n][1], cf_co, 16); memcpy(tri_tfl[tri_trace_n][2], cf_clip, 16); memcpy(tri_tfl[tri_trace_n][3], cf_comp, 16); memcpy(tri_tfl[tri_trace_n][4], cf_vce, 16);
    memcpy(tri_tsr[tri_trace_n], SR, 128); tri_tdh[tri_trace_n] = tri_dmem_hash();
    tri_trace_pc[tri_trace_n++] = pc;
}
static void tri_chk_at(unsigned addr, int n);
#define TRCL(a, n) do { if (tri_chk_mode) tri_chk_at((a), (n)); } while (0)
#else
#define TRCL(a, n) ((void)0)
#endif
#include "ff7_tri_gen.h"
#ifdef FF7_TRIVERIFY
static void tri_chk_at(unsigned addr, int n)
{
    int r, j, k = tri_chk_i++;
    const i16 *fp[5]; static const char *fn[5] = { "ne", "co", "clip", "comp", "vce" };
    if (tri_chk_bad || k >= tri_trace_n) return;
    fp[0] = cf_ne; fp[1] = cf_co; fp[2] = cf_clip; fp[3] = cf_comp; fp[4] = cf_vce;
#define BAD_(fmt, ...) do { tri_chk_bad = 1; FF7_DIAG_CALL(ff7_diag_printf("TRIV FIRSTDIFF before %x prevop %08x [a0=%x a1=%x a2=%x s3=%x t0=%x t4=%x t5=%x t6=%x]: " fmt, addr, k ? *(u32 *)(IMEM + tri_trace_pc[k - 1]) : 0, SR[4], SR[5], SR[6], SR[19], SR[8], SR[12], SR[13], SR[14], __VA_ARGS__)); } while (0)
    if (!tri_chk_bad && tri_trace_pc[k] != (addr & 0xFFF)) BAD_("PCALIGN trace=%x", tri_trace_pc[k]);
    if (!tri_chk_bad && tri_dmem_hash() != tri_tdh[k]) BAD_("DMEM %d", 0);
    for (r = 1; r < 32 && !tri_chk_bad; r++) if (SR[r] != tri_tsr[k][r]) BAD_("r%d interp %x native %x", r, tri_tsr[k][r], SR[r]);
    for (r = 0; r < 32 && !tri_chk_bad; r++) for (j = 0; j < 8; j++) if ((tri_lv_vr[n][r] >> j & 1) && VR[r][j] != tri_tvr[k][r][j]) { BAD_("v%d[%d] interp %x native %x", r, j, tri_tvr[k][r][j] & 0xFFFF, VR[r][j] & 0xFFFF); break; }
    for (r = 0; r < 3 && !tri_chk_bad; r++) for (j = 0; j < 8; j++) if ((tri_lv_ac[n][r] >> j & 1) && VACC[r][j] != tri_tvacc[k][r][j]) { BAD_("acc%d[%d] interp %x native %x", r, j, tri_tvacc[k][r][j] & 0xFFFF, VACC[r][j] & 0xFFFF); break; }
    for (r = 0; r < 5 && !tri_chk_bad; r++) for (j = 0; j < 8; j++) if ((tri_lv_fl[n][r] >> j & 1) && fp[r][j] != tri_tfl[k][r][j]) { BAD_("%s[%d] interp %x native %x", fn[r], j, tri_tfl[k][r][j], fp[r][j]); break; }
}
#endif

unsigned int ff7_tri_stat[10]; /* 0 calls 1 native 2 fallback-sig 3 fallback-clip 4 fallback-buf 5 verified 6 mismatches */
static unsigned int tri_sig_gen = 0xFFFFFFFFu; static int tri_sig_ok;
static int tri_nested;

static int tri_check_sig(void)
{
    if (tri_sig_gen != ff7_imem_gen) {
        unsigned int a, sig = 0;
        for (a = FF7_TRI_BASE; a < 0x6f0; a += 4) sig = sig * 31u + *(u32 *)(IMEM + a);
        tri_sig_ok = (sig == FF7_TRI_SIG);
        tri_sig_gen = ff7_imem_gen;
    }
    return tri_sig_ok;
}

#if defined(FF7_TRIVERIFY) || defined(FF7_FASTVERIFY)
typedef struct {
    u8 dmem[0x1000]; u32 sr[32]; i16 vr[32][N << VR_STATIC_WRAPAROUND]; i16 vacc[3][8]; i16 cf[5][8]; s32 divin, divout; int dph; u32 cr[16];
} tri_snap;
static tri_snap snap0, snapI, snapN;
static void tri_save(tri_snap *s)
{
    int i;
    memcpy(s->dmem, DMEM, 0x1000); memcpy(s->sr, SR, sizeof s->sr); memcpy(s->vr, VR, sizeof s->vr); memcpy(s->vacc, VACC, sizeof s->vacc);
    memcpy(s->cf[0], cf_ne, 16); memcpy(s->cf[1], cf_co, 16); memcpy(s->cf[2], cf_clip, 16); memcpy(s->cf[3], cf_comp, 16); memcpy(s->cf[4], cf_vce, 16);
    s->divin = DivIn; s->divout = DivOut; s->dph = DPH; for (i = 0; i < 16; i++) s->cr[i] = *CR[i];
}
static void tri_restore(const tri_snap *s)
{
    int i;
    memcpy(DMEM, s->dmem, 0x1000); memcpy(SR, s->sr, sizeof s->sr); memcpy(VR, s->vr, sizeof s->vr); memcpy(VACC, s->vacc, sizeof s->vacc);
    memcpy(cf_ne, s->cf[0], 16); memcpy(cf_co, s->cf[1], 16); memcpy(cf_clip, s->cf[2], 16); memcpy(cf_comp, s->cf[3], 16); memcpy(cf_vce, s->cf[4], 16);
    DivIn = s->divin; DivOut = s->divout; DPH = s->dph; for (i = 0; i < 16; i++) *CR[i] = s->cr[i];
}
#endif
#ifdef FF7_TRIVERIFY
static unsigned int tri_bad[8]; /* 0 dmem 1 sr 2 cr 3 cmdend 4 vr 5 vacc 6 cf 7 div */
static void tri_compare(unsigned nI, unsigned vI, unsigned nN, unsigned vN)
{
    int i, j, fatal = 0; char b[200]; int o = 0;
    if (memcmp(snapI.dmem, snapN.dmem, 0x1000)) { tri_bad[0]++; fatal = 1; for (i = 0; i < 0x1000 && o < 150; i++) if (snapI.dmem[i] != snapN.dmem[i]) o += snprintf(b + o, sizeof b - o, "d%03x:%02x/%02x ", i, snapI.dmem[i], snapN.dmem[i]); FF7_DIAG_CALL(ff7_diag_printf("TRIV dmem %s", b)); }
    o = 0;
    for (i = 0; i < 32; i++) if (snapI.sr[i] != snapN.sr[i]) { tri_bad[1]++; if (o < 150) o += snprintf(b + o, sizeof b - o, "r%d:%x/%x ", i, snapI.sr[i], snapN.sr[i]); }
    if (o) FF7_DIAG_CALL(ff7_diag_printf("TRIV sr %s", b));
    for (i = 0; i < 16; i++) if (snapI.cr[i] != snapN.cr[i]) { tri_bad[2]++; fatal = 1; FF7_DIAG_CALL(ff7_diag_printf("TRIV cr%d %x/%x", i, snapI.cr[i], snapN.cr[i])); }
    if (nI != nN || vI != vN) { tri_bad[3]++; fatal = 1; FF7_DIAG_CALL(ff7_diag_printf("TRIV cmdend %u/%x vs %u/%x exitpc=%x", nI, vI, nN, vN, ff7_tri_exitpc)); }
    if (memcmp(snapI.vr[0], snapN.vr[0], 16) || memcmp(snapI.vr[30], snapN.vr[30], 16) || memcmp(snapI.vr[31], snapN.vr[31], 16)) { tri_bad[4]++; fatal = 1; }
    if (memcmp(snapI.vacc, snapN.vacc, sizeof snapI.vacc)) { tri_bad[5]++; fatal = 1; for (i = 0; i < 3; i++) for (j = 0; j < 8; j++) if (snapI.vacc[i][j] != snapN.vacc[i][j]) FF7_DIAG_CALL(ff7_diag_printf("TRIV acc[%d][%d] %x/%x exitpc=%x", i, j, snapI.vacc[i][j] & 0xFFFF, snapN.vacc[i][j] & 0xFFFF, ff7_tri_exitpc)); }
    if (memcmp(snapI.cf, snapN.cf, sizeof snapI.cf)) { tri_bad[6]++; fatal = 1; for (j = 0; j < 5; j++) if (memcmp(snapI.cf[j], snapN.cf[j], 16)) FF7_DIAG_CALL(ff7_diag_printf("TRIV cf%d", j)); }
    if (snapI.divin != snapN.divin || snapI.divout != snapN.divout || snapI.dph != snapN.dph) { tri_bad[7]++; fatal = 1; }
    if (fatal) { ff7_tri_stat[6]++; if (ff7_tri_stat[6] < 6) { o = 0; for (i = 0; i < 32; i++) for (j = 0; j < 8; j++) if (snapI.vr[i][j] != snapN.vr[i][j] && o < 180) o += snprintf(b + o, sizeof b - o, "v%d[%d]:%x/%x ", i, j, snapI.vr[i][j] & 0xFFFF, snapN.vr[i][j] & 0xFFFF); FF7_DIAG_CALL(ff7_diag_printf("TRIV vrdiff %s", b)); } }
    if ((ff7_tri_stat[5] % 4000) == 1)
        FF7_DIAG_CALL(ff7_diag_printf("TRIV n=%u bad dmem=%u sr=%u cr=%u cmd=%u | vr=%u acc=%u cf=%u div=%u", ff7_tri_stat[5], tri_bad[0], tri_bad[1], tri_bad[2], tri_bad[3], tri_bad[4], tri_bad[5], tri_bad[6], tri_bad[7]));
}
#endif


#if !defined(FF7_NOFASTTRI) || defined(FF7_FASTVERIFY)
/* Fast triangle path. Instead of the fixed-point edge/attribute coefficients that RDPQ_Triangle_Send_Async computes
 * (and that glN64's RDP decoder immediately converts back into three vertices), write a "private" record of the same
 * length with the three screen-space vertices (bit 22 of the header word is the marker; the real command has it clear).
 * Culling (reject codes, winding vs FACE_CULLING) follows the microcode's sort-of-three + cross-product logic.
 * Not bit-exact with the RSP: the record is not a valid RDP command. Only taken when the triangle needs no clipping and
 * the RDRAM buffer cannot wrap (checked by the hook). */
unsigned int ff7_fast_stat[4]; /* 0 drawn 1 rejected by clip codes 2 culled by winding */
static i16 fast_sat(s32 v) { return (i16)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v)); }
static void fast_set_end(u32 v)
{
    if (ff7_cmdend_hold) { ff7_cmdend_n++; ff7_cmdend_val = v & 0x00FFFFF8ul; return; }
    GET_RCP_REG(DPC_END_REG) = v & 0x00FFFFF8ul;
    GBI_phase();
}
#if !defined(FF7_NOFASTSWAP)
/* The RDP buffer is full: do exactly what the microcode does at LABEL_RDPQ_Triangle_Send_Async_0009
 * (0x16a8): new buffer = [0x1cc], old = [0x1c8]; swap them and run the real RSPQCmd_RdpSetBuffer (0x170)
 * in the interpreter to flush the old buffer and make the new one current. Returns 0 (nothing touched)
 * if the new buffer is not a plain in-RDRAM buffer. */
static int ff7_tri_swap(void)
{
    u32 nb = *(u32 *)(DMEM + 0x1cc), ob = *(u32 *)(DMEM + 0x1c8), sa4 = SR[4], sa5 = SR[5], sa6 = SR[6], ra = SR[31];
    if ((nb & 0x00FFFFFFu) + 0x10000u > 0x00800000u) return 0;
    *(u32 *)(DMEM + 0x1c8) = nb; *(u32 *)(DMEM + 0x1cc) = ob;
    SR[4] = nb; SR[5] = nb; SR[6] = nb + 0x10000u; SR[31] = 0xFF0;
    tri_nested = 1; ff7_stop_pc = 0xFF0; *RSP_INFO_NAME.SP_PC_REG = 0x04001170; run_task(); tri_nested = 0; ff7_stop_pc = 0xFFFFFFFFu;
    SR[4] = sa4; SR[5] = sa5; SR[6] = sa6; SR[31] = ra;
    ff7_tri_stat[8]++;
    return 1;
}
#endif
static void ff7_tri_fast(void)
{
    u32 a[3]; i16 x[3], y[3]; u32 clip = 0, k, cur, ps, h, bo, off, *c;
    int f0, f1, f2, lo12, hi12, lo, vt2, hi, mid, nz;
    s32 mx, my, hx, hy, nzv;
    for (k = 0; k < 3; k++) {
        a[k] = SR[4 + k] & 0xFFF;
        x[k] = *(i16 *)(DMEM + a[k]); y[k] = *(i16 *)(DMEM + a[k] + 2); clip |= *(u16 *)(DMEM + a[k] + 6);
    }
    if ((clip & 0xFF) != 0xFF) { ff7_fast_stat[1]++; return; }
    f0 = y[0] < y[1]; lo12 = f0 ? 0 : 1; hi12 = f0 ? 1 : 0;
    f1 = y[lo12] < y[2]; lo = f1 ? lo12 : 2; vt2 = f1 ? 2 : lo12;
    f2 = y[hi12] < y[vt2]; hi = f2 ? vt2 : hi12; mid = f2 ? hi12 : vt2;
    mx = (i16)(x[mid] - x[lo]); my = (i16)(y[mid] - y[lo]); /* the microcode subtracts with VSUBC: wraps, no saturation */
    hx = (i16)(x[hi] - x[lo]); hy = (i16)(y[hi] - y[lo]);
    nzv = (s32)((u32)mx * (u32)hy - (u32)hx * (u32)my); nz = nzv < 0; /* wraps like the 48-bit RSP accumulator (bit 31 of the sum) */
    if ((u32)nz == ((SR[2] ^ (u32)((f0 ^ f1 ^ f2) & 1)))) { ff7_fast_stat[2]++; return; }
    ff7_fast_stat[0]++;
    h = (*(u32 *)(DMEM + 0x410) & 0xFFFF) | ((u32)(nz ^ 1) << 7) | (clip >> 13) | 0x40;
    ps = 32 + ((h & 0x100) ? 16 : 0) + ((h & 0x200) ? 64 : 0) + ((h & 0x400) ? 64 : 0);
    cur = *(u32 *)(DMEM + 0x1d0);
#if !defined(FF7_NOFASTSWAP)
    if (cur + ps > *(u32 *)(DMEM + 0x1d4)) { if (!ff7_tri_swap()) return; cur = *(u32 *)(DMEM + 0x1d0); }
    if ((cur & 0x00FFFFF8ul) + 176u > 0x00800000ul) return;
#endif
    off = cur & 0x00FFFFF8ul;
    if (*(u8 *)(DMEM + 0x1e1) == 0) fast_set_end(cur);
    c = (u32 *)(DRAM + off);
    c[0] = h << 16;
    for (k = 0; k < 3; k++) {
        c[1 + k] = ((u32)(u16)x[k] << 16) | (u16)y[k];
        c[4 + k] = (u32)(s32)*(i16 *)(DMEM + a[k] + 4);
    }
    c[7] = 0;
    k = 8;
    if (h & 0x400) { c[k] = *(u32 *)(DMEM + a[0] + 8); c[k + 1] = *(u32 *)(DMEM + a[1] + 8); c[k + 2] = *(u32 *)(DMEM + a[2] + 8); k += 16; }
    if (h & 0x200) { c[k] = *(u32 *)(DMEM + a[0] + 0xC); c[k + 1] = *(u32 *)(DMEM + a[1] + 0xC); c[k + 2] = *(u32 *)(DMEM + a[2] + 0xC); }
    *(u32 *)(DMEM + 0x1d0) = cur + ps;
    bo = *(u16 *)(DMEM + 0x360);
    SR[19] = 0xE00 + bo + ps; SR[23] = bo ^ 176;
    *(u16 *)(DMEM + 0x360) = (u16)(bo ^ 176);
}
#endif


#ifdef FF7_FASTVERIFY
/* Decode a real RDP triangle record exactly like glN64_GX/RDP.cpp RDP_LLETriangle (non-private branch). */
static float fv_s16_16(u32 hi, u32 lo, int sh) { s32 v = (s32)((((hi >> sh) & 0xFFFF) << 16) | ((lo >> sh) & 0xFFFF)); return (float)v / 65536.0f; }
static void fv_decode(const u32 *c, u32 op, float X[3], float Y[3], float Z[3], float col[3][4], float S[3], float T[3])
{
    u32 off = 8; const u32 *sh = (op & 4) ? &c[off] : 0; if (op & 4) off += 16;
    const u32 *tx = (op & 2) ? &c[off] : 0; if (op & 2) off += 16; const u32 *zz = (op & 1) ? &c[off] : 0;
    s32 yl = (s32)((c[0] & 0x3FFF) << 18) >> 18, ym = (s32)(((c[1] >> 16) & 0x3FFF) << 18) >> 18, yh = (s32)((c[1] & 0x3FFF) << 18) >> 18;
    float xl = (s32)c[2] / 65536.0f, xh = (s32)c[4] / 65536.0f, dxhdy = (s32)c[5] / 65536.0f, Yh = yh / 4.0f, Ym = ym / 4.0f, Yl = yl / 4.0f, dy[3], dx[3]; int i, ch;
    float Yb = floorf(Yh); /* XH and the attribute bases are given at the scanline top floor(YH) */
    X[0] = xh + dxhdy * (Yh - Yb); Y[0] = Yh; X[1] = xl; Y[1] = Ym; X[2] = xh + dxhdy * (Yl - Yb); Y[2] = Yl;
    for (i = 0; i < 3; i++) { dy[i] = Y[i] - Yb; dx[i] = X[i] - (xh + dxhdy * dy[i]); S[i] = T[i] = Z[i] = 0; for (ch = 0; ch < 4; ch++) col[i][ch] = 1; }
    if (sh) for (ch = 0; ch < 4; ch++) { int sft = (ch & 1) ? 0 : 16, w = ch >> 1;
        float base = fv_s16_16(sh[w], sh[4 + w], sft), dadx = fv_s16_16(sh[2 + w], sh[6 + w], sft), dade = fv_s16_16(sh[8 + w], sh[12 + w], sft);
        for (i = 0; i < 3; i++) { float v = (base + dade * dy[i] + dadx * dx[i]) / 255.0f; col[i][ch] = v < 0 ? 0 : (v > 1 ? 1 : v); } }
    if (tx) { float sb = fv_s16_16(tx[0], tx[4], 16), tb = fv_s16_16(tx[0], tx[4], 0), wb = fv_s16_16(tx[1], tx[5], 16);
        float dsdx = fv_s16_16(tx[2], tx[6], 16), dtdx = fv_s16_16(tx[2], tx[6], 0), dwdx = fv_s16_16(tx[3], tx[7], 16);
        float dsde = fv_s16_16(tx[8], tx[12], 16), dtde = fv_s16_16(tx[8], tx[12], 0), dwde = fv_s16_16(tx[9], tx[13], 16);
        for (i = 0; i < 3; i++) { float sv = sb + dsde * dy[i] + dsdx * dx[i], tv = tb + dtde * dy[i] + dtdx * dx[i], wv = wb + dwde * dy[i] + dwdx * dx[i];
            float k = (wv > 1.0f) ? (32768.0f / wv) : 1.0f; S[i] = sv * k / 32.0f; T[i] = tv * k / 32.0f; } }
    if (zz) { float z0 = (s32)zz[0] / 65536.0f, dzdx = (s32)zz[1] / 65536.0f, dzde = (s32)zz[2] / 65536.0f;
        for (i = 0; i < 3; i++) { float zf = (z0 + dzde * dy[i] + dzdx * dx[i]) / 32768.0f; if (zf < 0) zf = 0; if (zf > 1) zf = 1; Z[i] = zf - 1.0f; } }
}
static unsigned int fv_n[8]; /* 0 calls 1 both-draw 2 both-cull 3 cull-mismatch 4 vertex-mismatch 5 max |dxy|*100 6 max |dcol|*1000 7 max |dst|*100 */
static tri_snap fv0, fvR; static int fv_pr, fv_pv; static unsigned int fv_soff, fv_xb, fv_cb, fv_sb, fv_zb;
static u32 fv_rec[44], fv_cnt, fv_val;
static int fv_hook(u32 cur)
{
    u32 off = cur & 0x00FFFFF8ul, curR, drew_real, drew_fast; u32 opR = 0, i, j;
    unsigned char save[176];
    memcpy(save, DRAM + off, 176);
    tri_save(&fv0);
    ff7_cmdend_hold = 1; ff7_cmdend_n = 0;
    ff7_tri_exitpc = 0; (void)ff7_tri_native();
    curR = *(u32 *)(DMEM + 0x1d0); drew_real = (curR != cur);
    memcpy(fv_rec, DRAM + off, 176); tri_save(&fvR); fv_cnt = ff7_cmdend_n; fv_val = ff7_cmdend_val;
    tri_restore(&fv0); ff7_cmdend_n = 0;
    ff7_tri_fast();
    drew_fast = (*(u32 *)(DMEM + 0x1d0) != cur);
    fv_n[0]++;
    { static int pq; if (drew_real != drew_fast && pq++ < 6) { char b[200]; int o = 0, q; for (q = 0; q < 8; q++) o += snprintf(b + o, sizeof b - o, "%d ", fvR.vr[24][q]);
        FF7_DIAG_CALL(ff7_diag_printf("FASTV dbg real vhml(v24)= %s | vm(v5)[0..1]=%d,%d vl(v4)[0..1]=%d,%d v18[0]=%d,%d", b, fvR.vr[5][0], fvR.vr[5][1], fvR.vr[4][0], fvR.vr[4][1], fvR.vr[18][0], fvR.vr[18][1])); } }
    if (drew_real != drew_fast) { fv_n[3]++; if (({ int ns = 1; u32 q; for (q = 0; q < 3; q++) { u32 ad = fv0.sr[4 + q] & 0xFFF; i16 vx = *(i16 *)(fv0.dmem + ad), vy = *(i16 *)(fv0.dmem + ad + 2); if (vx > 8000 || vx < -8000 || vy > 8000 || vy < -8000) ns = 0; } ns; }) && fv_pr++ < 10) { u32 q; char b[200]; int o = 0; for (q = 0; q < 3; q++) { u32 ad = fv0.sr[4 + q] & 0xFFF; o += snprintf(b + o, sizeof b - o, "[%d,%d clip=%x] ", *(i16 *)(fv0.dmem + ad), *(i16 *)(fv0.dmem + ad + 2), *(u16 *)(fv0.dmem + ad + 6)); }
          FF7_DIAG_CALL(ff7_diag_printf("FASTV cull mismatch real=%u fast=%u cull=%u %s", drew_real, drew_fast, fv0.sr[2], b)); } }
    else if (!drew_real) fv_n[2]++;
    else if (fv0.dmem[0] == 0xFF && 0) {} else {
        float X0[3], Y0[3], Z0[3], C0[3][4], S0[3], T0[3]; float dxy = 0, dc = 0, ds = 0; int bad = 0;
        const u32 *c1 = (const u32 *)(DRAM + off);
        { u32 q; int sat = 0; for (q = 0; q < 3; q++) { u32 ad = fv0.sr[4 + q] & 0xFFF; i16 vx = *(i16 *)(fv0.dmem + ad), vy = *(i16 *)(fv0.dmem + ad + 2); if (vx > 8000 || vx < -8000 || vy > 8000 || vy < -8000) sat = 1; } if (sat) { fv_n[2]++; goto fv_done; } }
        { u32 q; float px[3], py[3]; for (q = 0; q < 3; q++) { u32 ad = fv0.sr[4 + q] & 0xFFF; px[q] = *(i16 *)(fv0.dmem + ad) * .25f; py[q] = *(i16 *)(fv0.dmem + ad + 2) * .25f; }
          if (fabsf((px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])) < 200.0f) { fv_n[2]++; goto fv_done; } } /* only well-conditioned triangles (area >= 100 px^2): tiny ones are dominated by RDP coefficient noise */
        opR = (fv_rec[0] >> 24) & 0x3F; fv_n[1]++;
        fv_decode(fv_rec, opR, X0, Y0, Z0, C0, S0, T0);
        for (i = 0; i < 3; i++) {   /* nearest real vertex for each fast vertex */
            float fx = (float)(i16)(c1[1 + i] >> 16) * 0.25f, fy = (float)(i16)(c1[1 + i] & 0xFFFF) * 0.25f, best = 1e9f; int bj = 0;
            for (j = 0; j < 3; j++) { float d = fabsf(fx - X0[j]) + fabsf(fy - Y0[j]); if (d < best) { best = d; bj = j; } }
            if (best > dxy) dxy = best;
            { float zf = (float)(s32)c1[4 + i] / 32768.0f; if (zf < 0) zf = 0; if (zf > 1) zf = 1; if (fabsf((zf - 1.0f) - Z0[bj]) > 0.01f && (opR & 1)) bad |= 1; }
            { u32 o = 8; if (opR & 4) { int ch; for (ch = 0; ch < 4; ch++) { float v = (float)((c1[o + i] >> (24 - 8 * ch)) & 0xFF) / 255.0f, d = fabsf(v - C0[bj][ch]); if (d > dc) dc = d; } o += 16; }
              if (opR & 2) { float s = (float)(i16)(c1[o + i] >> 16) / 32.0f, t = (float)(i16)(c1[o + i] & 0xFFFF) / 32.0f, d = fabsf(s - S0[bj]) + fabsf(t - T0[bj]); if (d > ds) ds = d; } }
        }
        if (dxy > 1.0f) bad |= 2; if (dc > 0.05f) bad |= 4; if (ds > 1.5f) { int on = 1; for (i = 0; i < 3; i++) if (X0[i] < 0.0f || X0[i] > 640.0f || Y0[i] < 0.0f || Y0[i] > 480.0f) on = 0; { u32 o2 = (opR & 4) ? 24 : 8; for (i = 0; i < 3; i++) { i16 ss = (i16)(c1[o2 + i] >> 16), tt = (i16)(c1[o2 + i] & 0xFFFF); if (ss > 8000 || ss < -8000 || tt > 8000 || tt < -8000) on = 0; } } if (on) bad |= 8; else fv_soff++; } if (bad & 2) fv_xb++; if (bad & 4) fv_cb++; if (bad & 8) fv_sb++; if (bad & 1) fv_zb++;
        if (bad) { fv_n[4]++; if ((bad & 8) && fv_pv++ < 8) { FF7_DIAG_CALL(ff7_diag_printf("FASTV vtx mismatch bad=%d dxy=%.2f dcol=%.3f dst=%.2f op=%x", bad, dxy, dc, ds, opR));
            FF7_DIAG_CALL(ff7_diag_printf("  real (%.2f,%.2f z%.3f c%.2f,%.2f,%.2f st%.1f,%.1f) (%.2f,%.2f z%.3f c%.2f,%.2f,%.2f st%.1f,%.1f) (%.2f,%.2f z%.3f c%.2f,%.2f,%.2f st%.1f,%.1f)", X0[0], Y0[0], Z0[0], C0[0][0], C0[0][1], C0[0][2], S0[0], T0[0], X0[1], Y0[1], Z0[1], C0[1][0], C0[1][1], C0[1][2], S0[1], T0[1], X0[2], Y0[2], Z0[2], C0[2][0], C0[2][1], C0[2][2], S0[2], T0[2]));
            { u32 o = (opR & 4) ? 24 : 8; FF7_DIAG_CALL(ff7_diag_printf("  fast (%.2f,%.2f) (%.2f,%.2f) (%.2f,%.2f) rgba0=%08x st0=%08x st1=%08x st2=%08x", (float)(i16)(c1[1] >> 16) * .25f, (float)(i16)(c1[1] & 0xFFFF) * .25f, (float)(i16)(c1[2] >> 16) * .25f, (float)(i16)(c1[2] & 0xFFFF) * .25f, (float)(i16)(c1[3] >> 16) * .25f, (float)(i16)(c1[3] & 0xFFFF) * .25f, c1[8], c1[o], c1[o + 1], c1[o + 2])); } } }
        if ((u32)(dxy * 100) > fv_n[5]) fv_n[5] = (u32)(dxy * 100);
        if ((u32)(dc * 1000) > fv_n[6]) fv_n[6] = (u32)(dc * 1000);
        if ((u32)(ds * 100) > fv_n[7]) fv_n[7] = (u32)(ds * 100);
    }
fv_done:
    /* keep the real result */
    tri_restore(&fvR); memcpy(DRAM + off, fv_rec, 176); ff7_cmdend_hold = 0;
    SP_DMA_WRITE();
    if (fv_cnt) { GET_RCP_REG(DPC_END_REG) = fv_val; GBI_phase(); }
    (void)save;
    if ((fv_n[0] % 20000) == 1 || (fv_n[0] % 500) == 1 && fv_n[0] < 6000) FF7_DIAG_CALL(ff7_diag_printf("FASTV n=%u draw=%u cull=%u cullmis=%u vtxmis=%u maxdxy=%.2f maxdcol=%.3f maxdst=%.2f bad: xy=%u col=%u st(onscreen)=%u z=%u st-offscreen=%u", fv_n[0], fv_n[1], fv_n[2], fv_n[3], fv_n[4], fv_n[5] / 100.0, fv_n[6] / 1000.0, fv_n[7] / 100.0, fv_xb, fv_cb, fv_sb, fv_zb, fv_soff));
    return 1;
}
#endif

int ff7_tri_hook(u32 *pc)
{
    u32 a0 = SR[4] & 0xFFF, a1 = SR[5] & 0xFFF, a2 = SR[6] & 0xFFF, cur, sent;
    unsigned int clip;
    if (tri_nested) return 0;
    ff7_tri_stat[0]++;
#ifdef FF7_DIAG
    if ((ff7_tri_stat[0] % 100000u) == 0) FF7_DIAG_CALL(ff7_diag_printf("TRISTAT calls=%u fast=%u sig=%u clip=%u buf=%u ptr=%u swaps=%u", ff7_tri_stat[0], ff7_tri_stat[1], ff7_tri_stat[2], ff7_tri_stat[3], ff7_tri_stat[4], ff7_tri_stat[7], ff7_tri_stat[8]));
#endif
    if (!tri_check_sig()) { ff7_tri_stat[2]++; return 0; }
    if ((a0 | a1 | a2) & 3u) { ff7_tri_stat[7]++; return 0; } /* odd/out-of-range vertex pointer: cxd4 loads then silently no-op (stale lanes) */
    clip = (*(u16 *)(DMEM + ((a0 + 6) & 0xFFF)) | *(u16 *)(DMEM + ((a1 + 6) & 0xFFF)) | *(u16 *)(DMEM + ((a2 + 6) & 0xFFF)));
    if (clip & 0x1F00) { ff7_tri_stat[3]++; return 0; }
    cur = *(u32 *)(DMEM + 0x1d0); sent = *(u32 *)(DMEM + 0x1d4);
#if defined(FF7_NOFASTSWAP) || defined(FF7_TRIVERIFY) || defined(FF7_FASTVERIFY) || defined(FF7_NOFASTTRI)
    if (cur + 176u < cur || cur + 176u > sent) { ff7_tri_stat[4]++; return 0; }
#endif
#ifdef FF7_TRIVERIFY
    {
        unsigned nI, vI, nN, vN; int r;
        tri_save(&snap0);
        ff7_cmdend_hold = 1; ff7_cmdend_n = 0;
        tri_nested = 1; ff7_stop_pc = SR[31] & 0xFFC; *RSP_INFO_NAME.SP_PC_REG = 0x04001280;
        run_task();
        tri_nested = 0; ff7_stop_pc = 0xFFFFFFFFu;
        tri_save(&snapI); nI = ff7_cmdend_n; vI = ff7_cmdend_val;
        tri_restore(&snap0); ff7_cmdend_n = 0;
        ff7_tri_exitpc = 0; r = ff7_tri_native();
        tri_save(&snapN); nN = ff7_cmdend_n; vN = ff7_cmdend_val;
        if (r) ff7_tri_stat[6]++;
        ff7_tri_stat[5]++;
        tri_compare(nI, vI, nN, vN);
        if (ff7_tri_stat[6] && ff7_tri_stat[6] < 4 && !tri_chk_mode && (memcmp(snapI.dmem, snapN.dmem, 0x1000) || memcmp(snapI.vacc, snapN.vacc, sizeof snapI.vacc))) {
            tri_restore(&snap0); tri_trace_n = 0; ff7_trace_on = 1; tri_nested = 1; ff7_stop_pc = SR[31] & 0xFFC; *RSP_INFO_NAME.SP_PC_REG = 0x04001280; run_task(); tri_nested = 0; ff7_trace_on = 0; ff7_stop_pc = 0xFFFFFFFFu;
            tri_restore(&snap0); tri_chk_mode = 1; tri_chk_i = 0; tri_chk_bad = 0; ff7_tri_native(); tri_chk_mode = 0;
            FF7_DIAG_CALL(ff7_diag_printf("TRIV trace n=%d chk=%d bad=%d", tri_trace_n, tri_chk_i, tri_chk_bad));
        }
        tri_restore(&snapI);
        ff7_cmdend_hold = 0;
        SP_DMA_WRITE();
        if (nI) { GET_RCP_REG(DPC_END_REG) = vI; GBI_phase(); }
        *pc = SR[31] & 0xFFC;
        return 1;
    }
#else
#ifdef FF7_FASTVERIFY
    if ((cur & 0x00FFFFF8ul) + 176u <= 0x00800000ul) { fv_hook(cur); ff7_tri_stat[1]++; *pc = SR[31] & 0xFFC; return 1; }
#endif
#if !defined(FF7_NOFASTTRI) && !defined(FF7_FASTVERIFY)
    if ((cur & 0x00FFFFF8ul) + 176u <= 0x00800000ul) {
#ifdef FF7_DIAG
        { static unsigned long long facc; static unsigned int fn; unsigned int t0 = ff7_tb();
          ff7_tri_fast(); facc += (unsigned int)(ff7_tb() - t0);
          if (++fn == 20000) FF7_DIAG_CALL(ff7_diag_printf("TRIFAST %u calls avg %u timebase ticks drawn=%u rejected=%u culled=%u", fn, (unsigned)(facc / fn), ff7_fast_stat[0], ff7_fast_stat[1], ff7_fast_stat[2])); }
#else
        ff7_tri_fast();
#endif
        ff7_tri_stat[1]++;
        *pc = SR[31] & 0xFFC;
        return 1;
    }
#endif
    if (cur + 176u < cur || cur + 176u > sent) { ff7_tri_stat[4]++; return 0; }
#ifdef FF7_DIAG
    { static unsigned long long acc; static unsigned int n; unsigned int t0 = ff7_tb(), rc;
      rc = ff7_tri_native(); acc += (unsigned int)(ff7_tb() - t0);
      if (++n == 4000) { FF7_DIAG_CALL(ff7_diag_printf("TRINATIVE %u calls avg %u timebase ticks (x12 = Gekko cycles) fallbacks sig=%u clip=%u ptr=%u buf=%u total=%u", n, (unsigned)(acc / n), ff7_tri_stat[2], ff7_tri_stat[3], ff7_tri_stat[7], ff7_tri_stat[4], ff7_tri_stat[0])); acc = 0; n = 0; }
      if (rc) { static int w; if (!w++) FF7_DIAG_CALL(ff7_diag_printf("FF7 tri native BAIL")); } }
#else
    if (ff7_tri_native() != 0) {
        static int warned;
        if (!warned++) FF7_DIAG_CALL(ff7_diag_printf("FF7 tri native BAIL (state now inconsistent)"));
    }
#endif
    ff7_tri_stat[1]++;
    *pc = SR[31] & 0xFFC;
    return 1;
#endif
}

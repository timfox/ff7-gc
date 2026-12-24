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

unsigned int ff7_tri_stat[8]; /* 0 calls 1 native 2 fallback-sig 3 fallback-clip 4 fallback-buf 5 verified 6 mismatches */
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

#ifdef FF7_TRIVERIFY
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

int ff7_tri_hook(u32 *pc)
{
    u32 a0 = SR[4] & 0xFFF, a1 = SR[5] & 0xFFF, a2 = SR[6] & 0xFFF, cur, sent;
    unsigned int clip;
    if (tri_nested) return 0;
    ff7_tri_stat[0]++;
    if (!tri_check_sig()) { ff7_tri_stat[2]++; return 0; }
    if ((a0 | a1 | a2) & 3u) { ff7_tri_stat[7]++; return 0; } /* odd/out-of-range vertex pointer: cxd4 loads then silently no-op (stale lanes) */
    clip = (*(u16 *)(DMEM + ((a0 + 6) & 0xFFF)) | *(u16 *)(DMEM + ((a1 + 6) & 0xFFF)) | *(u16 *)(DMEM + ((a2 + 6) & 0xFFF)));
    if (clip & 0x1F00) { ff7_tri_stat[3]++; return 0; }
    cur = *(u32 *)(DMEM + 0x1d0); sent = *(u32 *)(DMEM + 0x1d4);
    if (cur + 176u < cur || cur + 176u > sent) { ff7_tri_stat[4]++; return 0; }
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

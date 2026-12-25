/* Cube64 glue for the vendored mupen64plus-rsp-cxd4 core (CC0, see cxd4/README_LICENSE.txt).
 *
 * Single translation unit, like cxd4's own lto.c, replacing cxd4's module.c (which pulls in
 * host file I/O, DLL exports, signal handlers and rand()/time()).
 *
 * PowerPC (GameCube) is big-endian: ENDIAN_M = 0, no SSE2, DMEM/IMEM/RDRAM are used as plain
 * big-endian byte arrays exactly as Cube64 stores them. RDRAM DMA mask is 0x7FFFFF (8 MB with
 * the Expansion Pak). */
#undef ENDIAN_M
#define ENDIAN_M 0U
#undef ARCH_MIN_SSE2
#ifdef ARCH_MIN_SSE2
#error cxd4 must not use SSE2 on PowerPC
#endif

/* Avoid link-time collisions with Cube64/glN64 globals (DMEM, IMEM, ...): rename inside this TU only. */
#define DMEM cxd4_DMEM
#define IMEM cxd4_IMEM
#define DRAM cxd4_DRAM
#define SR cxd4_SR
#define VR cxd4_VR
#define CR cxd4_CR
#define conf cxd4_conf
#define message cxd4_message
#define update_conf cxd4_update_conf
#define GBI_phase cxd4_GBI_phase

#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "cxd4/module.h"
#include "cxd4/su.h"
#include "cxd4/vu/vu.h"

#include "cxd4/su.c"
#include "cxd4/vu/vu.c"
#include "cxd4/vu/multiply.c"
#include "cxd4/vu/add.c"
#include "cxd4/vu/select.c"
#include "cxd4/vu/logical.c"
#include "cxd4/vu/divide.c"

#include "hle_internal.h"
#include "hle_external.h"
#include "cxd4_core.h"
#include "../main/ff7_diag.h"

RSP_INFO RSP_INFO_NAME;
p_func GBI_phase;

NOINLINE void message(const char *body)
{
    /* cxd4 reports unimplemented/odd cases here; no host I/O on GameCube.
     * FF7_DIAG: print each distinct (message, instruction word) once, with the RSP PC. */
#ifdef FF7_DIAG
    static const char *seen_b[96]; static u32 seen_w[96]; static unsigned nseen, total;
    unsigned i; char t[64], *q = t; const char *c;
    total++;
    for (i = 0; i < nseen; i++) if (seen_b[i] == body && seen_w[i] == inst_word) return;
    if (nseen >= 96) return;
    seen_b[nseen] = body; seen_w[nseen] = inst_word; nseen++;
    for (c = body; *c && q < t + 60; c++) *q++ = (*c == '\n') ? ' ' : *c;
    *q = 0;
    ff7_diag_printf("cxd4: %s op=%08x pc=%03x (distinct #%u, total %u)", t, (unsigned)inst_word,
        (unsigned)(GET_RCP_REG(SP_PC_REG) & 0xFFF), nseen, total);
#else
    (void)body;
#endif
}
NOINLINE void update_conf(const char *source) { (void)source; memset(conf, 0, 32); }
NOINLINE void export_data_cache(void) {}
NOINLINE void export_instruction_cache(void) {}
void export_SP_memory(void) {}

#include "cxd4_fast.h"
/* tiny3d variant report (rsp_hle/t3d_match.h), defined in every build so VI.cpp / dma.c always link */
int t3d_imem_cpu_dirty = 1;
char t3d_osd[64], t3d_osd_tag[16]; unsigned int t3d_osd_frames;
#if defined(FF7_TRI) || defined(FF7_TRIVERIFY) || defined(FF7_VTX) || defined(FF7_VTXVERIFY)
#include "t3d_match.h"
#endif
#if defined(FF7_TRI) || defined(FF7_TRIVERIFY)
#include "ff7_tri.h"
#endif
#if defined(FF7_VTX) || defined(FF7_VTXVERIFY)
#include "ff7_vtx.h"
#endif
#if defined(FF7_MIX) || defined(FF7_MIXVERIFY)
#include "ff7_ovl.h"
#endif

#ifdef FF7_DIAG
/* per-IMEM-image RSP time since the last report (called from ff7_prof_report every ~5 s) */
#ifndef FF7_OVT_N
#define FF7_OVT_N 40
#endif
void ff7_ovt_report(unsigned int dt)
{
#ifdef FF7_OVT
    static unsigned long long last[FF7_OVT_N]; static unsigned int lastk[FF7_OVT_N]; unsigned int k;
    for (k = 0; k < FF7_OVT_N; k++) { unsigned long long d = ff7_ovt_tb[k] - last[k]; unsigned int kk = ff7_ovt_kick[k] - lastk[k];
        if (d * 200ull > dt) ff7_diag_printf("OVT %u sig=%08x w=%08x,%08x,%08x %.1f%% kicks=%u", k, k < ff7_ovt_n ? ff7_ovt_sig[k] : 0, ff7_ovt_w[k][1], ff7_ovt_w[k][2], ff7_ovt_w[k][3], 100.0 * d / dt, kk);
        last[k] = ff7_ovt_tb[k]; lastk[k] = ff7_ovt_kick[k]; }
#if defined(FF7_MIX)
    { extern void ff7_ovl_report_x(void); ff7_ovl_report_x(); }
#endif
#else
    (void)dt;
#endif
}
#endif
static struct hle_t *g_h;
static int g_init;
unsigned int cxd4_kicks;
int rsp_interp_ran;   /* tells gc_memory do_SP_task to leave SP_STATUS/MI as the microcode left them */

#ifdef FF7_RSPHIST
extern unsigned int ff7_rsp_hist[64], ff7_rsp_vhist[64], ff7_rsp_lshist[2][32], ff7_rsp_pchist[1024];
#endif
static void cxd4_check_interrupts(void) { HleCheckInterrupts(g_h->user_defined); }
static void cxd4_dp_end(void) { HleProcessRdpList(g_h->user_defined); }

static void cxd4_init(struct hle_t *h)
{
    int i, j;
    g_h = h;
    if (g_init) return;
    g_init = 1;

    RSP_INFO_NAME.RDRAM = h->dram;
    RSP_INFO_NAME.DMEM = h->dmem;
    RSP_INFO_NAME.IMEM = h->imem;
    RSP_INFO_NAME.MI_INTR_REG = (pu32)h->mi_intr;
    RSP_INFO_NAME.SP_PC_REG = (pu32)h->sp_pc;
    RSP_INFO_NAME.SP_STATUS_REG = (pu32)h->sp_status;
    RSP_INFO_NAME.SP_RD_LEN_REG = (pu32)h->sp_rd_length;
    RSP_INFO_NAME.SP_WR_LEN_REG = (pu32)h->sp_wr_length;
    RSP_INFO_NAME.SP_MEM_ADDR_REG = (pu32)h->sp_mem_addr;
    RSP_INFO_NAME.SP_DRAM_ADDR_REG = (pu32)h->sp_dram_addr;
    RSP_INFO_NAME.SP_DMA_FULL_REG = (pu32)h->sp_dma_full;
    RSP_INFO_NAME.SP_DMA_BUSY_REG = (pu32)h->sp_dma_busy;
    RSP_INFO_NAME.SP_SEMAPHORE_REG = (pu32)h->sp_semaphore;
    RSP_INFO_NAME.DPC_START_REG = (pu32)h->dpc_start;
    RSP_INFO_NAME.DPC_END_REG = (pu32)h->dpc_end;
    RSP_INFO_NAME.DPC_CURRENT_REG = (pu32)h->dpc_current;
    RSP_INFO_NAME.DPC_STATUS_REG = (pu32)h->dpc_status;
    RSP_INFO_NAME.DPC_CLOCK_REG = (pu32)h->dpc_clock;
    RSP_INFO_NAME.DPC_BUFBUSY_REG = (pu32)h->dpc_bufbusy;
    RSP_INFO_NAME.DPC_PIPEBUSY_REG = (pu32)h->dpc_pipebusy;
    RSP_INFO_NAME.DPC_TMEM_REG = (pu32)h->dpc_tmem;
    RSP_INFO_NAME.CheckInterrupts = cxd4_check_interrupts;
    RSP_INFO_NAME.ProcessRdpList = cxd4_dp_end;

    DRAM = h->dram; DMEM = h->dmem; IMEM = h->imem;
    CR[0x0] = RSP_INFO_NAME.SP_MEM_ADDR_REG;   CR[0x1] = RSP_INFO_NAME.SP_DRAM_ADDR_REG;
    CR[0x2] = RSP_INFO_NAME.SP_RD_LEN_REG;     CR[0x3] = RSP_INFO_NAME.SP_WR_LEN_REG;
    CR[0x4] = RSP_INFO_NAME.SP_STATUS_REG;     CR[0x5] = RSP_INFO_NAME.SP_DMA_FULL_REG;
    CR[0x6] = RSP_INFO_NAME.SP_DMA_BUSY_REG;   CR[0x7] = RSP_INFO_NAME.SP_SEMAPHORE_REG;
    CR[0x8] = RSP_INFO_NAME.DPC_START_REG;     CR[0x9] = RSP_INFO_NAME.DPC_END_REG;
    CR[0xA] = RSP_INFO_NAME.DPC_CURRENT_REG;   CR[0xB] = RSP_INFO_NAME.DPC_STATUS_REG;
    CR[0xC] = RSP_INFO_NAME.DPC_CLOCK_REG;     CR[0xD] = RSP_INFO_NAME.DPC_BUFBUSY_REG;
    CR[0xE] = RSP_INFO_NAME.DPC_PIPEBUSY_REG;  CR[0xF] = RSP_INFO_NAME.DPC_TMEM_REG;

    /* Vector/scalar register state starts at zero. The live SP/DPC registers are Cube64's
     * and must not be re-initialised here (cxd4's init_regs() would overwrite them). */
    for (i = 0; i < N; i++) {
        VACC_H[i] = 0; VACC_M[i] = 0; VACC_L[i] = 0;
        cf_ne[i] = cf_co[i] = cf_clip[i] = cf_comp[i] = cf_vce[i] = 0;
    }
    for (i = 0; i < 32; i++) {
        SR[i] = 0;
        for (j = 0; j < N; j++) VR[i][j] = 0;
    }

    su_max_address = 0x007FFFFFul;      /* 8 MB RDRAM (Expansion Pak) */
    MF_SP_STATUS_TIMEOUT = 64;          /* single-threaded: a status poll loop cannot be satisfied */
    GBI_phase = cxd4_dp_end;
    ff7_fastvu_install();
#if defined(FF7_MIX) || defined(FF7_MIXVERIFY)
    ff7_ovl_init();
#endif
}

/* Run the microcode until BREAK / HALT. Called when the CPU clears SP_STATUS.HALT. */
unsigned int cxd4_run(struct hle_t *h)
{
    int i;
    cxd4_init(h);
    cxd4_kicks++;
    for (i = 0; i < NUMBER_OF_SCALAR_REGISTERS; i++) MFC0_count[i] = 0;
    *h->sp_pc = 0x04001000 | (*h->sp_pc & 0xFFC);
#if defined(FF7_TRI) || defined(FF7_TRIVERIFY) || defined(FF7_VTX) || defined(FF7_VTXVERIFY)
    if (t3d_imem_cpu_dirty) { ff7_imem_gen++; t3d_imem_full(); }
#endif
    cxd4_yielded = 0;
    run_task();
#if defined(FF7_RSPHIST) && defined(FF7_DIAG)
    if ((cxd4_kicks % 150) == 0) {
        char b[220]; int k, o = 0; unsigned int tot = 0, big;
        for (k = 0; k < 64; k++) tot += ff7_rsp_hist[k];
        ff7_diag_printf("RSPHIST kick=%u total=%u cop2=%u lwc2=%u swc2=%u", cxd4_kicks, tot, ff7_rsp_hist[022], ff7_rsp_hist[062], ff7_rsp_hist[072]);
        big = tot / 300;
        for (k = 0; k < 64; k++) if (ff7_rsp_vhist[k] > big && o < 190) o += snprintf(b + o, sizeof b - o, "v%02o=%u ", k, ff7_rsp_vhist[k]);
        ff7_diag_printf("VOPS %s", b); o = 0;
        for (k = 0; k < 32; k++) if (ff7_rsp_lshist[0][k] + ff7_rsp_lshist[1][k] > big && o < 190) o += snprintf(b + o, sizeof b - o, "ls%02o=%u/%u ", k, ff7_rsp_lshist[0][k], ff7_rsp_lshist[1][k]);
        ff7_diag_printf("LSOPS %s", b); o = 0;
        for (k = 0; k < 64; k++) if (ff7_rsp_hist[k] > big && o < 190) o += snprintf(b + o, sizeof b - o, "op%02o=%u ", k, ff7_rsp_hist[k]);
        ff7_diag_printf("OPS %s", b);
        if ((cxd4_kicks % 600) == 0) { unsigned int t2 = 0; for (k = 0; k < 1024; k++) t2 += ff7_rsp_pchist[k];
            o = 0; for (k = 0; k < 1024; k += 8) { unsigned int sm = 0; int q; for (q = 0; q < 8; q++) sm += ff7_rsp_pchist[k + q];
                if (sm * 100ull > t2 && o < 200) o += snprintf(b + o, sizeof b - o, "%03x:%u%% ", k * 4, (unsigned)(sm * 100ull / t2)); }
            ff7_diag_printf("PCHIST %s", b);
            { extern unsigned int ff7_ovl_pchist[12][1024], ff7_ovl_sig[12], ff7_ovl_n; unsigned int ov;
              for (ov = 0; ov < ff7_ovl_n; ov++) { unsigned int ot = 0, j;
                for (j = 0; j < 1024; j++) ot += ff7_ovl_pchist[ov][j];
                ff7_diag_printf("OVL%u sig=%08x instr=%u(%u%%)", ov, ff7_ovl_sig[ov], ot, (unsigned)(ot * 100ull / (t2 ? t2 : 1)));
                /* interpreted-instruction counts per word PC: every word above 0.5% of the image, 8 per line */
                for (j = 0, o = 0; j < 1024; j++) if (ff7_ovl_pchist[ov][j] * 200ull > ot) {
                    o += snprintf(b + o, sizeof b - o, " %03x:%u", j * 4, ff7_ovl_pchist[ov][j]);
                    if (o > 150) { ff7_diag_printf("PCW %08x%s", ff7_ovl_sig[ov], b); o = 0; } }
                if (o) ff7_diag_printf("PCW %08x%s", ff7_ovl_sig[ov], b); } } }
    }
#endif
    *h->sp_pc &= 0xFFC;
    /* The RSP only 'halted' because it was spinning on SP_STATUS waiting for the CPU (e.g.
       libdragon rdpq validator handshake: SET_SIG0|SET_INTR then wait for the CPU to clear SIG0).
       Report it as still running; rsp_resume_if_yielded() continues it once the CPU acts. */
    if (cxd4_yielded) *h->sp_status &= ~SP_STATUS_HALT;
    return cxd4_kicks;
}
#if defined(FF7_MIX) && defined(FF7_DIAG)
void ff7_ovl_report_x(void) { ff7_ovl_report(); }
#endif

/* ff7_diag.h - lightweight OSReport diagnostics for Cube64 (compile with -DFF7_DIAG).
 *
 * Everything routes through SYS_Report (Dolphin: OSREPORT log; hardware: USB Gecko / EXI).
 * Hooks are rate limited per category (first N events, then every Mth) so no tight loop
 * is flooded: dense SYS_Report output can stall EXI. With FF7_DIAG undefined every macro
 * compiles to nothing.
 */
#ifndef FF7_DIAG_H
#define FF7_DIAG_H

#ifdef FF7_DIAG
#ifdef __cplusplus
extern "C" {
#endif
void ff7_diag_printf(const char* fmt, ...) __attribute__((format(printf,1,2)));
/* Returns 1 if event number n of a category should be printed: first `first`, then every `every`th. */
static inline int ff7_diag_gate(unsigned int n, unsigned int first, unsigned int every)
{ return n < first || (every && (n % every) == 0); }
void ff7_diag_rom_boot(void);
void ff7_diag_pi_dma(unsigned long cart, unsigned long dram, unsigned long len, unsigned long done);
void ff7_diag_pi_bg(unsigned long cart, unsigned long dram, unsigned long len);
void ff7_diag_pi_crc(unsigned long cart, const unsigned char* data, unsigned long len);
void ff7_diag_vi_write(unsigned int reg_off, unsigned long val);
void ff7_diag_sp_status(unsigned long w);
void ff7_diag_sp_dma(int to_rsp, unsigned long mem, unsigned long dram, unsigned long len, unsigned long cnt);
void ff7_diag_rsp_dispatch(int mode);
void ff7_diag_rsp_dmem_strings(const unsigned char *d);
void ff7_diag_rsp_trace(unsigned int kick, unsigned int i, unsigned int pc, unsigned int op, unsigned int rt);
void ff7_diag_rsp_interp(unsigned int n, unsigned int pc, unsigned int op, unsigned int vskip, unsigned int status);
void ff7_diag_rsp_ucode(unsigned long uc_start, unsigned long uc_dstart, unsigned long uc_dsize,
                        int is_task, const void* dmem, const void* imem, int known);
void ff7_diag_dp(unsigned long start, unsigned long end);
void ff7_diag_vi_sample(void);
void ff7_diag_unimpl(const char* what, unsigned long pc, unsigned long op);
void ff7_diag_cop0(const char* what, unsigned long pc);
void ff7_diag_status_write(unsigned long old, unsigned long nw, unsigned long pc);
void ff7_diag_exception(unsigned long cause, unsigned long pc);
#ifdef __cplusplus
}
#endif
#define FF7_DIAG_CALL(x) x
/* Guest-timebase profiling (Dolphin's timebase follows emulated Gekko cycles). Buckets: */
enum { FF7P_RSP, FF7P_RDPLIST, FF7P_TRI, FF7P_TRIDRAW, FF7P_FRAME, FF7P_NTRI, FF7P_NVTX, FF7P_PIDMA, FF7P_AUDIO, FF7P_VIPRES, FF7P_INTERP, FF7P_RDPIN, FF7P_SWFILL, FF7P_SWTEX, FF7P_TEXUPD, FF7P_EFB, FF7P_DRAWDONE, FF7P_SWCHK, FF7P_CPU, FF7P_N };
#ifdef __cplusplus
extern "C" {
#endif
extern unsigned long long ff7_prof[FF7P_N];
extern unsigned int ff7_prof_cnt[FF7P_N];
static inline unsigned int ff7_tb(void) { unsigned int t; __asm__ volatile("mftb %0" : "=r"(t)); return t; }
/* Exclusive (non-overlapping) accounting: every FF7_PROF_BEGIN pushes its bucket, END pops; ff7_ex[b] is time spent in b itself.
 * Time outside any bucket goes to FF7P_CPU (R4300 dynarec code, idle loop, IRQ handlers). */
extern unsigned long long ff7_ex[FF7P_N];
extern unsigned int ff7_ex_cur, ff7_ex_t0;
static inline unsigned int ff7_x_enter(unsigned int b) { unsigned int t = ff7_tb(), p = ff7_ex_cur; ff7_ex[p] += (unsigned int)(t - ff7_ex_t0); ff7_ex_t0 = t; ff7_ex_cur = b; return p; }
static inline void ff7_x_leave(unsigned int p) { unsigned int t = ff7_tb(); ff7_ex[ff7_ex_cur] += (unsigned int)(t - ff7_ex_t0); ff7_ex_t0 = t; ff7_ex_cur = p; }
#define FF7_PROF_BEGIN(v, b) unsigned int v = ff7_tb(); unsigned int v##_x = ff7_x_enter(b)
#define FF7_PROF_END(b, v) do { ff7_prof[b] += (unsigned int)(ff7_tb() - (v)); ff7_prof_cnt[b]++; ff7_x_leave(v##_x); } while (0)
/* software rasteriser redraw statistics: kind 0 = fill, 1 = copy texrect */
void ff7_sw_note(int kind, const unsigned char* base, unsigned int stride, int x0, int y0, int x1, int y1);
/* GX_DrawDone with timing (waits for the GP) */
void ff7_drawdone(void);
void ff7_prof_report(void);
#define FF7_IOP_NOTE(m, t) ff7_iop_note(m, t)
extern int ff7_in_rsp;   /* 1 while the cxd4 interpreter runs (RDP lists processed meanwhile are inside the RSP bucket) */
/* R4300 ops that the dynarec hands to the interpreter (decodeNInterpret): per-op count and guest time */
void ff7_iop_note(unsigned int mips, unsigned int ticks);
#ifdef __cplusplus
}
#endif
#else
#define FF7_DIAG_CALL(x) ((void)0)
#define FF7_PROF_BEGIN(v, b) ((void)0)
#define FF7_PROF_END(b, v) ((void)0)
#define FF7_IOP_NOTE(m, t) ((void)0)
#endif

#endif

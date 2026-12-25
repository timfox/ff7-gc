/* ff7_diag.c - see ff7_diag.h */
#ifdef FF7_DIAG
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ogc/system.h>
#include <ogc/gx.h>
#include "ff7_diag.h"
#include "rom.h"
#include "../r4300/r4300.h"
#include "../gc_memory/memory.h"
#include "../main/wii64config.h"

extern rom_header ROM_HEADER;
extern int rom_length;
extern unsigned long dynacore;
extern char renderCpuFramebuffer;

void ff7_diag_printf(const char* fmt, ...)
{
	char buf[200];
	va_list ap; va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	SYS_Report("[FF7] %s\n", buf);
}

unsigned long long ff7_prof[FF7P_N];
unsigned int ff7_prof_cnt[FF7P_N];
int ff7_in_rsp;
unsigned long long ff7_ex[FF7P_N];
unsigned int ff7_ex_cur = FF7P_CPU, ff7_ex_t0;
unsigned int ff7_presented;   /* frames handed to the XFB by the plugin (VI_GX_showFPS) */

void ff7_drawdone(void)
{
	FF7_PROF_BEGIN(pdd, FF7P_DRAWDONE);
	GX_DrawDone();
	FF7_PROF_END(FF7P_DRAWDONE, pdd);
}

/* software-rasteriser redraw statistics: how often does a rect land on the same place and produce the same pixels as last time */
static struct { unsigned int key, hash; } sw_tab[2][1024];
static unsigned int sw_calls[2], sw_same[2]; static unsigned long long sw_pix[2], sw_samepix[2];
void ff7_sw_note(int kind, const unsigned char* base, unsigned int stride, int x0, int y0, int x1, int y1)
{
	unsigned int h = 2166136261u, key; int y, x;
	for (y = y0; y < y1; y++) {
		const unsigned short* row = (const unsigned short*)(base + (unsigned int)y * stride) + x0;
		for (x = 0; x < x1 - x0; x++) { h ^= row[x]; h *= 16777619u; }
	}
	key = ((unsigned int)(base - (const unsigned char*)0) * 2654435761u) ^ ((unsigned int)x0 << 24) ^ ((unsigned int)y0 << 16) ^ ((unsigned int)x1 << 8) ^ (unsigned int)y1 ^ ((unsigned int)(y1 - y0) << 20);
	{
		unsigned int slot = (key ^ (key >> 10)) & 1023;
		unsigned long long pix = (unsigned long long)(x1 - x0) * (unsigned int)(y1 - y0);
		sw_calls[kind]++; sw_pix[kind] += pix;
		if (sw_tab[kind][slot].key == key && sw_tab[kind][slot].hash == h) { sw_same[kind]++; sw_samepix[kind] += pix; }
		sw_tab[kind][slot].key = key; sw_tab[kind][slot].hash = h;
	}
}
/* interpreted R4300 ops: key = opcode (0..63), 64+funct (SPECIAL), 128+rt (REGIMM), 160+rs (COP0), 192+rs (COP1), 224+funct (SPECIAL2/other) */
static unsigned int iop_cnt[256]; static unsigned long long iop_tb[256];
void ff7_iop_note(unsigned int m, unsigned int ticks)
{
	unsigned int op = m >> 26, k = op;
	if (op == 0) k = 64 + (m & 63); else if (op == 1) k = 128 + ((m >> 16) & 31);
	else if (op == 0x10) k = 160 + ((m >> 21) & 31); else if (op == 0x11) k = 192 + ((m >> 21) & 31);
	iop_cnt[k]++; iop_tb[k] += ticks;
}
static const char *iop_name(unsigned int k, char *b)
{
	static const char *sp[64] = { "SLL",0,"SRL","SRA","SLLV",0,"SRLV","SRAV","JR","JALR",0,0,"SYSCALL","BREAK",0,"SYNC","MFHI","MTHI","MFLO","MTLO","DSLLV",0,"DSRLV","DSRAV","MULT","MULTU","DIV","DIVU","DMULT","DMULTU","DDIV","DDIVU",
		"ADD","ADDU","SUB","SUBU","AND","OR","XOR","NOR",0,0,"SLT","SLTU","DADD","DADDU","DSUB","DSUBU",0,0,0,0,0,0,0,0,"DSLL",0,"DSRL","DSRA","DSLL32",0,"DSRL32","DSRA32" };
	static const char *pr[64] = { 0,0,"J","JAL","BEQ","BNE","BLEZ","BGTZ","ADDI","ADDIU","SLTI","SLTIU","ANDI","ORI","XORI","LUI","COP0","COP1","COP2","COP3","BEQL","BNEL","BLEZL","BGTZL","DADDI","DADDIU","LDL","LDR",0,0,0,0,
		"LB","LH","LWL","LW","LBU","LHU","LWR","LWU","SB","SH","SWL","SW","SDL","SDR","SWR","CACHE","LL","LWC1","LWC2",0,"LLD","LDC1","LDC2","LD","SC","SWC1","SWC2",0,"SCD","SDC1","SDC2","SD" };
	const char *n = 0;
	if (k < 64) n = pr[k];
	else if (k < 128) n = sp[k - 64];
	if (n) return n;
	sprintf(b, "grp%u/%u", k >> 5, k & 31); return b;
}
void ff7_prof_report(void)
{
	static unsigned int last_tb, n; static unsigned long long last[FF7P_N]; static unsigned int lastc[FF7P_N];
	unsigned int now = ff7_tb(), dt = now - last_tb; int i;
	if (!last_tb) { last_tb = now; return; }
	if (dt < 40500000u * 5) return;		/* every ~5 emulated seconds (timebase 40.5 MHz) */
	ff7_diag_printf("PROF #%u dt=%.2fs rsp=%.1f%%(%u) rdplist=%.1f%%(%u) tri=%.1f%%(%u) tridraw=%.1f%%(%u) frame=%.1f%%(%u)", n++, dt / 40500000.0,
		100.0*(ff7_prof[0]-last[0])/dt, ff7_prof_cnt[0]-lastc[0], 100.0*(ff7_prof[1]-last[1])/dt, ff7_prof_cnt[1]-lastc[1],
		100.0*(ff7_prof[2]-last[2])/dt, ff7_prof_cnt[2]-lastc[2], 100.0*(ff7_prof[3]-last[3])/dt, ff7_prof_cnt[3]-lastc[3],
		100.0*(ff7_prof[4]-last[4])/dt, ff7_prof_cnt[4]-lastc[4]);
	{ extern unsigned int ff7_idle_skips; static unsigned int lis; ff7_diag_printf("PROF2 native_tri=%.1f%%(%u) native_vtx=%.1f%%(%u) idle_skips=%u", 100.0*(ff7_prof[5]-last[5])/dt, ff7_prof_cnt[5]-lastc[5], 100.0*(ff7_prof[6]-last[6])/dt, ff7_prof_cnt[6]-lastc[6], ff7_idle_skips - lis); lis = ff7_idle_skips; }
	{
		/* where the emulated GameCube time went (all values are timebase ticks of the guest, not host wall time) */
		static unsigned long long l2[FF7P_N]; unsigned long long d[FF7P_N]; int j; double rdp_out, other;
		for (j = 0; j < FF7P_N; j++) d[j] = ff7_prof[j] - l2[j];
		rdp_out = (double)(d[FF7P_RDPLIST] - d[FF7P_RDPIN]);
		other = (double)dt - (double)d[FF7P_RSP] - rdp_out - (double)d[FF7P_PIDMA] - (double)d[FF7P_AUDIO] - (double)d[FF7P_VIPRES];
		ff7_diag_printf("PROF3 rsp(incl rdp inside)=%.1f%% rdp_outside_rsp=%.1f%% pi_dma=%.1f%%(%u) audio_cb=%.1f%%(%u) vi_present=%.1f%%(%u) | cpu_other(dynarec+idle+irq)=%.1f%% of which interpreted_ops=%.1f%%(%u)",
			100.0*d[FF7P_RSP]/dt, 100.0*rdp_out/dt, 100.0*d[FF7P_PIDMA]/dt, ff7_prof_cnt[FF7P_PIDMA]-lastc[FF7P_PIDMA], 100.0*d[FF7P_AUDIO]/dt, ff7_prof_cnt[FF7P_AUDIO]-lastc[FF7P_AUDIO],
			100.0*d[FF7P_VIPRES]/dt, ff7_prof_cnt[FF7P_VIPRES]-lastc[FF7P_VIPRES], 100.0*other/dt, 100.0*d[FF7P_INTERP]/dt, ff7_prof_cnt[FF7P_INTERP]-lastc[FF7P_INTERP]);
		for (j = 0; j < FF7P_N; j++) l2[j] = ff7_prof[j];
		{ /* top interpreted R4300 ops by guest time since the last report */
			static unsigned int lc[256]; static unsigned long long lt[256]; unsigned int best[5] = {0}, nb = 0, k, m; char nbuf[16], out[200]; int o = 0;
			for (k = 0; k < 256; k++) { unsigned long long t = iop_tb[k] - lt[k]; if (!t) continue;
				for (m = 0; m < nb && (iop_tb[best[m]] - lt[best[m]]) >= t; m++);
				if (m < 5) { unsigned int q; for (q = (nb < 5 ? nb : 4); q > m; q--) best[q] = best[q-1]; best[m] = k; if (nb < 5) nb++; } }
			for (m = 0; m < nb; m++) { k = best[m]; o += snprintf(out + o, sizeof out - o, "%s=%.2f%%(%u) ", iop_name(k, nbuf), 100.0*(iop_tb[k]-lt[k])/dt, iop_cnt[k]-lc[k]); }
			if (nb) ff7_diag_printf("IOPS top interpreted R4300 ops: %s", out);
			for (k = 0; k < 256; k++) { lc[k] = iop_cnt[k]; lt[k] = iop_tb[k]; }
		}
	}
	{
		/* complete, non-overlapping split of emulated GameCube time (exclusive buckets) */
		int j; static unsigned long long lx[FF7P_N]; static unsigned int lpres, lvi, lsc[2], lss[2]; static unsigned long long lsp[2], lssp[2];
		static const char* const nm[FF7P_N] = { "rsp_interp","rdp_cmds","tri_setup","tri_gxdraw","frame_u","native_tri","native_vtx","pi_dma","audio","vi_present","r4300_interp_ops","rdpin_u",
			"sw_fill","sw_texrect","texcache_update","efb_copy","gx_drawdone","DIAG_OVERHEAD","cpu_dynarec_idle_irq" };
		unsigned long long d[FF7P_N], tot = 0; char out[400]; int o = 0; unsigned int vi = ff7_prof_cnt[FF7P_VIPRES] - lvi, pr = ff7_presented - lpres;
		double fr = pr ? (double)pr : 1.0;
		ff7_x_leave(ff7_ex_cur);	/* flush the running bucket */
		for (j = 0; j < FF7P_N; j++) { d[j] = ff7_ex[j] - lx[j]; lx[j] = ff7_ex[j]; tot += d[j]; }
		ff7_diag_printf("XPROF #%u window=%.2fs presented=%u (%.1f FPS) vi_updates=%u (%.1f/s) accounted=%.1f%%", n - 1, dt / 40500000.0, pr, pr * 40500000.0 / dt, vi, vi * 40500000.0 / dt, 100.0 * tot / dt);
		for (j = 0; j < FF7P_N; j++) {
			if (j == FF7P_FRAME || j == FF7P_RDPIN || !d[j]) continue;
			o += snprintf(out + o, sizeof out - o, "%s=%.2f ", nm[j], 100.0 * d[j] / dt);
			if (o > 120) { ff7_diag_printf("XP#%u %s", n - 1, out); o = 0; }
		}
		if (o) ff7_diag_printf("XP#%u %s", n - 1, out);
		ff7_diag_printf("XSW#%u fill: n=%u pix=%llu same=%u (%llu) | tex: n=%u pix=%llu same=%u (%llu)",
			n - 1, sw_calls[0]-lsc[0], sw_pix[0]-lsp[0], sw_same[0]-lss[0], sw_samepix[0]-lssp[0], sw_calls[1]-lsc[1], sw_pix[1]-lsp[1], sw_same[1]-lss[1], sw_samepix[1]-lssp[1]);
		for (j = 0; j < 2; j++) { lsc[j] = sw_calls[j]; lss[j] = sw_same[j]; lsp[j] = sw_pix[j]; lssp[j] = sw_samepix[j]; }
		lpres = ff7_presented; lvi = ff7_prof_cnt[FF7P_VIPRES];
	}
	{ extern void ff7_ovt_report(unsigned int dt); ff7_ovt_report(dt); }
#ifdef FF7_RSPHIST
	{
		extern unsigned int ff7_rsp_hist[64], ff7_rsp_vhist[64], ff7_rsp_lshist[2][32];
		static unsigned int hn; unsigned int tot = 0, v = 0, ls = 0;
		for (i = 0; i < 64; i++) tot += ff7_rsp_hist[i];
		v = ff7_rsp_hist[022]; ls = ff7_rsp_hist[062] + ff7_rsp_hist[072];
		ff7_diag_printf("RSPHIST total=%u cop2=%u lwc2/swc2=%u scalar=%u", tot, v, ls, tot - v - ls);
		if (hn++ == 2) {
			char b[190]; int k, o = 0;
			for (k = 0; k < 64; k++) if (ff7_rsp_vhist[k] > tot / 200) o += snprintf(b + o, sizeof b - o, "v%02o=%u ", k, ff7_rsp_vhist[k]);
			ff7_diag_printf("VOPS %s", b); o = 0;
			for (k = 0; k < 32; k++) if (ff7_rsp_lshist[0][k] + ff7_rsp_lshist[1][k] > tot / 200) o += snprintf(b + o, sizeof b - o, "ls%02o=%u/%u ", k, ff7_rsp_lshist[0][k], ff7_rsp_lshist[1][k]);
			ff7_diag_printf("LSOPS %s", b); o = 0;
			for (k = 0; k < 64; k++) if (ff7_rsp_hist[k] > tot / 100) o += snprintf(b + o, sizeof b - o, "op%02o=%u ", k, ff7_rsp_hist[k]);
			ff7_diag_printf("OPS %s", b);
		}
	}
#endif
	for (i = 0; i < FF7P_N; i++) { last[i] = ff7_prof[i]; lastc[i] = ff7_prof_cnt[i]; }
	last_tb = now;
}

static unsigned int hash32(const void* p, unsigned int n)
{
	const unsigned char* b = p; unsigned int h = 2166136261u;
	while (n--) { h ^= *b++; h *= 16777619u; }
	return h;
}

void ff7_diag_rom_boot(void)
{
	unsigned long* d = (unsigned long*)SP_DMEM;
	ff7_diag_printf("ROM name='%.20s' size=0x%x (%d MB) country=%02x crc=%08x/%08x",
		(char*)ROM_HEADER.Name, rom_length, rom_length >> 20,
		(unsigned)(ROM_HEADER.Country_code & 0xFF), (unsigned)ROM_HEADER.CRC1, (unsigned)ROM_HEADER.CRC2);
	ff7_diag_printf("ROM header: clock=%08x entryPC(header)=%08x release=%08x",
		(unsigned)ROM_HEADER.ClockRate, (unsigned)ROM_HEADER.PC, (unsigned)ROM_HEADER.Release);
	ff7_diag_printf("boot: IPL3 hash(dmem 0x40..0x1000)=%08x cic_chip=%d start pc=%08x (IPL3 runs from ROM header)",
		hash32((unsigned char*)d + 0x40, 0xFC0), r4300.cic_chip, (unsigned)r4300.pc);
	ff7_diag_printf("cfg: core=%lu (0=cached-interp 1=dynarec 2=pure-interp) cpuFB=%d RDRAM backing=0x%x (%s)",
		dynacore, renderCpuFramebuffer, (unsigned)sizeof(rdram),
#ifdef USE_EXPANSION
		"Expansion Pak 8MB"
#else
		"4MB only"
#endif
	);
}

void ff7_diag_pi_dma(unsigned long cart, unsigned long dram, unsigned long len, unsigned long done)
{
	static unsigned int n, big;
	unsigned long off = (cart - 0x10000000) & 0x3FFFFFE;
	int flag = off >= 0x1000000 || dram >= 0x400000 || done != len;
	if (off >= 0x1000000) big++;
	if (ff7_diag_gate(n++, 64, 512) || (flag && ff7_diag_gate(big, 32, 256)))
		ff7_diag_printf("PI DMA cart=%08lx (rom+0x%lx%s) -> rdram=%08lx len=0x%lx copied=0x%lx%s%s",
			cart, off, off >= 0x4000000 ? " >=64MB" : (off >= 0x1000000 ? " >=16MB" : ""),
			dram, len, done, dram >= 0x400000 ? " [Expansion half]" : "",
			done != len ? " [CLAMPED]" : "");
}

void ff7_diag_pi_bg(unsigned long cart, unsigned long dram, unsigned long len)
{
	static unsigned int n;
	if (dram + len > 0x55d000 && dram < 0x5a0000 && n++ < 200)
		ff7_diag_printf("BGDMA PI rom+0x%lx -> rdram=%06lx len=0x%lx", (cart - 0x10000000) & 0x3FFFFFE, dram, len);
}

/* FNV-1a of the bytes a cart DMA left in RDRAM: compare against the same slice of the ROM file on the host. */
void ff7_diag_pi_crc(unsigned long cart, const unsigned char* data, unsigned long len)
{
	static unsigned int n;
	unsigned int h = 2166136261u; unsigned long k;
	unsigned long off = (cart - 0x10000000) & 0x3FFFFFE;
	if (n >= 4000) return;
	n++;
	for (k = 0; k < len; k++) { h ^= data[k]; h *= 16777619u; }
	ff7_diag_printf("PICRC off=%lx len=%lx fnv=%08x", off, len, h);
}

void ff7_diag_vi_write(unsigned int reg_off, unsigned long val)
{
	static unsigned int n;
	static const char* names[] = { "STATUS","ORIGIN","WIDTH","V_INTR","CURRENT","BURST","V_SYNC","H_SYNC",
	                               "LEAP","H_START","V_START","V_BURST","X_SCALE","Y_SCALE" };
	unsigned int i = reg_off >> 2;
	if (ff7_diag_gate(n++, 96, 256))
		ff7_diag_printf("VI_%s <= %08lx%s", i < 14 ? names[i] : "?", val,
			(i == 1 && (val & 0xFFFFFF) >= 0x400000) ? " [origin in Expansion half]" : "");
}

void ff7_diag_sp_status(unsigned long w)
{
	static unsigned int n;
	if (ff7_diag_gate(n++, 48, 1024) || (w & 3) == 2)
		ff7_diag_printf("SP_STATUS write=%08lx (status=%08lx pc=%08lx) cpu pc=%08lx ra=%08lx", w,
			sp_register.sp_status_reg, rsp_register.rsp_pc,
			(unsigned long)r4300.pc, (unsigned long)r4300.gpr[31]);
}

void ff7_diag_sp_dma(int to_rsp, unsigned long mem, unsigned long dram, unsigned long len, unsigned long cnt)
{
	static unsigned int n, ni, nb;
	if (!to_rsp && dram >= 0x55d000 && dram < 0x5a0000 && nb++ < 200)
		ff7_diag_printf("BGCHUNK SP DMA RSP->RDRAM %s%04lx -> rdram=%06lx len=0x%lx x%lu", (mem & 0x1000) ? "IMEM+" : "DMEM+", mem & 0xFFF, dram, len, cnt);
	if (ff7_diag_gate(n++, 48, 1024) || ((mem & 0x1000) && ni++ < 300))
		ff7_diag_printf("SP DMA %s %s%04lx <-> rdram=%06lx len=0x%lx x%lu", to_rsp ? "RDRAM->RSP" : "RSP->RDRAM",
			(mem & 0x1000) ? "IMEM+" : "DMEM+", mem & 0xFFF, dram, len, cnt);
}

void ff7_diag_rsp_dispatch(int mode)
{
	static unsigned int n[3];
	unsigned int k = mode == 1 ? 0 : mode == 2 ? 1 : 2;
	if (ff7_diag_gate(n[k]++, 32, 512))
		ff7_diag_printf("RSP dispatch: %s (DMEM[FC0]=%d) rsp_pc=%03lx",
			mode == 1 ? "OSTask GFX" : mode == 2 ? "OSTask AUDIO" : "NON-TASK (rspq/custom ucode)",
			mode, rsp_register.rsp_pc & 0xFFF);
}

void ff7_diag_rsp_ucode(unsigned long uc_start, unsigned long uc_dstart, unsigned long uc_dsize,
                        int is_task, const void* dmem, const void* imem, int known)
{
	ff7_diag_printf("RSP ucode: start=%08lx data=%08lx dsize=%lx is_task=%d DMEM hash=%08x IMEM hash=%08x %s",
		uc_start, uc_dstart, uc_dsize, is_task, hash32(dmem, 0x1000), hash32(imem, 0x1000),
		known ? "known" : "UNKNOWN ucode");
}

void ff7_diag_rsp_interp(unsigned int n, unsigned int pc, unsigned int op, unsigned int vskip, unsigned int status)
{
	static unsigned int k;
	if (ff7_diag_gate(k++, 64, 512))
		ff7_diag_printf("RSP interp: ran %u instr, stop pc=%03x last_op=%08x vec_skipped=%u SP_STATUS=%08x MI_intr=%x MI_mask=%x",
			n, pc, op, vskip, status, (unsigned)MI_register.mi_intr_reg, (unsigned)MI_register.mi_intr_mask_reg);
}

void ff7_diag_rsp_dmem_strings(const unsigned char *d)
{
	static int once;
	char b[96]; int i = 0, j, len;
	if (once++ > 3) return;
	while (i < 0x1000) {
		for (j = i; j < 0x1000 && d[j] >= 32 && d[j] < 127; j++) ;
		len = j - i;
		if (len >= 6) {
			if (len > 90) len = 90;
			for (int k = 0; k < len; k++) b[k] = d[i + k];
			b[len] = 0;
			ff7_diag_printf("RSP DMEM str @%03x: %s", i, b);
		}
		i = j + 1;
	}
}

void ff7_diag_rsp_trace(unsigned int kick, unsigned int i, unsigned int pc, unsigned int op, unsigned int rt)
{
		if (kick == 7 && pc == 0xbc)
		ff7_diag_printf("RT k%u %03x: %08x rt=%x", kick, pc, op, rt);
}

void ff7_diag_dp(unsigned long start, unsigned long end)
{
	static unsigned int n;
	if (ff7_diag_gate(n++, 48, 512))
		ff7_diag_printf("DP list start=%08lx end=%08lx (%ld bytes)", start, end, (long)(end - start));
}

void ff7_diag_unimpl(const char* what, unsigned long pc, unsigned long op)
{
	static unsigned int n;
	if (ff7_diag_gate(n++, 32, 4096))
		ff7_diag_printf("UNIMPLEMENTED %s at pc=%08lx op=%08lx", what, pc, op);
}

void ff7_diag_cop0(const char* what, unsigned long pc)
{
	static unsigned int n_tlb, n_cache, n_other;
	unsigned int* c = !strncmp(what, "TLB", 3) ? &n_tlb : !strcmp(what, "CACHE") ? &n_cache : &n_other;
	if (ff7_diag_gate((*c)++, 8, 4096))
		ff7_diag_printf("COP0/%s #%u at pc=%08lx", what, *c, pc);
}

void ff7_diag_exception(unsigned long cause, unsigned long pc)
{
	static unsigned int n;
	if (ff7_diag_gate(n++, 24, 1024))
		ff7_diag_printf("EXCEPTION cause=%02lx epc/pc=%08lx badvaddr=%08lx", (cause >> 2) & 0x1F, pc,
			(unsigned long)r4300.reg_cop0[8]);
	if (((cause >> 2) & 0x1F) == 11) {
		static unsigned int nc;
		if (nc++ < 4)
			ff7_diag_printf("CPU-UNUSABLE epc=%08lx op=%08lx Status=%08lx Cause=%08lx",
				pc, ((unsigned long*)rdram)[(pc & 0x7FFFFC) >> 2],
				(unsigned long)r4300.reg_cop0[12], (unsigned long)cause);
	}
	if (((cause >> 2) & 0x1F) == 8) {
		/* SYSCALL: libdragon __inspector_assertion(a0=file, a1=line, a2=func/msg) */
		char buf[3][64];
		int i, k;
		for (k = 0; k < 3; k++) {
			unsigned long a = (unsigned long)r4300.gpr[4 + k] & 0x7FFFFF;
			if (((unsigned long)r4300.gpr[4 + k] & 0xE0000000) != 0x80000000) a = 0xFFFFFF;
			for (i = 0; i < 63 && a + i < 0x800000; i++) {
				char ch = ((char*)rdram)[(a + i) ^ 0 ];
				buf[k][i] = (ch >= 32 && ch < 127) ? ch : 0;
				if (!buf[k][i]) break;
			}
			buf[k][i] = 0;
		}
		ff7_diag_printf("SYSCALL dmem[0..2]=%08lx %08lx %08lx rdram[318]=%08lx", SP_DMEM[0], SP_DMEM[1], SP_DMEM[2], ((unsigned long*)rdram)[0x318/4]);
		{
			unsigned long gp = (unsigned long)r4300.gpr[28] & 0x7FFFFF;
			unsigned long* r = (unsigned long*)rdram;
			ff7_diag_printf("SYSCALL gp=%08lx memsz=%08lx top=%08lx end=%08lx cur=%08lx sz=%08lx", (unsigned long)r4300.gpr[28],
				r[(gp - 32428) / 4], r[(gp - 31900) / 4], r[(gp - 31904) / 4], r[(gp - 31896) / 4], r[(gp - 31892) / 4]);
		}
		ff7_diag_printf("SYSCALL a0=%08lx '%s' a1=%08lx '%s' a2=%08lx '%s' ra=%08lx", (unsigned long)r4300.gpr[4], buf[0],
			(unsigned long)r4300.gpr[5], buf[1], (unsigned long)r4300.gpr[6], buf[2], (unsigned long)r4300.gpr[31]);
	}
}

/* Called from VI_INT. Samples PC, detects a stuck PC, and looks for any use of the upper 4MB. */
void ff7_diag_vi_sample(void)
{
	static unsigned int vi, same, last_ok;
	static unsigned long last_pc;
	unsigned long pc = r4300.pc;
	vi++;
	if (vi % 60 != 1 && vi > 6) return;
	if (pc == last_pc) same++; else same = 0;
	last_pc = pc;
	unsigned long* r = (unsigned long*)rdram;
	unsigned int hi = 0, i;
	for (i = 0x400000/4; i < 0x800000/4; i += 61) hi |= (r[i] != 0);
	ff7_diag_printf("VI#%u pc=%08lx last_pc=%08lx count=%lu%s osMemSize@318=%08lx upper4MB_nonzero=%d MI_intr=%02lx ra=%08lx s0=%08lx",
		vi, pc, (unsigned long)r4300.last_pc, (unsigned long)r4300.reg_cop0[9],
		same >= 2 ? " [STUCK: PC unchanged]" : "", r[0x318/4], hi, MI_register.mi_intr_reg, (unsigned long)r4300.gpr[31], (unsigned long)r4300.gpr[29]);
	if (vi == 181 || vi == 61) {
		unsigned long o = ((unsigned long)vi_register.vi_origin) & 0x7FFFFF; unsigned long* q = (unsigned long*)rdram + (o >> 2); unsigned int h = 2166136261u, nz = 0, k;
		for (k = 0; k < 640*240/2; k++) { h ^= q[k]; h *= 16777619u; nz += (q[k] != 0); }
		ff7_diag_printf("FB origin=%06lx hash=%08x nonzero=%u first: %08lx %08lx %08lx %08lx @+0x4000: %08lx %08lx", o, h, nz, q[0], q[1], q[2], q[3], q[0x1000], q[0x1001]);
	}
	if (same == 2) {
		unsigned long a = (pc & 0x7FFFFC) - 0x30, k;
		ff7_diag_printf("STUCK Status=%08lx Cause=%08lx EPC=%08lx Compare=%08lx", (unsigned long)r4300.reg_cop0[12], (unsigned long)r4300.reg_cop0[13], (unsigned long)r4300.reg_cop0[14], (unsigned long)r4300.reg_cop0[11]);
		{ unsigned long e = ((unsigned long)r4300.reg_cop0[14] & 0x7FFFFC) - 0x20; for (k = 0; k < 12; k += 4) { unsigned long* q = (unsigned long*)rdram + ((e + k*4) >> 2); ff7_diag_printf("EPCCODE %06lx: %08lx %08lx %08lx %08lx", e + k*4, q[0], q[1], q[2], q[3]); } }
		for (k = 0; k < 24; k += 4) { unsigned long* q = (unsigned long*)rdram + ((a + k*4) >> 2); ff7_diag_printf("STUCKCODE %06lx: %08lx %08lx %08lx %08lx", a + k*4, q[0], q[1], q[2], q[3]); }
	}
	(void)last_ok;
}
void ff7_diag_status_write(unsigned long old, unsigned long nw, unsigned long pc)
{
	static unsigned int n;
	if ((old & 0x20000000) && !(nw & 0x20000000) && n++ < 6)
		{
		unsigned long *m = (unsigned long*)rdram; unsigned long b = (pc & 0x7FFFFC) >> 2;
		ff7_diag_printf("STATUS CU1 cleared pc=%08lx old=%08lx new=%08lx ops[-3..0]=%08lx %08lx %08lx %08lx", pc, old, nw & 0xFFFFFFFF, m[b-3], m[b-2], m[b-1], m[b]);
	}
}
#endif

#ifdef FF7_DIAG
/* Linked with -Wl,--wrap=exit,--wrap=_exit,--wrap=abort,--wrap=SYS_ResetSystem so a silent guest exit names its caller. */
extern void __real_exit(int) __attribute__((noreturn));
extern void __real__exit(int) __attribute__((noreturn));
extern void __real_abort(void) __attribute__((noreturn));
extern void __real_SYS_ResetSystem(int, unsigned int, int);
void __wrap_exit(int c) { ff7_diag_printf("EXIT exit(%d) caller=%p", c, __builtin_return_address(0)); __real_exit(c); }
void __wrap__exit(int c) { ff7_diag_printf("EXIT _exit(%d) caller=%p", c, __builtin_return_address(0)); __real__exit(c); }
extern void __real___assert_func(const char*, int, const char*, const char*) __attribute__((noreturn));
void __wrap___assert_func(const char*f,int l,const char*fn,const char*e){ ff7_diag_printf("ASSERT %s:%d %s: %s caller=%p", f,l,fn?fn:"",e,__builtin_return_address(0)); __real___assert_func(f,l,fn,e); }
void __wrap_abort(void) { ff7_diag_printf("EXIT abort() caller=%p", __builtin_return_address(0)); __real_abort(); }
void __wrap_SYS_ResetSystem(int a, unsigned int b, int c) { ff7_diag_printf("EXIT SYS_ResetSystem(%d,%u,%d) caller=%p", a, b, c, __builtin_return_address(0)); __real_SYS_ResetSystem(a, b, c); }
#endif

#ifdef FF7_DIAG
__attribute__((noinline)) void ff7_u32_bad(unsigned address) { unsigned long *sp; ff7_diag_printf("u32 misaligned address=%08x caller=%p", address, __builtin_return_address(0));
	__asm__ volatile("mr %0,1" : "=r"(sp)); for (int i = 0; i < 8 && sp; i++) { unsigned long *b = (unsigned long*)sp[0]; if (!b) break; ff7_diag_printf("  frame%d lr=%08lx", i, b[1]); sp = b; } }
#else
void ff7_u32_bad(unsigned address) { (void)address; }
#endif

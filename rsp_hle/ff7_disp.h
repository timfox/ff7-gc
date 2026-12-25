/* Native rspq command dispatch (libdragon RSPQ_Loop, IMEM 0x040..0x0c0).
 * Session-31 PC histogram: after the strip loop hook, 0x040-0x0bf holds ~32% of the remaining interpreted RSP instructions. Every step below is the
 * real instruction executed through the same cxd4 primitive with the real word (incl. the two VU ops and the LPV load), branch conditions are read
 * before the delay slot runs, and the delay slots run natively, so architectural state matches the interpreter. The hook returns the next PC for
 * the interpreter (command handler, 0x114, 0xc4, 0x270 or 0x1c). IMEM signature checked per ucode load; -DFF7_NODISP disables. Included after ff7_strip.h. */
#define FF7_DISP_BASE 0x040
#define FF7_DISP_END 0x0c4
unsigned int ff7_disp_stat[3]; /* 0 calls 1 handler jumps 2 sig miss */
static unsigned int disp_sig_gen = 0xFFFFFFFFu; static int disp_sig_ok;
static int disp_check_sig(void)
{
    if (disp_sig_gen != ff7_imem_gen) {
        static const u32 want[] = {
            0x8f8400a0, 0x24080800, 0x314a0c00, 0x11480031, 0x00047f02, 0x00046dc2, 0x31ad01fe, 0x11e00008,
            0x95ae01e2, 0x94090202, 0x91ec0048, 0x94080200, 0xc81f3000, 0x15890013, 0x01a86822, 0x95ae0214,
            0x8f8500a4, 0x4bffff84, 0x24090100, 0x11c00078, 0x3c01ff02, 0x000e7a02, 0x4a00002c, 0x31ef00fc,
            0x038f4021, 0x0109082a, 0x1020ffdc, 0x8f8600a8, 0x8f8700ac, 0x038fe020, 0x000e7080, 0x01c00008,
            0x241f103c };
        unsigned int a, k = 0; int ok = 1;
        for (a = FF7_DISP_BASE; a < FF7_DISP_END; a += 4, k++) if (*(u32 *)(IMEM + a) != want[k]) ok = 0;
        disp_sig_ok = ok; disp_sig_gen = ff7_imem_gen;
    }
    return disp_sig_ok;
}
int ff7_disp_hook(u32 *pc)
{
    if (tri_nested || vtx_nested) return 0;
    ff7_disp_stat[0]++;
    if (!disp_check_sig()) { ff7_disp_stat[2]++; return 0; }
    LW(0x8f8400a0); ADDIU(0x24080800); ANDI(0x314a0c00);
    if (SR[10] == SR[8]) {                            /* beq t2,t0,0x114 ; delay: srl t7,a0,28 */
        SPECIAL(0x00047f02, 0x50); *pc = 0x114; return 1;
    }
    SPECIAL(0x00047f02, 0x50); SPECIAL(0x00046dc2, 0x54); ANDI(0x31ad01fe);
    if (SR[15] == 0) {                                /* beqz t7,0x80 ; delay: lhu t6,482(t5) */
        LHU(0x95ae01e2);
    } else {
        LHU(0x95ae01e2);
        LHU(0x94090202); LBU(0x91ec0048); LHU(0x94080200); MWC2_load(0xc81f3000);
        if (SR[12] != SR[9]) {                        /* bne t4,t1,0xc4 ; delay: sub t5,t5,t0 */
            SPECIAL(0x01a86822, 0x78); *pc = 0xc4; return 1;
        }
        SPECIAL(0x01a86822, 0x78); LHU(0x95ae0214);
    }
    LW(0x8f8500a4); COP2(0x4bffff84); ADDIU(0x24090100);
    if (SR[14] == 0) {                                /* beqz t6,0x270 ; delay: lui at,0xff02 */
        LUI(0x3c01ff02); *pc = 0x270; return 1;
    }
    LUI(0x3c01ff02); SPECIAL(0x000e7a02, 0x94); COP2(0x4a00002c); ANDI(0x31ef00fc);
    SPECIAL(0x038f4021, 0xa0); SPECIAL(0x0109082a, 0xa4);
    if (SR[1] == 0) {                                 /* beqz at,0x1c ; delay: lw a2,168(gp) */
        LW(0x8f8600a8); *pc = 0x1c; return 1;
    }
    LW(0x8f8600a8); LW(0x8f8700ac); SPECIAL(0x038fe020, 0xb4); SPECIAL(0x000e7080, 0xb8);
    *pc = SR[14] & 0xFFC;                             /* jr t6 ; delay: li ra,0x103c */
    ADDIU(0x241f103c);
    ff7_disp_stat[1]++;
    return 1;
}

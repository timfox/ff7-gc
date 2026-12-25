/* Native tiny3d T3DCmd_TriDraw strip index loop (IMEM 0xef8..0xf1c, STRIP_LOOP_NEXT).
 * Without it every triangle costs ~10 interpreted RSP instructions before it reaches the native triangle hook (session 30 PC histogram:
 * 39% of interpreted instructions). Each step below is the real instruction, executed through the same cxd4 primitive with the real word,
 * so register effects are identical to the interpreter. The routine returns to the interpreter at 0x280 (triangle send, ra=0x1ef8) or 0xf1c
 * (strip end); the strip start 0xee4..0xef4 stays interpreted. Included at the end of cxd4_core.c after ff7_vtx.h. */
#define FF7_STRIP_BASE 0xee4
#define FF7_STRIP_END 0xf24
unsigned int ff7_strip_stat[4]; /* 0 calls 1 triangles dispatched 2 strip ends 3 sig miss */
static unsigned int strip_sig_gen = 0xFFFFFFFFu; static int strip_sig_ok;
static int strip_check_sig(void)
{
    if (strip_sig_gen != ff7_imem_gen) {
        static const u32 want[] = { 0x40033000, 0x1460fffe, 0x00000000, 0x90020418, 0x26940002, 0x12920008, 0x38420001, 0x86850004,
                                    0x96840002, 0x96860000, 0x04a0fff8, 0x26940002, 0x090004a0, 0x341f1ef8, 0x0641fc47, 0x341f103c };
        unsigned int a, k = 0; int ok = 1;
        for (a = FF7_STRIP_BASE; a < FF7_STRIP_END; a += 4, k++) if (*(u32 *)(IMEM + a) != want[k]) ok = 0;
        strip_sig_ok = ok; strip_sig_gen = ff7_imem_gen;
    }
    return strip_sig_ok;
}
int ff7_strip_hook(u32 *pc)
{
    if (tri_nested || vtx_nested) return 0;
    ff7_strip_stat[0]++;
    if (!strip_check_sig()) { ff7_strip_stat[3]++; return 0; }
    for (;;) {
        /* STRIP_LOOP_NEXT (0xef8): beq s4,s2,END ; xori v0,v0,1 (delay slot always executes) */
        XORI(0x38420001);
        if (SR[20] == SR[18]) { ff7_strip_stat[2]++; *pc = 0xf1c; return 1; }
        LH(0x86850004); LHU(0x96840002); LHU(0x96860000);
        ADDIU(0x26940002);                       /* delay slot of bltz, executes either way */
        if ((s32)SR[5] < 0) {                    /* STRIP_LOOP_NEW (0xef0): restart the strip */
            LBU(0x90020418); ADDIU(0x26940002);
            continue;
        }
        ORI(0x341f1ef8);                         /* delay slot of j RDPQ_Triangle_Send_Async */
        ff7_strip_stat[1]++;
        *pc = 0x280; return 1;
    }
}

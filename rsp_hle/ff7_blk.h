/* Native straight-line blocks of tiny3d T3DCmd_VertLoad (IMEM 0x730-0x747 and 0x750-0x7df, plus the 0xbb4 matrix LDV block and the 0x6f0/0x70c DMA-setup blocks): matrix/vector register loads, ~21% of the
 * interpreted RSP instructions after the session-32 hooks. Each word is the real instruction executed through the cxd4 primitive
 * (generated into ff7_blk_gen.h), no branches inside; the hook exits at the jal (0x748) / beqz (0x7e0) so the interpreter continues there.
 * IMEM signature checked per ucode load; -DFF7_NOBLK disables. */
#include "ff7_blk_gen.h"
unsigned int ff7_blk_stat[3]; /* 0 calls 1 done 2 sig miss */
static unsigned int blk_sig_gen = 0xFFFFFFFFu; static int blk_sig_ok;
int ff7_blk_hook(u32 *pc)
{
    unsigned int k, a = *pc;
    if (tri_nested || vtx_nested) return 0;
    ff7_blk_stat[0]++;
    if (blk_sig_gen != ff7_imem_gen) {
        int ok = 1;
        for (k = 0; k < FF7_BLK_N; k++) if (*(u32 *)(IMEM + ff7_blk_want[k][0]) != ff7_blk_want[k][1]) ok = 0;
        blk_sig_ok = ok; blk_sig_gen = ff7_imem_gen;
    }
    if (!blk_sig_ok) { ff7_blk_stat[2]++; return 0; }
    if (a == 0x730) { ff7_blk0(); *pc = 0x748; }
    else if (a == 0x750) { ff7_blk1(); *pc = 0x7e0; }
    else if (a == 0xbb4) { ff7_blk2(); ff7_blk3(); *pc = SR[31] & 0xFFC; }      /* matrix LDVs, then jr ra with the LDV in its delay slot */
    else if (a == 0x6f0) { ff7_blk4(); ff7_blk5(); *pc = 0x208; }               /* VertLoad DMA setup, j DMAExec (delay slot ADDIU) */
    else { ff7_blk6(); SR[31] = 0x730; ff7_blk7(); *pc = 0x208; }               /* 0x70c: ..., jal DMAExec (delay slot ADDU) */
    ff7_blk_stat[1]++;
    return 1;
}

/* Native rspq DMAExec (libdragon rsp_queue DMA helper, IMEM 0x208..0x25c).
 * Session-32 PC histogram: 0x200-0x25f held ~17% of the remaining interpreted RSP instructions (every DMAIn/DMAOut call: ~21 instructions of
 * COP0 setup plus the busy-wait). Each step below is the real instruction executed through the same cxd4 primitive with the real word
 * (COP0 reads/writes run SP_CP0_MF/MT, so the DMA happens at the same point), branch conditions are read before the delay slots run, and the
 * delay slots run natively. If DMA_FULL is set on entry, or the busy mask is still set after the first poll, the state is handed back exactly as
 * the interpreter would have it. Returns to the caller (jr ra). IMEM signature checked per ucode load; -DFF7_NODMA disables. */
#define FF7_DMA_BASE 0x208
#define FF7_DMA_END 0x260
unsigned int ff7_dma_stat[3]; /* 0 calls 1 completed 2 sig miss */
static unsigned int dma_sig_gen = 0xFFFFFFFFu; static int dma_sig_ok;
static int dma_check_sig(void)
{
    if (dma_sig_gen != ff7_imem_gen) {
        static const u32 want[] = { 0x40012800, 0x1420fffe, 0x31010fff, 0x01210822, 0x2021ffff, 0x00010d00, 0x00280825, 0x40900800,
                                    0x05410003, 0x40940000, 0x10000002, 0x40811800, 0x40811000, 0x32010007, 0x0281a020, 0x314a000f,
                                    0x40012000, 0x002a0824, 0x1420fffe, 0x40012000, 0x03e00008, 0x00000000 };
        unsigned int a, k = 0; int ok = 1;
        for (a = FF7_DMA_BASE; a < FF7_DMA_END; a += 4, k++) if (*(u32 *)(IMEM + a) != want[k]) ok = 0;
        dma_sig_ok = ok; dma_sig_gen = ff7_imem_gen;
    }
    return dma_sig_ok;
}
int ff7_dma_hook(u32 *pc)
{
    if (tri_nested || vtx_nested) return 0;
    ff7_dma_stat[0]++;
    if (!dma_check_sig()) { ff7_dma_stat[2]++; return 0; }
    if (*CR[5] != 0) return 0;                        /* DMA_FULL set: let the interpreter spin/yield */
    COP0(0x40012800);                                 /* mfc0 at,$5 (reads 0) */
    ANDI(0x31010fff);                                 /* bnez not taken; delay: andi at,t0,0xfff */
    SPECIAL(0x01210822, 0x214);                       /* sub at,t1,at */
    ADDIU(0x2021ffff);                                /* addi at,at,-1 */
    SPECIAL(0x00010d00, 0x21c);                       /* sll at,at,20 */
    SPECIAL(0x00280825, 0x220);                       /* or at,at,t0 */
    COP0(0x40900800);                                 /* mtc0 s0,c0_random */
    if ((int)SR[10] >= 0) {                           /* bgez t2,DMAIn1 ; delay: mtc0 s4,c0_index */
        COP0(0x40940000); COP0(0x40811000);
    } else {                                          /* b DMAInEnd ; delay: mtc0 at,$3 */
        COP0(0x40940000); COP0(0x40811800);
    }
    ANDI(0x32010007);                                 /* andi at,s0,7 */
    SPECIAL(0x0281a020, 0x240);                       /* add s4,s4,at */
    ANDI(0x314a000f);                                 /* andi t2,t2,0xf */
    COP0(0x40012000);                                 /* DMAWaitLoop: mfc0 at,c0_context */
    SPECIAL(0x002a0824, 0x24c);                       /* and at,at,t2 */
    if (SR[1] != 0) { COP0(0x40012000); *pc = 0x24c; return 1; } /* bnez taken; delay mfc0; loop in the interpreter */
    COP0(0x40012000);                                 /* delay slot of the not-taken bnez */
    *pc = SR[31] & 0xFFC;                             /* jr ra ; delay: nop */
    ff7_dma_stat[1]++;
    return 1;
}

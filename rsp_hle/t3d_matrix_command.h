/* Synchronous Tiny3D matrix transfer. All three callers request one
 * aligned 64-byte DMEM row. Preserve the length register's skip bits
 * and the two SP_STATUS reads, including the branch delay slot. */
static inline void t3d_matrix_dma(u32 address, u32 write)
{
    SR[16] = address;
    SR[8] = 63;
    SR[10] = 12;
    SR[1] = (((u32)SR[9] - 64u) << 20) | 63;
    MT_DMA_DRAM(16);
    MT_DMA_CACHE(20);
    if (write) MT_DMA_WRITE_LENGTH(1);
    else MT_DMA_READ_LENGTH(1);
    SP_CP0_MF(1, 4);
    SP_CP0_MF(1, 4);
}

/* Load the model matrix, optionally compose it with its parent, save
 * the result, normalize the three basis vectors and apply projection.
 * Both known layouts use the same DMEM buffers. Validate the complete
 * command and all its callees before the first observable write. */
static int t3d_matrix_command(u32 pc)
{
    u32 delta = pc - T3D_MTX_A, src = SR[5] & 0xffffff, dst = SR[21];
    /* The stack pointer can be a cached or uncached CPU address.
     * Only DMA masks it to 24 bits. Keep the full register value. */
    u32 physical = dst & 0xffffff;
    if (SR[0] || SR[20] != 0x2b0 || ((src | dst) & 7) ||
        src + 63 > su_max_address || physical > su_max_address - 63 ||
        (SR[23] && physical < 64) || *CR[5] || *CR[6] || (*CR[4] & 13))
        return 0;
#ifdef WAIT_FOR_CPU_HOST
    if (MFC0_count[1] + 6 >= MF_SP_STATUS_TIMEOUT) return 0;
#endif
    if (t3d_ehash(pc, pc + 0x78) != (delta ? 0xd59b7fa3u : 0x9fe1d5ffu) ||
        t3d_ehash(0x208, 0x260) != 0x035f0513u ||
        t3d_ehash(T3D_MUL_A + delta, T3D_NORMAL_A + delta + 0x64) != 0xd059ccbcu)
        return 0;

    SR[31] = 0xd70 + delta;
    t3d_matrix_dma(src, 0);
    SR[9] = 0x2f0;
    if (SR[23]) {
        SR[31] = 0xd8c + delta;
        SR[20] = 0xf00;
        t3d_matrix_dma(dst - 64, 0);
        SR[19] = 0xf00;
        SR[18] = SR[20] = 0x2b0;
        t3d_matrix_product_rows();
    }
    SR[31] = 0xdac + delta;
    t3d_matrix_dma(dst, 1);
    SR[18] = 0x270;
    t3d_matrix_normal_row();
    SR[19] = 0x230;
    t3d_matrix_normal_row();
    t3d_matrix_normal_row();
    SR[31] = 0x103c;
    SR[20] = 0x2b0;
    t3d_matrix_product_rows();
    return 1;
}

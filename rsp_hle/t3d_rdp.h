/* Tiny3D's RDP overlay appends a short or long command to the pending
 * list, then transfers the list to RDRAM. Leave buffer swaps, odd
 * transfers and waits to the original code. Stop before publishing the
 * new end so the regular DPC handler invokes the renderer exactly once. */
static int t3d_rdp_emit(u32 pc)
{
    u32 append = pc == T3D_RDP_SHORT ? 8 : pc == T3D_RDP_LONG ? 16 : 0;
    u32 begin = 0x450, end, size, addr, limit;
    if (pc == T3D_RDP_FLUSH) {
        begin = SR[20] & 0xfff;
        end = SR[19] & 0xfff;
    } else {
        end = *(const u32 *)(DMEM + 0x3f0);
        if (end < begin || end > 4096 - append) return 0;
        end += append;
    }
    addr = *(const u32 *)(DMEM + 0x1d0) & 0xffffff;
    limit = *(const u32 *)(DMEM + 0x1d4);
    size = end - begin;
    if (SR[0] || *CR[5] || *CR[6] || (*CR[4] & 13) ||
        ((addr | begin | end) & 7) || !size || size > 4096 ||
        end >= 4096 || addr + size > su_max_address + 1 ||
        (s32)(limit - size) < (s32)addr)
        return 0;
#ifdef WAIT_FOR_CPU_HOST
    if (MFC0_count[1] + 2 >= MF_SP_STATUS_TIMEOUT) return 0;
#endif
    if (pc != T3D_RDP_FLUSH) {
        if (append) memcpy(DMEM + end - append, SR + 4, append);
        *(u32 *)(DMEM + 0x3f0) = begin;
        SR[31] = 0x103c;
    }
    SR[19] = end;
    SR[20] = begin;
    SR[15] = size;
    SR[29] = SR[31];
    SR[16] = addr;
    SR[6] = limit - size;
    SR[13] = 0x11d0;
    SR[8] = size - 1;
    SR[4] = addr + size;
    SR[31] = 0x7dc;
    SR[10] = 12;
    SR[1] = (((u32)SR[9] - size) << 20) | (size - 1);
    MT_DMA_DRAM(16);
    MT_DMA_CACHE(20);
    MT_DMA_WRITE_LENGTH(1);
    SP_CP0_MF(1, 4);
    SP_CP0_MF(1, 4);
    SR[31] = SR[29];
    return 1;
}

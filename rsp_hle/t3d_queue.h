/* The resident Tiny3D and RDP overlays share this command prologue.
 * A high-priority request, a change of overlay or a queue refill must
 * run the original path. Validate these before the SP status read. */
static int t3d_graphics_command(u32 *next)
{
    u32 offset = SR[28], cmd, id, overlay, entry, index, length, i;
    const u32 *args;
    /* A relocated triangle or vertex routine owns its entry flag,
     * even when it declines the current call. */
    if (t3d_hook_tri == T3D_QUEUE || t3d_hook_vtx == T3D_QUEUE) return 0;
    if (SR[0] || offset >= 256 || (offset & 3) || (*CR[4] & 0xc00) == 0x800)
        return 0;
#ifdef WAIT_FOR_CPU_HOST
    if (MFC0_count[10] + 1 >= MF_SP_STATUS_TIMEOUT) return 0;
#endif
    args = (const u32 *)(DMEM + 0xa0 + offset);
    cmd = args[0];
    id = cmd >> 28;
    if (!id) {
        /* Internal commands use the resident table, bypass LPV and
         * preserve the overlay register and the previous vector 31. */
        index = (cmd >> 23) & 0x1e;
        entry = *(const u16 *)(DMEM + 0x1e2 + index);
        overlay = SR[12];
        if (((entry << 2) & 0xffc) < 0xc4 ||
            ((entry << 2) & 0xffc) >= 0x278) return 0;
    } else {
        overlay = DMEM[0x48 + id];
        if (overlay != *(const u16 *)(DMEM + 0x202)) return 0;
        index = ((cmd >> 23) & 0x1fe) - *(const u16 *)(DMEM + 0x200);
        /* RDP commands occupy four adjacent groups of 16 entries. */
        if (index > 0x7e || (index & 1)) return 0;
        entry = *(const u16 *)(DMEM + 0x214 + index);
        if (((entry << 2) & 0xffc) < 0x278) return 0;
    }
    length = (entry >> 8) & 0xfc;
    if (!length || offset + length >= 256)
        return 0;

    SP_CP0_MF(10, 4);
    SR[10] &= 0xc00;
    SR[4] = cmd;
    SR[5] = args[1];
    SR[6] = args[2];
    SR[7] = args[3];
    SR[1] = 1;
    SR[8] = SR[28] = offset + length;
    SR[9] = 256;
    SR[12] = overlay;
    SR[13] = index;
    SR[14] = entry << 2;
    SR[15] = length;
    SR[31] = 0x103c;

    /* LPV places each byte in the high half. VMUDL takes the high
     * product with lane 7, so the two shifts cancel. VXOR clears
     * vector zero and the low accumulator after VMUDL clears mid/high. */
    for (i = 0; i < 8; ++i) {
        if (id) {
            VR[31][i] = (i16)(DMEM[i] << 8);
            VR[30][i] = (i16)(DMEM[i] * DMEM[7]);
        } else {
            u32 rhs = (u16)VR[31][7];
            VR[30][i] = (i16)(((u16)VR[31][i] * rhs) >> 16);
        }
        VR[0][i] = 0;
        VACC_L[i] = VACC_M[i] = VACC_H[i] = 0;
    }
    *next = SR[14] & 0xffc;
    return 1;
}

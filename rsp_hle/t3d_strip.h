/* Tiny3D class 5 indexed strip, including restarts and the final branch.
 * The command has already completed the index DMA. Its two entry points
 * either reset the winding or advance after a triangle. A negative third
 * index starts a new strip. Preserve each scalar branch delay slot. */
static inline u32 t3d_strip_step(u32 pc, u32 delta)
{
    const u16 *index;
    if (pc == T3D_STRIP_RESET + delta) {
        SR[2] = DMEM[0x418];
        SR[20] += 2;
    }
    SR[2] ^= 1;
    if (SR[20] == SR[18]) {
        SR[31] = 0x103c;
        return (s32)SR[18] < 0 ? 0xe74 + delta : 0x3c;
    }
    index = (const u16 *)(DMEM + (SR[20] & 0xfff));
    SR[5] = (u32)(s32)(s16)index[2];
    SR[4] = index[1];
    SR[6] = index[0];
    SR[20] += 2;
    if ((s32)SR[5] < 0) return T3D_STRIP_RESET + delta;
    SR[31] = 0x1e48 + delta;
    return 0x280;
}

static int t3d_strip_hook(u32 pc, u32 *next)
{
    u32 delta = t3d_st.r[T3D_STRIP].base - 0xe0c;
    u32 start = SR[20] + (pc == T3D_STRIP_RESET + delta ? 2u : 0u);
    u32 span = SR[18] - start;
    const t3d_loc *s = &t3d_st.r[T3D_STRIP];
    if (tri_nested || SR[0] || t3d_hook_tri != 0x280 ||
        s->cls != 5 || (pc != T3D_STRIP_RESET + delta && pc != T3D_STRIP_NEXT + delta) ||
        !((delta == 0 && s->ehash == 0x67cde227u) ||
          (delta == 0xb0 && s->ehash == 0x836fe983u)) ||
        ((start | span) & 1) || span > 4092 || (start & 0xfff) + span + 4 > 4096)
        return 0;

    for (;;) {
        pc = t3d_strip_step(pc, delta);
        if (pc == T3D_STRIP_RESET + delta) {
            /* A malformed restart past the last index resumes at reset. */
            if (SR[20] == SR[18]) break;
            continue;
        }
        if (pc != 0x280) break;
        /* Clipping, a full command buffer or an unknown triangle resumes
         * in the interpreter after the index loads, at the triangle PC. */
        if (!ff7_tri_hook(&pc) || pc != T3D_STRIP_NEXT + delta) break;
    }
    *next = pc;
    return 1;
}

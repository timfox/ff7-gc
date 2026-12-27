/* Two Tiny3D matrix subroutines, common to both vertex layouts.
 * Gekko stores DMEM and VR in the same byte order. Only enter for
 * aligned, contiguous rows so each LDV/SDV is an eight-byte copy. */
static inline int t3d_matrix_buffer(u32 reg, u32 size)
{
    return !(reg & 7) && (reg & 0xfff) <= 4096 - size;
}

/* A fixed-point product contributes bits 63:16 to the accumulator.
 * Discard the bottom 16 bits per term, before summing the four terms.
 * The VMADN result is clamped before VMADH adds the high-by-high term. */
static inline void t3d_matrix_pair(unsigned dst)
{
    unsigned i, j;
    s32 right[8];
    /* The destination aliases both broadcast coefficient vectors. */
    for (i = 0; i < 8; ++i) right[i] = t3d_fixed(VR[dst][i], VR[dst + 1][i]);
    for (i = 0; i < 8; ++i) {
        unsigned lane = i & 4;
        u64 sum = 0;
        for (j = 0; j < 4; ++j) {
            s32 x = t3d_fixed(VR[1 + j * 2][i], VR[2 + j * 2][i]);
            s32 y = right[lane + j];
            if (dst == 11 && j == 3)
                VR[29][i] = fvu_cam((s32)((sum + (u64)(((s64)x * (u16)y) >> 16)) >> 16));
            sum += (u64)(((s64)x * y) >> 16);
            if (j >= 2) {
                s32 part = (s32)((u32)(sum >> 16) - (u32)((x >> 16) * (y >> 16)));
                if (dst == 11 && j == 2) {
                    VR[13][i] = fvu_cam((s32)(sum >> 16));
                    VR[14][i] = fvu_cal(part, sum);
                }
                if (j == 3) {
                    VR[dst + 1][i] = fvu_cal(part, sum);
                    VR[dst][i] = fvu_cam((s32)(sum >> 16));
                }
            }
        }
        if (dst == 11) {
            VACC_L[i] = (i16)sum;
            VACC_M[i] = (i16)(sum >> 16);
            VACC_H[i] = (i16)(sum >> 32);
        }
    }
}

static void t3d_matrix_product_rows(void)
{
    unsigned i;
    /* Capture both matrices before storing anything. The destination
     * may be either source. Each row has four high then four low halves. */
    for (i = 0; i < 8; ++i) {
        const u8 *src = DMEM + (SR[19] & 0xfff) + i * 8;
        memcpy(VR[i + 1], src, 8);
        memcpy(VR[i + 1] + 4, src, 8);
        memcpy(VR[9 + (i & 1) + (i >> 2) * 2] + (i & 2) * 2,
               DMEM + (SR[20] & 0xfff) + i * 8, 8);
    }
    t3d_matrix_pair(9);
    t3d_matrix_pair(11);
    for (i = 0; i < 8; ++i)
        memcpy(DMEM + (SR[18] & 0xfff) + i * 8,
               VR[9 + (i & 1) + (i >> 2) * 2] + (i & 2) * 2, 8);
}

static int t3d_matrix_product(u32 pc)
{
    if (!t3d_matrix_buffer(SR[19], 64) || !t3d_matrix_buffer(SR[20], 64) ||
        !t3d_matrix_buffer(SR[18], 64) || t3d_ehash(pc, pc + 0x104) != 0x4e14a91bu)
        return 0;
    t3d_matrix_product_rows();
    return 1;
}

/* VADDC followed by VADD adds a broadcast component to each group of
 * four lanes. The high half saturates independently at each step. */
static inline void t3d_normal_sum(unsigned dst, unsigned src, unsigned component)
{
    unsigned base, i;
    for (base = 0; base < 8; base += 4) {
        u32 lo = (u16)VR[src + 1][base + component];
        s32 hi = VR[src][base + component];
        for (i = base; i < base + 4; ++i) {
            u32 l = (u16)VR[4][i] + lo;
            VR[dst + 1][i] = (i16)l;
            VR[dst][i] = fvu_cam(VR[3][i] + hi + (s32)(l >> 16));
        }
    }
}

static void t3d_matrix_normal_row(void)
{
    unsigned i;
    memcpy(VR[1], DMEM + (SR[20] & 0xfff), 8);
    memcpy(VR[2], DMEM + (SR[20] & 0xfff) + 8, 8);
    SR[20] += 16;
    for (i = 0; i < 8; ++i) {
        s32 x = t3d_fixed(VR[1][i], VR[2][i]);
        s64 square = (s64)x * x;
        s32 hi = square >> 32;
        VR[4][i] = fvu_cal(hi - (x >> 16) * (x >> 16), (u32)square >> 16);
        VR[3][i] = fvu_cam(hi);
    }
    t3d_normal_sum(5, 3, 1);
    t3d_normal_sum(3, 5, 2);

    /* VRSQH, VRSQL, VRSQH. Use the interpreter's reciprocal square root
     * table and leave the divider primed with the next high input. */
    DivIn = t3d_fixed(VR[3][0], VR[4][0]);
    do_div(DivIn, SP_DIV_SQRT_YES, SP_DIV_PRECISION_DOUBLE);
    VR[4][3] = (i16)DivOut;
    VR[3][3] = (i16)(DivOut >> 16);
    DivIn = (s32)VR[0][0] * 65536;
    DPH = SP_DIV_PRECISION_DOUBLE;
    for (i = 0; i < 8; ++i) {
        s32 x = t3d_fixed(VR[3][i], VR[4][i]);
        s64 p = ((s64)x * (u16)VR[30][0]) >> 16;
        VR[3][i] = fvu_cam(p >> 16);
        p += (s32)(u16)VR[0][i] * VR[0][i];
        VR[4][i] = fvu_cal(p >> 16, p);
    }
    for (i = 0; i < 8; ++i) {
        unsigned k = (i & 4) + 3;
        s32 x = t3d_fixed(VR[1][i], VR[2][i]);
        s32 y = t3d_fixed(VR[3][k], VR[4][k]);
        s64 p = (s64)x * y;
        s32 hi = p >> 32;
        i16 low = fvu_cal(hi - (x >> 16) * (y >> 16), (u32)p >> 16);
        VR[29][i] = fvu_cam(((s64)x * (u16)y) >> 32);
        VR[1][i] = fvu_cam(hi);
        VR[2][i] = fvu_cam(low * 2);
        VACC_H[i] = (i16)(hi >> 16);
        VACC_M[i] = (i16)hi;
        VACC_L[i] = (i16)(low * 2);
        cf_ne[i] = cf_co[i] = 0;
    }
    memcpy(DMEM + (SR[9] & 0xfff), VR[2], 8);
    SR[9] += 8;
}

static int t3d_matrix_normal(u32 pc)
{
    if (!t3d_matrix_buffer(SR[20], 16) || !t3d_matrix_buffer(SR[9], 8) ||
        t3d_ehash(pc, pc + 0x64) != 0x3ee2dfbeu)
        return 0;
    t3d_matrix_normal_row();
    return 1;
}

static int t3d_matrix_hook(u32 pc)
{
    if (pc == T3D_MUL_A || pc == T3D_MUL_B)
        return t3d_matrix_product(pc);
    return t3d_matrix_normal(pc);
}

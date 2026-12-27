/* Clipped triangles still execute the first comparison and vertex
 * exchange before either a trivial reject or the rest of the clipper.
 * Both known variants have the same 22-instruction prefix. */
static void t3d_clip_triangle(u32 clip, u32 *pc)
{
    unsigned i;
    i16 y0, y1;
    for (i = 1; i <= 3; ++i) {
        memcpy(VR[i], DMEM + (SR[i + 3] & 0xfff), 4);
        VR[i][3] = (i16)SR[i + 3];
    }
    y0 = VR[1][1];
    y1 = VR[2][1];
    SR[1] = 255;
    SR[11] = clip;
    SR[12] = *(const u16 *)(DMEM + ((SR[5] + 6) & 0xfff));
    SR[13] = *(const u16 *)(DMEM + ((SR[6] + 6) & 0xfff));
    SR[14] = clip & 255;
    SR[23] = *(const u16 *)(DMEM + 0x360);

    /* VGE clears the incoming carry before VLT, so ties always take
     * the second input in VLT. Keep the untouched lanes of each LLV. */
    for (i = 0; i < 8; ++i) {
        i16 a = VR[0][i] | y0;
        i16 left = VR[1][i], right = VR[2][i];
        u32 sum = 2u * (u16)VR[0][i];
        int less = a < y1;
        VR[9][i] = less ? y1 : a;
        VR[6][i] = less ? a : y1;
        VR[4][i] = less ? right : left;
        VR[1][i] = less ? left : right;
        VR[28][i] = VACC_L[i] = (i16)sum;
        cf_comp[i] = less;
        cf_clip[i] = cf_ne[i] = 0;
        cf_co[i] = sum >> 16;
    }
    CFC2(8, 1);
    *pc = SR[14] != 255 ? 0x258 : 0x2d8;
}

/* build: cc -O2 -I rsp_hle -o /tmp/tv tools/ff7/test_vch.c && /tmp/tv */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
typedef int16_t i16; typedef int32_t s32; typedef uint16_t u16; typedef uint32_t u32;
static i16 VR[32][8], cf_clip[8], cf_comp[8], cf_ne[8], cf_co[8], cf_vce[8], ACC[8];
#define ALW_(M, i, v) ACC[i] = (v)
static i16 VACC_L[8], VACC_M[8], VACC_H[8], VACC[3][8];
#define FVU_MERGE(cmp, pass, fail) ((i16)((i16)(fail) + (i16)(cmp) * (i16)((i16)(pass) - (i16)(fail))))
#include "ff7_tri_ops.h"
static void snap(i16 *o) { for (int i = 0; i < 8; i++) { o[0] = VR[3][i]; o[1] = cf_clip[i]; o[2] = cf_comp[i]; o[3] = cf_ne[i]; o[4] = cf_co[i]; o[5] = cf_vce[i]; o[6] = ACC[i]; } }
int main(void) {
    i16 ev[] = {0, 1, -1, 2, -2, 32767, -32768, -32767, 32766, 100, -100, 255, -256};
    long bad = 0, n = 0; srand(1);
    for (long k = 0; k < 200000000L; k++) {
        i16 s, t;
        if (k < 13 * 13) { s = ev[k / 13]; t = ev[k % 13]; } else { s = (i16)rand(); t = (rand() & 7) ? (i16)rand() : (i16)(-s + (rand() % 5) - 2); }
        VR[1][0] = s;
        for (int f = 0; f < 5; f++) { cf_clip[0] = cf_comp[0] = cf_ne[0] = cf_co[0] = cf_vce[0] = (rand() & 1); }
        i16 save[5] = {cf_clip[0], cf_comp[0], cf_ne[0], cf_co[0], cf_vce[0]}, a[7], b[7];
        VR[3][0] = 0x1234; LN_VCH(511, 3, 1, 0, t); { i16 x[56]; (void)x; a[0] = VR[3][0]; a[1] = cf_clip[0]; a[2] = cf_comp[0]; a[3] = cf_ne[0]; a[4] = cf_co[0]; a[5] = cf_vce[0]; a[6] = ACC[0]; }
        cf_clip[0] = save[0]; cf_comp[0] = save[1]; cf_ne[0] = save[2]; cf_co[0] = save[3]; cf_vce[0] = save[4];
        VR[3][0] = 0x1234; LF_VCH(511, 3, 1, 0, t); b[0] = VR[3][0]; b[1] = cf_clip[0]; b[2] = cf_comp[0]; b[3] = cf_ne[0]; b[4] = cf_co[0]; b[5] = cf_vce[0]; b[6] = ACC[0];
        n++; for (int j = 0; j < 7; j++) if (a[j] != b[j]) { if (bad++ < 5) printf("MISMATCH s=%d t=%d field %d: %d vs %d\n", s, t, j, a[j], b[j]); break; }
    }
    printf("n=%ld bad=%ld\n", n, bad); return bad != 0;
}

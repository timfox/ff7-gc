/* Per-lane vector op bodies for the pre-decoded triangle function (ff7_tri_gen.h).
 * Copied from the fvu_* routines in cxd4_fast.h (differentially verified against the cxd4 originals);
 * M selects which outputs are live: 1=dst 2=accL 4=accM 8=accH 16=co 32=ne 64=comp 128=clip.
 * Dead outputs are not computed. vs lane = i, vt lane value is passed in already broadcast-resolved (t). */
#ifndef FACC_L
#define FACC_L VACC_L
#define FACC_M VACC_M
#define FACC_H VACC_H
#define AMM_RD(i) (((u32)(u16)FACC_H[i] << 16) | (u32)(u16)FACC_M[i])
#define AMM_WR(M, i, v) do { if ((M) & 4) FACC_M[i] = (i16)(v); if ((M) & 8) FACC_H[i] = (i16)((s32)(v) >> 16); } while (0)
#endif
#ifndef ALW_
#define ALW_(M, i, v) do { if ((M) & 2) FACC_L[i] = (v); } while (0)
#endif
#define LD_(M, D, i, v) do { if ((M) & 1) VR[D][i] = (v); } while (0)
#define LN_VMULF(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(t); s32 m = (p + 0x4000) >> 15; \
    if ((M) & 2) FACC_L[i] = (i16)((u32)p << 1) ^ (i16)0x8000; AMM_WR(M, i, (u32)m); \
    LD_(M, D, i, (m > 32767) ? 0x7FFF : (i16)m); } while (0)
#define LN_VMUDL(M, D, S, i, t) do { u32 p = (u32)(u16)VR[S][i] * (u32)(u16)(t); \
    if ((M) & 2) FACC_L[i] = (i16)(p >> 16); AMM_WR(M, i, 0); LD_(M, D, i, (i16)(p >> 16)); } while (0)
#define LN_VMUDM(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(u16)(t); \
    if ((M) & 2) FACC_L[i] = (i16)p; AMM_WR(M, i, (u32)(p >> 16)); LD_(M, D, i, (i16)(p >> 16)); } while (0)
#define LN_VMUDN(M, D, S, i, t) do { s32 p = (s32)(u16)VR[S][i] * (s32)(i16)(t); \
    if ((M) & 2) FACC_L[i] = (i16)p; AMM_WR(M, i, (u32)(p >> 16)); LD_(M, D, i, (i16)p); } while (0)
#define LN_VMUDH(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(i16)(t); \
    if ((M) & 2) FACC_L[i] = 0; AMM_WR(M, i, (u32)p); LD_(M, D, i, fvu_cam(p)); } while (0)
#define MAC_ST_(M, i) do { if ((M) & 2) FACC_L[i] = (i16)L; AMM_WR(M, i, Mm); } while (0)
#define MAC_ADD_(x) do { s32 _x = (x); u32 _t = L + ((u32)_x & 0xFFFFu); Mm += (u32)(_x >> 16) + (_t >> 16); L = _t & 0xFFFFu; } while (0)
#define LN_VMACF(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(i16)(t); u32 L = (u32)(u16)FACC_L[i]; u32 Mm = AMM_RD(i); \
    { u32 _t = L + (((u32)p << 1) & 0xFFFFu); Mm += (u32)(p >> 15) + (_t >> 16); L = _t & 0xFFFFu; } MAC_ST_(M, i); LD_(M, D, i, fvu_cam((s32)Mm)); } while (0)
#define LN_VMADL(M, D, S, i, t) do { u32 L = (u32)(u16)FACC_L[i]; u32 Mm = AMM_RD(i); \
    MAC_ADD_((s32)(((u32)(u16)VR[S][i] * (u32)(u16)(t)) >> 16)); MAC_ST_(M, i); LD_(M, D, i, fvu_cal((s32)Mm, L)); } while (0)
#define LN_VMADM(M, D, S, i, t) do { u32 L = (u32)(u16)FACC_L[i]; u32 Mm = AMM_RD(i); \
    MAC_ADD_((s32)VR[S][i] * (s32)(u16)(t)); MAC_ST_(M, i); LD_(M, D, i, fvu_cam((s32)Mm)); } while (0)
#define LN_VMADN(M, D, S, i, t) do { u32 L = (u32)(u16)FACC_L[i]; u32 Mm = AMM_RD(i); \
    MAC_ADD_((s32)(u16)VR[S][i] * (s32)(i16)(t)); MAC_ST_(M, i); LD_(M, D, i, fvu_cal((s32)Mm, L)); } while (0)
#define LN_VMADH(M, D, S, i, t) do { u32 L = (u32)(u16)FACC_L[i]; u32 Mm = AMM_RD(i); \
    Mm += (u32)((s32)VR[S][i] * (s32)(i16)(t)); MAC_ST_(M, i); LD_(M, D, i, fvu_cam((s32)Mm)); } while (0)
#define FLG_(M, i, ne, co) do { if ((M) & 32) cf_ne[i] = (ne); if ((M) & 16) cf_co[i] = (co); } while (0)
#define LN_VADD(M, D, S, i, t) do { s32 s = (s32)VR[S][i] + (s32)(i16)(t) + (s32)cf_co[i]; ALW_(M, i, (i16)s); LD_(M, D, i, fvu_sat(s)); FLG_(M, i, 0, 0); } while (0)
#define LN_VSUB(M, D, S, i, t) do { s32 s = (s32)VR[S][i] - (s32)(i16)(t) - (s32)cf_co[i]; ALW_(M, i, (i16)s); LD_(M, D, i, fvu_sat(s)); FLG_(M, i, 0, 0); } while (0)
#define LN_VADDC(M, D, S, i, t) do { s32 s = (s32)(u16)VR[S][i] + (s32)(u16)(t); i16 r = (i16)(VR[S][i] + (i16)(t)); ALW_(M, i, r); LD_(M, D, i, r); FLG_(M, i, 0, (i16)(s >> 16)); } while (0)
#define LN_VSUBC(M, D, S, i, t) do { s32 q = (s32)(u16)VR[S][i] - (s32)(u16)(t); i16 r = (i16)(VR[S][i] - (i16)(t)); ALW_(M, i, r); LD_(M, D, i, r); FLG_(M, i, VR[S][i] != (i16)(t), q < 0); } while (0)
#define CLRFLG_(M, i) do { if ((M) & 128) cf_clip[i] = 0; } while (0)
#define LN_VLT(M, D, S, i, t) do { i16 a = VR[S][i], b = (i16)(t); i16 eq = (a == b) & (cf_ne[i] & cf_co[i]); i16 comp = (a < b) | eq; \
    i16 r = FVU_MERGE(comp, a, b); ALW_(M, i, r); LD_(M, D, i, r); if ((M) & 64) cf_comp[i] = comp; FLG_(M, i, 0, 0); CLRFLG_(M, i); } while (0)
#define LN_VGE(M, D, S, i, t) do { i16 a = VR[S][i], b = (i16)(t); i16 eq = (a == b) & ((cf_ne[i] & cf_co[i]) ^ 1); i16 comp = (a > b) | eq; \
    i16 r = FVU_MERGE(comp, a, b); ALW_(M, i, r); LD_(M, D, i, r); if ((M) & 64) cf_comp[i] = comp; FLG_(M, i, 0, 0); CLRFLG_(M, i); } while (0)
#define LN_VMRG(M, D, S, i, t) do { i16 r = FVU_MERGE(cf_comp[i], VR[S][i], (i16)(t)); ALW_(M, i, r); LD_(M, D, i, r); FLG_(M, i, 0, 0); } while (0)
#define LN_VOR(M, D, S, i, t) do { i16 r = (i16)(VR[S][i] | (i16)(t)); ALW_(M, i, r); LD_(M, D, i, r); } while (0)
#define LN_VSAW(M, D, el, i) do { LD_(M, D, i, VACC[el][i]); } while (0)
/* vce flag bit = 256 in M */
#define VCEF_(M, i, v) do { if ((M) & 256) cf_vce[i] = (v); } while (0)
#define LN_VAND(M, D, S, i, t) do { i16 r = (i16)(VR[S][i] & (i16)(t)); ALW_(M, i, r); LD_(M, D, i, r); } while (0)
#define LN_VCL(M, D, S, i, t) do { i16 vs_ = VR[S][i]; u16 VB = (u16)vs_, VC = (u16)(t); \
    i16 sn = cf_co[i], eq = cf_ne[i] ^ 1; \
    VC = (u16)(VC ^ (u16)(-sn)); VC = (u16)(VC + sn); \
    i16 diff = (i16)(VB - VC); i16 uz = (i16)(((int)VB + (int)(u16)(t) - 65536) >> 31); i16 lz = (diff == 0); \
    i16 gen = lz | uz, len = lz & uz; gen = gen & cf_vce[i]; len = len & (cf_vce[i] ^ 1); len = len | gen; gen = (VB >= VC); \
    i16 le = FVU_MERGE(eq & sn, len, cf_comp[i]); i16 ge = FVU_MERGE(eq & (sn ^ 1), gen, cf_clip[i]); i16 c3 = FVU_MERGE(sn, le, ge); \
    i16 r = FVU_MERGE(c3, (i16)VC, vs_); \
    ALW_(M, i, r); LD_(M, D, i, r); \
    if ((M) & 32) cf_ne[i] = 0; if ((M) & 16) cf_co[i] = 0; if ((M) & 128) cf_clip[i] = ge; if ((M) & 64) cf_comp[i] = le; VCEF_(M, i, 0); } while (0)
#define LN_VCH(M, D, S, i, t) do { i16 t_ = (i16)(t), s_ = VR[S][i]; i16 cch = (t_ == -32768) ? ~0 : 0; i16 VC = t_, sn = s_ ^ t_; \
    sn = (sn < 0) ? ~0 : 0; VC ^= sn; i16 vce = (s_ == VC); vce &= sn; VC -= sn & ~cch; i16 eq = (s_ == VC); eq |= vce; \
    i16 diff = sn | s_; i16 ge = (diff >= t_); sn = (u16)(sn) >> 15; i16 df2 = (VC >= s_); i16 le = (t_ < 0); le = FVU_MERGE(sn, df2, le); \
    VC ^= (VC ^ t_) & cch; i16 comp = FVU_MERGE(sn, le, ge); i16 r = FVU_MERGE(comp, VC, s_); \
    ALW_(M, i, r); LD_(M, D, i, r); \
    VCEF_(M, i, vce); if ((M) & 128) cf_clip[i] = ge; if ((M) & 64) cf_comp[i] = le; if ((M) & 32) cf_ne[i] = eq ^ 1; if ((M) & 16) cf_co[i] = sn; } while (0)

/* Branch-simplified VCH (case split on sign(s^t)); same outputs as LN_VCH, differentially tested in tools/ff7/test_vch.c */
#define LF_VCH(M, D, S, i, t) do { i16 t_ = (i16)(t), s_ = VR[S][i]; i16 r, ge, le, eq, vce, sn; \
    if ((i16)(s_ ^ t_) < 0) { i16 pre = (t_ == -32768) ? 32767 : (i16)(-t_); sn = 1; vce = (s_ == (i16)~t_); eq = (s_ == pre) | vce; \
        ge = (t_ < 0); le = (pre >= s_); r = le ? (i16)(-t_) : s_; } \
    else { sn = 0; vce = 0; eq = (s_ == t_); ge = (s_ >= t_); le = (t_ < 0); r = ge ? t_ : s_; } \
    ALW_(M, i, r); LD_(M, D, i, r); \
    VCEF_(M, i, vce); if ((M) & 128) cf_clip[i] = ge; if ((M) & 64) cf_comp[i] = le; if ((M) & 32) cf_ne[i] = eq ^ 1; if ((M) & 16) cf_co[i] = sn; } while (0)

/* ---- accumulator-in-locals flavour used by gen_vtx.py (ACCLOC_L: u32 unnormalised low sum, true L = ACCLOC_L & 0xFFFF,
 * ACCLOC_MM: u32 H:M; the true H:M is ACCLOC_MM + (ACCLOC_L >> 16)). MAC ops only add into the two words; carry is folded in
 * (LV_NORM_) only when a destination or an exit needs the value. MUD ops reset both words. */
#define LV_NORM_(i) do { ACCLOC_MM[i] += ACCLOC_L[i] >> 16; ACCLOC_L[i] &= 0xFFFFu; } while (0)
#define LV_ADD_(i, x) do { s32 _x = (x); ACCLOC_L[i] += (u32)_x & 0xFFFFu; ACCLOC_MM[i] += (u32)(_x >> 16); } while (0)
#define LV_VMULF(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(t); s32 m = (p + 0x4000) >> 15; \
    ACCLOC_L[i] = (u16)(((u32)p << 1) ^ 0x8000u); ACCLOC_MM[i] = (u32)m; LD_(M, D, i, (m > 32767) ? 0x7FFF : (i16)m); } while (0)
#define LV_VMUDL(M, D, S, i, t) do { u32 p = (u32)(u16)VR[S][i] * (u32)(u16)(t); \
    ACCLOC_L[i] = p >> 16; ACCLOC_MM[i] = 0; LD_(M, D, i, (i16)(p >> 16)); } while (0)
#define LV_VMUDM(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(u16)(t); \
    ACCLOC_L[i] = (u16)p; ACCLOC_MM[i] = (u32)(p >> 16); LD_(M, D, i, (i16)(p >> 16)); } while (0)
#define LV_VMUDN(M, D, S, i, t) do { s32 p = (s32)(u16)VR[S][i] * (s32)(i16)(t); \
    ACCLOC_L[i] = (u16)p; ACCLOC_MM[i] = (u32)(p >> 16); LD_(M, D, i, (i16)p); } while (0)
#define LV_VMUDH(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(i16)(t); \
    ACCLOC_L[i] = 0; ACCLOC_MM[i] = (u32)p; LD_(M, D, i, fvu_cam(p)); } while (0)
#define LV_VMACF(M, D, S, i, t) do { s32 p = (s32)VR[S][i] * (s32)(i16)(t); \
    ACCLOC_L[i] += ((u32)p << 1) & 0xFFFFu; ACCLOC_MM[i] += (u32)(p >> 15); \
    if ((M) & 1) { LV_NORM_(i); VR[D][i] = fvu_cam((s32)ACCLOC_MM[i]); } } while (0)
#define LV_VMADL(M, D, S, i, t) do { ACCLOC_L[i] += ((u32)(u16)VR[S][i] * (u32)(u16)(t)) >> 16; \
    if ((M) & 1) { LV_NORM_(i); VR[D][i] = fvu_cal((s32)ACCLOC_MM[i], ACCLOC_L[i]); } } while (0)
#define LV_VMADM(M, D, S, i, t) do { LV_ADD_(i, (s32)VR[S][i] * (s32)(u16)(t)); \
    if ((M) & 1) { LV_NORM_(i); VR[D][i] = fvu_cam((s32)ACCLOC_MM[i]); } } while (0)
#define LV_VMADN(M, D, S, i, t) do { LV_ADD_(i, (s32)(u16)VR[S][i] * (s32)(i16)(t)); \
    if ((M) & 1) { LV_NORM_(i); VR[D][i] = fvu_cal((s32)ACCLOC_MM[i], ACCLOC_L[i]); } } while (0)
#define LV_VMADH(M, D, S, i, t) do { ACCLOC_MM[i] += (u32)((s32)VR[S][i] * (s32)(i16)(t)); \
    if ((M) & 1) { LV_NORM_(i); VR[D][i] = fvu_cam((s32)ACCLOC_MM[i]); } } while (0)

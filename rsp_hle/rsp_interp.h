#ifndef RSP_INTERP_H
#define RSP_INTERP_H
struct hle_t;
unsigned int rsp_interp_run(struct hle_t *h, unsigned int max_instr);
extern unsigned int rsp_interp_vec_skipped, rsp_interp_last_instr, rsp_interp_last_pc;
#endif

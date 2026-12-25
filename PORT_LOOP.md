# FF7 N64 on GameCube (Cube64 Expansion Pak) — Autonomous Claude Port Loop

Work ONLY in `/home/tim/gc-port/ff7/wt` on branch `work/ff7-n64-prep`.
Never touch `/home/tim/gc-port/ff7/wt-menu`. Never push to github.com or anywhere else. Never add `Co-Authored-By` lines. Never download or include any FF7 ROM, disc image, game data, or Nintendo BIOS/disc.
Never run Dolphin on DISPLAY=:0 — always use `/home/tim/gc-port/ff7/work/bin/run_rom_test.sh` or `/home/tim/gc-port/ff7/work/bin/ff7-dolphin-safe` under `xvfb-run -a` with `DSP.Volume=0`, `Analytics.Enabled=False`, `Analytics.PermissionAsked=True`, `DumpTextures=False`.
Build with `/home/tim/gc-port/ff7/work/bin/ff7-make.sh glN64` (uses `nice -n 19` and `-j2`).
Version every DOL (`work/dols/ff7-gc_vNNN.dol`) and every capture tag; never overwrite existing files. Keep `/` above 15 GB free.

## Goal
Run pepa's Final Fantasy VII N64 demo (libdragon preview + tiny3d, 8 MB Expansion Pak, 64 MB cart ROM) on REAL GameCube hardware (target: Thu Dec 24, 7:00 PM PT).

## Architecture & Completed Foundation (as of Dec 24, 02:45 AM PT, commit `81227b2`)
- Vendored **mupen64plus-rsp-cxd4** (`wt/rsp_hle/cxd4/`, commit `2a4a30094fdb9f593157cfec978c6560212752fd`, license **CC0 1.0 Universal**, compatible with GPL v2) as the complete reference RSP core (scalar, vector, COP0/DMA/semaphore/DPC).
- Implemented `ProcessRDPList()` in `glN64_GX/glN64.cpp` + `glN64_GX/RDP.cpp`.
- `01_helloworld.z64` now visibly draws white "Hello World!" text on `Core=2` (`cpufb=0` and `cpufb=1`, ~448 `SYNC_FULL` frames, ~16.6 VI/s with `FF7_DIAG=1`), though several glyphs are corrupted.
- `02_rdpqdemo.z64` boots and renders the libdragon Inspector screen: `ASSERTION FAILED: asset: decompression error: corrupted? (2086/2216), n == size`.

## Ordered Stage Queue

### Stage 1B (DONE, see LOG.md): Clean 01_helloworld text + 02_rdpqdemo visibly drawing on Core=2
1. Fix the glyph corruption in `01_helloworld` (currently "H▪▪o WorE!"): check `LoadBlock`/`LoadTile`/TMEM addressing, `TexRect` S/T coordinates, and texture cache/format in `glN64_GX` for low-level RDP lists so `01_helloworld` renders crisp, legible "Hello World!" text.
2. Fix the `02_rdpqdemo` CPU-side asset decompression failure (`asset: decompression error: corrupted? (2086/2216)`): trace why libdragon's decompressor (aplib/lz4/shrinkler asm in `r4300/pure_interp.c`, e.g., `lwl`/`lwr`/`swl`/`swr`, unaligned access, PI DMA alignment/length, or RDRAM caching) produces 2086 instead of 2216 bytes, fix it, and verify `02_rdpqdemo.z64` visibly draws its actual RDPQ demo scene on `Core=2`.
3. Build versioned DOL (`work/dols/ff7-gc_v023.dol`+), test `01_helloworld`, `02_rdpqdemo`, and `03_rspqdemo` on `Core=2`, inspect screenshots, measure VI/FPS speed, commit cleanly, and log results in `work/LOG.md` + `work/MILESTONES.md`.

### Stage 2: Full RDP-to-GX for libdragon rdpq + tiny3d -> 04_t3d_00_quad & 05_t3d_01_model visibly draw on Core=2
- Implement low-level RDP triangles (`0x08..0x0F`: non-shaded, shaded, textured, Z-buffered edge coefficients -> GX triangles/vertices) in `glN64_GX/RDP.cpp`.
- Fix any TMEM loads (`LoadTile`, `LoadBlock`, `LoadTLUT`, `SetTile`, `SetTileSize`), combiner/blend modes, scissor, Z-buffer, and framebuffer formats needed by `02_rdpqdemo`, `03_rspqdemo`, `04_t3d_00_quad`, and `05_t3d_01_model`.
- Verify `04_t3d_00_quad` and `05_t3d_01_model` visibly draw in headless Dolphin; inspect screenshots and log speed.

### Stage 3: Audio -> 06_mixertest
- Verify `06_mixertest.z64` RSP mixer microcode + AI DMA -> `gc_audio` outputs audio without hanging or crashing.

### Stage 4 (CURRENT as of session 19): Dynarec (Core=1) + Performance (Native HLE checked against cxd4 reference)
- Port all CPU/MMIO/COP0/exception fixes from `r4300/pure_interp.c` to `r4300/ppc/MIPS-to-PPC.c` (`Core=1`) so all test ROMs pass on `Core=1`.
- Profile RSP + RDP + CPU time. A full RSP interpreter is far too slow on real GameCube hardware; implement native HLE handlers for libdragon `rspq` / `rdpq` / `tiny3d` / `mixer` microcode, verified against the `cxd4` reference output. Report measured speed honestly and never call an unplayable frame rate playable.

## Rules for Every Session
- Take a full stage (or a substantial end-to-end milestone) per session, not tiny single-symptom micro-patches.
- Always build, run headless Dolphin, check logs AND inspect the actual PNG screenshot before claiming anything draws.
- Commit cleanly on `work/ff7-n64-prep` (no `Co-Authored-By`), append measured results (commit, DOL path, ROMs, Core, FPS/VI speed, visual result) to `/home/tim/gc-port/ff7/work/LOG.md`.
- Do NOT edit `../wt-menu`.

## 2026-12-24 Stage 4 session 27 (compiler-scheduling levers for the vertex loop: no gain; no code change)
- Commit: none (HEAD cdaceaa; Makefile.base and ff7_vtx_gen.h edits reverted). DOL kept: dols/ff7-gc_v297.dol (FF7_DIAG, clean rebuild of HEAD). Captures captures/s27/ (v297_05, v300_05).
- Measured (headless Dolphin, Core=1, cpufb=1, 05_t3d_01_model, FF7_DIAG): VTXNATIVE 21,872-21,880 timebase ticks/call, same as session 20 (21,875). The tick count is stable to +-0.04% under load, so it is a usable A/B metric.
- Tried: (a) `__attribute__((optimize("schedule-insns","sched-pressure")))` on ff7_vtx_native; (b) `-fschedule-insns -fsched-pressure` on CFLAGS+LDFLAGS (confirmed present on 131 compile lines, clean rebuild). Both produced DOLs byte-identical to the baseline (same md5), so (a) is ignored under -flto and (b) is already GCC's default for this target. No effect possible from these levers.
- Remaining lever is structural: the loop keeps accumulators in stack arrays and writes every VR destination (no liveness pruning, see ff7_vtx.h header). Pruning dead VR/acc stores in tools/ff7/gen_vtx.py, verified with FF7_VTXVERIFY, is the next real step.
- Not done: that generator change, DSRL root cause, audio real time on Core=1, real hardware. ~40 fps on 05 unchanged; NOT claimed playable.

## 2026-12-25 session 58 - Stage 4: vector load/store specialization in the native vertex loop (-3.8% ticks/call); 0x8b8 scalar rewrite still not done
- Commit: see `git log -1` ("Vertex loop: LWC2/SWC2 emitted as direct cxd4 handler calls..."). DOLs: dols/ff7-gc_v357.dol (FF7_DIAG+VTXVERIFY+NOTRI+NOMIX), v358 (FF7_DIAG). Captures captures/s58/. Host load 130-150.
- Change: gen_vtx.py (FF7_VTX_SPEC=1 default) emits the 51 MWC2_load/store as direct LBV/LSV/.../STV calls with constant vt/element/offset/base instead of table dispatch plus decode. Same cxd4 handlers, so exact by construction. SPEC=0 regenerates the previous header byte-for-byte.
- Verification (v357, Core=1, cpufb=1, ~200 s): VTXVERIFY 05 n=53,001 mismatches=0 skipped=0; 04 n=24,001 mismatches=0; 0 ASSERT/CRITICAL/Exception.
- Measured (v358, 05, FF7_DIAG): VTXNATIVE 21,119-21,127 ticks/call vs 21,951-21,960 (v351): -3.8%. Screenshot v358_05.full.png shows the textured, shaded model.
- Not done: scalar rewrite of the 0x8b8 block (VCH/VCL/NR), COP2() calls for VRCP/VRCPH/VMOV (still generic, 22 sites), audio real time (~55%), real hardware. 05 ~38-40 fps in Dolphin, NOT claimed playable; Stage 4 is not finished.

## 2026-12-25 session 59 - Stage 4: divide-group ops inlined in the native vertex loop (-6.7% ticks/call)
- DOLs dols/ff7-gc_v359 (DIAG), v360 (VTXVERIFY). VTXNATIVE 19,700 vs 21,120 ticks/call; VTXVERIFY 0 mismatches (05 n=39,501, 04 n=11,001). Next: VCH/VCL flags in locals (fuse across independent vector loads/stores) and inline CFC2; then 0x814 matrix chain. NOT playable; Stage 4 unfinished.

## 2026-12-25 session 62 - Stage 4: sign-split VCH lane macro in the native vertex loop (-3.8% ticks/call)
- DOLs v365 (VTXVERIFY, 0 mismatches: 05 n=40,001, 04 n=12,001), v366 (DIAG). VTXNATIVE 17,733 vs 18,432 ticks/call. Offline harness tools/ff7/test_vch.c (200M cases, 0 diffs). Next: same for VCL, then the 0x814 matrix chain. NOT playable; Stage 4 unfinished.

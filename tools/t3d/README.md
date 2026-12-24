# tiny3d variant tools

The RSP fast paths (triangle setup, vertex loop) are tied to the tiny3d microcode. Since the
version-independent matcher (`rsp_hle/t3d_match.h`) they no longer need one exact build at fixed
IMEM addresses: after every DMA into IMEM the emulator searches for known routine variants by a
relocation-normalized hash and reads entry points and DMEM offsets from the matched code.

A *variant* (class) of a routine = its instruction words with these fields masked
(`t3d_sig.norm`, mirrored by `t3d_norm` in C): jump targets (internal ones kept relative),
branches that leave the routine, `$zero`-based DMEM addresses (`lw t0, %lo(X)(zero)` etc.),
`lui` immediates. The same tiny3d code linked against any libdragon version gives the same
class (checked: 5 tiny3d versions x 11 libdragon revisions, overlay start 0x270..0x288,
RDPQ_CURRENT 0x0d0/0x1d0).

## What the emulator prints

Log (always, `SYS_Report`, also in release builds):

    [T3D] tiny3d variant 34 recognized (6c4ed25 2026-12-19): tri=14@280 vtx=13@808 strip=5@ebc seq=0@f50 | tri fast, vtx native, imem sig 99434d82
    [T3D] unrecognized tiny3d version: imem sig 1234abcd (no known tri/vtx variant; interpreter only). ...

On screen: the same in one short line for ~5 s (300 frames) when the set changes, and a tag
`T3D:<n>` (`*` = some routine runs in the interpreter, `?` = unrecognized) after the FPS counter
when the FPS display is on. Diag builds also print `T3DSTAT imem_dmas=.. cache_hits=.. scans=..`.

`tri fast` = semantic triangle fast path (only classes listed in `t3d_policy.json`).
`vtx native` = pre-decoded vertex loop (the class `rsp_hle/ff7_vtx_gen.h` was generated from,
plus `t3d_vtx_extra_gen.h` classes in `T3D_VTX_EXTRA=1` builds).
Everything else runs in the cxd4 interpreter: correct, slower.

## Identify a ROM (no emulator needed)

    python3 -I tools/t3d/t3d_identify.py game.z64          # libdragon ROM; LZ4 ELF segments are unpacked
    python3 -I tools/t3d/t3d_identify.py imem.bin          # 4 KB IMEM dump or RDRAM dump
    python3 -I tools/t3d/t3d_identify.py rsp_tiny3d.elf    # overlay ELF: routine hashes, NEW or known
    (-v lists near misses; exit 0 recognized, 1 partly, 2 not)

Note: only ROMs with the default ELF compression level 1 (LZ4) or none are unpacked; for level 2/3
(aPLib/Shrinkler) pass a RAM dump or the overlay ELF instead.

## Support a new tiny3d version

1. Get the overlay ELF: `build/rsp/rsp_tiny3d.elf` in the game's tiny3d checkout (or rebuild
   tiny3d at that commit: `tools/t3d/t3d_survey_build.sh` assembles
   only the overlay, seconds).
2. Append it to the table (ids of existing classes stay the same):

       PATH=<libdragon>/bin:$PATH python3 -I tools/t3d/t3d_variants.py --merge rsp_hle/t3d_variants_gen.h \
           --policy tools/t3d/t3d_policy.json -o rsp_hle/t3d_variants_gen.h path/rsp_tiny3d.elf=<label>@<date>

   That alone gives recognition + log. The triangle fast path additionally needs its class hash in
   `t3d_policy.json` `tri_fast` (only after an `FF7_FASTVERIFY=1 T3D_TRYFAST=1` run with 0 cull
   mismatches); then rerun the command above.
3. Native vertex loop for the new class: either regenerate the main one
   (`python3 -I tools/ff7/gen_vtx.py rsp_tiny3d.elf rsp_hle/ff7_vtx_gen.h`) or add it as an extra
   (`tools/t3d/gen_vtx_extra.sh rsp_hle/t3d_vtx_extra_gen.h 12=e14ff48.elf 11=bdcd946.elf ...`,
   build with `T3D_VTX_EXTRA=1`, ~43 KB .text each). Verify with `FF7_VTXVERIFY=1` (0 mismatches).
4. Delete `rsp_hle/*.o` (the Makefile has no header dependencies) and rebuild.

## Full survey

`tools/t3d/t3d_survey_build.sh <tiny3d clone> <N64_INST> <outdir> [commits]` assembles the
overlay of every tiny3d commit that changed `rsp_tiny3d.S`; `t3d_variants.py` over all of them
regenerates the table from scratch (classes numbered by first-seen date).

# Release tooling (v002, v003)

Copies of the scripts used for release-v002 (`/home/tim/gc-port/ff7/work/release-v002/`). No ROMs, discs or art here.

- `make_ff7_gc_disc_v002.sh` - one N64 ROM in, GameCube ISO out (`--fps ROM.z64 OUT.iso`). Finds its DOL, disc builder
  and thumbnails next to itself (release-v002 layout `dols/ bin/ art/`) or at the fixed release-v002 path.
- `build_gc_iso.py`, `gamecube-apploader.c/.ld` - disc image builder (DOL + flat FST, minimal apploader built with devkitPPC).
- `gen_thumbs_5to8.py` - 64x64 RGB565 menu thumbnails for slots 5-8 from the owner's menu art.
- `run_menu_disc.sh` - boots a menu disc in headless Dolphin under the shared bench lock with a scripted pad, saves
  640x480 shots, the log and an optional MP4.
- `regress.sh` - per-ROM Core=1 regression (autoboot test discs via work/bin/run_rom_test_locked.sh, FPS counter on).
- `fps_strip.py` - extracts the green FPS/VI counter from captures into one readable strip.

v003 (`/home/tim/gc-port/ff7/work/release-v003/`):
- `make_ff7_gc_disc_v003.sh` - same interface and checks as v002; default DOL `dols/ff7-release_v725.dol`, falls back to the
  fixed release-v003 path.
- `build_dol.sh VER release|diag` - clean build in wt-release, copies DOL/ELF/map to release-v003/dols, appends DOLS.txt.
- `build_hw_disc.sh DOL OUT.iso` - the 8-part hardware test disc (same parts as v002), Core=1, FPS on.
- `diag_runs.sh "VER ROM"...` - autoboot runs with Audio=1 (Dolphin DSP volume 0) for FF7_DIAG AUDIO/T3D/MEM logs.
- `audio_ratio.py LOG...` - AI DMA real-time ratio from FF7_DIAG AUDIO lines (audio-v001 method).
- `disc_runs_v003.sh` - menu disc proof: launch 05 (+clip), X+Y from part 8 and relaunch, skeleton (+clip), animation.

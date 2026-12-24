# Release tooling (v002)

Copies of the scripts used for release-v002 (`/home/tim/gc-port/ff7/work/release-v002/`). No ROMs, discs or art here.

- `make_ff7_gc_disc_v002.sh` - one N64 ROM in, GameCube ISO out (`--fps ROM.z64 OUT.iso`). Finds its DOL, disc builder
  and thumbnails next to itself (release-v002 layout `dols/ bin/ art/`) or at the fixed release-v002 path.
- `build_gc_iso.py`, `gamecube-apploader.c/.ld` - disc image builder (DOL + flat FST, minimal apploader built with devkitPPC).
- `gen_thumbs_5to8.py` - 64x64 RGB565 menu thumbnails for slots 5-8 from the owner's menu art.
- `run_menu_disc.sh` - boots a menu disc in headless Dolphin under the shared bench lock with a scripted pad, saves
  640x480 shots, the log and an optional MP4.
- `regress.sh` - per-ROM Core=1 regression (autoboot test discs via work/bin/run_rom_test_locked.sh, FPS counter on).
- `fps_strip.py` - extracts the green FPS/VI counter from captures into one readable strip.

#!/usr/bin/env bash
# build_hw_disc.sh DOL OUT.iso : the 8-part hardware test disc (same parts as v002), Core=1, FPS on
W=/home/tim/gc-port/ff7/work; S=$W/scenes-v001/roms; R=$W/release-v003
exec $R/make_ff7_gc_disc_v003.sh --allow-small-test-roms --fps --core 1 --dol "$1" --title "02 RDPQ Demo" \
  --part "2=$W/roms/04_t3d_00_quad.z64@04 Tiny3D Quad" --part "3=$W/roms/05_t3d_01_model.z64@05 Tiny3D Model" \
  --part "4=$S/10_t3d_07_skeleton.z64@10 Tiny3D Skeleton" --part "5=$S/11_t3d_08_animation.z64@11 Tiny3D Animation" \
  --part "6=$W/roms/06_mixertest.z64@06 Mixer Test" --part "7=$W/roms/07_ram8mb_rom64mb.z64@07 8MB RAM / 64MB ROM" \
  --part "8=$S/18_joypadtest.z64@18 Joypad Test" "$W/roms/02_rdpqdemo.z64" "$2"

#!/bin/bash
# t3d_survey_build.sh <tiny3d-clone> <libdragon N64_INST> <outdir> [commits...]
# Builds rsp_tiny3d.S (+ clipping) from each tiny3d commit that changed the generated ucode, against the given libdragon.
set -u
T3D=$1; export N64_INST=$2; OUT=$3; shift 3
CC=$N64_INST/bin/mips64-elf-gcc; OC=$N64_INST/bin/mips64-elf-objcopy; NM=$N64_INST/bin/mips64-elf-nm
mkdir -p "$OUT"
COMMITS=("$@"); [ ${#COMMITS[@]} -eq 0 ] && mapfile -t COMMITS < <(git -C "$T3D" log --format=%h -- src/t3d/rsp/rsp_tiny3d.S)
for c in "${COMMITS[@]}"; do
  d=$(mktemp -d /home/tim/gc-port/ff7/work/tmp/t3ds.XXXXXX)
  git -C "$T3D" archive "$c" src/t3d/rsp | tar -x -C "$d"
  for u in rsp_tiny3d rsp_tiny3d_clipping; do
    [ -f "$d/src/t3d/rsp/$u.S" ] || continue
    if $CC -march=mips1 -mabi=32 ${FATAL--Wa,--fatal-warnings} -I$N64_INST/include -I"$d/src/t3d/rsp" -L$N64_INST/mips64-elf/lib -nostartfiles -Wl,-Trsp.ld -Wl,--gc-sections -o "$OUT/${c}_$u.elf" "$d/src/t3d/rsp/$u.S" 2>"$OUT/${c}_$u.err"; then
      $OC -O binary -j .text "$OUT/${c}_$u.elf" "$OUT/${c}_$u.text.bin"
      $OC -O binary -j .data "$OUT/${c}_$u.elf" "$OUT/${c}_$u.data.bin"
      $NM -n "$OUT/${c}_$u.elf" > "$OUT/${c}_$u.sym"; rm -f "$OUT/${c}_$u.err"; echo "$c $u ok"
    else echo "$c $u FAIL $(head -c 200 $OUT/${c}_$u.err | tr '\n' ' ')"; fi
  done
  rm -rf "$d"
done

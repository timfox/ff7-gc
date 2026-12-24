#!/usr/bin/env bash
# regress.sh DOL TAGSUFFIX OUTDIR [ROM...]: run each test ROM on Core=1 with the FPS counter (cfg FPS=1),
# screenshot after WAIT (env, default 30) s, cropped to the 640x480 game area. Skips ROMs already captured.
W=/home/tim/gc-port/ff7/work
DOL="$1"; SUF="$2"; OUT="$3"; shift 3
mkdir -p "$OUT"
ROMS=("$@")
[[ ${#ROMS[@]} -gt 0 ]] || ROMS=($W/roms/*.z64 $W/scenes-v001/roms/*.z64)
for r in "${ROMS[@]}"; do
  b=$(basename "$r" .z64); t="${b}_${SUF}"
  [[ -f "$OUT/$t.png" ]] && continue
  res=$($W/bin/run_rom_test_locked.sh --dol "$DOL" --rom "$r" --core 1 --wait "${WAIT:-30}" --tag "$t" --outdir "$OUT" --cfg "FPS=1")
  convert "$OUT/$t.full.png" -crop 640x480+0+0 +repage "$OUT/$t.png" && rm -f "$OUT/$t.full.png"
  run=$(echo "$res" | sed -n 's/^run=\([^ ]*\).*/\1/p'); [[ -n "$run" && "$run" == $W/tmp/run.* ]] && rm -rf "$run"
  echo "$(date +%T) done $t"
done

#!/usr/bin/env bash
# diag_runs.sh "VER ROM" ... : autoboot each ROM on Core=1 with FPS=1 Audio=1 (Dolphin DSP volume 0), keep log + crop
R=/home/tim/gc-port/ff7/work/release-v003; W=/home/tim/gc-port/ff7/work; D=$R/captures/diag; mkdir -p "$D"
for spec in "$@"; do
  set -- $spec; v="${1:?}"; rom="${2:?}"; b="$(basename "$rom" .z64)"; t="${b}_v${v}_audio"
  res=$($W/bin/run_rom_test_locked.sh --dol $R/dols/ff7-release_v$v.dol --rom "$rom" --core 1 --wait "${WAIT:-40}" --tag "$t" --outdir "$D" --cfg "FPS=1" --cfg "Audio=1")
  run=$(echo "$res" | sed -n 's/^run=\([^ ]*\).*/\1/p'); [[ -n "$run" && "$run" == $W/tmp/run.* ]] && rm -rf -- "$run"
  convert "$D/$t.full.png" -crop 640x480+0+0 +repage "$D/$t.png" && rm -f -- "$D/$t.full.png"
  echo "$(date +%T) done $t"
done

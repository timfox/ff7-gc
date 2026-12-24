#!/bin/bash
# Regenerate rsp_hle/ff7_ovl_gen.h (native libdragon audio RSP overlays, see rsp_hle/ff7_ovl.h).
# usage: gen_audio_ovl.sh LIBDRAGON_BUILD_DIR   (libdragon's build/ tree with audio/rsp_*.elf)
# needs mips64-elf-objcopy on PATH (or OBJCOPY=...). Extra args go to every gen_ovl.py call (e.g. --inline).
set -e
B=$1/audio; shift
D=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
G="python3 $D/tools/ff7/gen_ovl.py"
FFT=0x1740   # FFT_OVERLAY_FUNC in rsp_opus_imdct.S (sub-overlays are DMAd there per FFT step)
$G $B/rsp_mixer.elf $T/1.h mix "$@"
$G $B/rsp_opus_imdct.elf $T/2.h imdct --hi $FFT "$@"
i=3; for s in bfly2 bfly3 bfly4 bfly4m1 bfly5 prerot postrot; do X=; [ $s = prerot ] && X=$PREROT_ARGS; $G $B/rsp_opus_fft_$s.elf $T/$i.h $s --load $FFT $X "$@"; i=$((i+1)); done
cat $T/[1-9].h > $D/rsp_hle/ff7_ovl_gen.h

#!/bin/bash
# build_dol.sh <version> <release|diag>  -> release-v003/dols/ff7-release_v<version>.dol (+.elf, .elf.map)
set -e
V=$1; T=$2; R=/home/tim/gc-port/ff7/work/release-v003; WT=/home/tim/gc-port/ff7/wt-release
D=$R/dols/ff7-release_v$V
[ -e $D.dol ] && { echo "exists: $D.dol"; exit 1; }
M=/home/tim/gc-port/ff7/work/bin/ff7-make-wt.sh
$M $WT glN64 clean >/dev/null 2>&1 || true
if [ "$T" = diag ]; then $M $WT glN64 FF7_DIAG=1 FF7_SHOWFPS=1 > $R/build_v$V.log 2>&1
else $M $WT glN64 > $R/build_v$V.log 2>&1; fi
cp $WT/cube64-glN64-exp.dol $D.dol; cp $WT/cube64-glN64-exp.elf $D.elf; cp $WT/cube64-glN64-exp.elf.map $D.elf.map
echo "v$V $T $(git -C $WT rev-parse --short HEAD) $(sha1sum < $D.dol | cut -c1-40) bss_end=$(grep -m1 'PROVIDE (__bss_end' $D.elf.map | awk '{print $1}')" | tee -a $R/dols/DOLS.txt

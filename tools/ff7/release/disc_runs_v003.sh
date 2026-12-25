#!/usr/bin/env bash
# v003 hardware disc proof in headless Dolphin (run_menu_disc.sh: flock, xvfb, DSP volume 0, analytics off, DumpTextures off)
R=/home/tim/gc-port/ff7/work/release-v003; cd $R; M=bin/run_menu_disc.sh; ISO=$R/isos/ff7_hw_test_v003.iso; C=$R/captures
DOWN7="D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:2"
BACK3="D_UP/0.15:1,D_UP/0.15:1,D_UP/0.15:1,D_UP/0.15:1,D_UP/0.15:2"
$M --iso $ISO --out $C/v003_launch05 --wait 30 --clip 45 --clip-at 1 --pad "WAIT:3,D_DOWN/0.15:2,D_DOWN/0.15:2,A/0.15:15,WAIT:15,WAIT:10,WAIT:5"; echo "$(date +%T) launch05"
$M --iso $ISO --out $C/v003_xy --wait 30 --pad "$DOWN7,A/0.15:15,A/0.5:3,X+Y/0.6:5,WAIT:3,A/0.15:5,WAIT:3,$BACK3,A/0.15:20,WAIT:10"; echo "$(date +%T) xy"
$M --iso $ISO --out $C/v003_skeleton --wait 30 --clip 40 --clip-at 1 --pad "D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:2,A/0.15:15,WAIT:15,WAIT:10"; echo "$(date +%T) skeleton"
$M --iso $ISO --out $C/v003_animation --wait 30 --pad "D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:1,D_DOWN/0.15:2,A/0.15:15,WAIT:15,WAIT:10"; echo "$(date +%T) animation"

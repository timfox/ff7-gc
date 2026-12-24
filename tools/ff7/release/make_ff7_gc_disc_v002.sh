#!/usr/bin/env bash
# make_ff7_gc_disc_v002.sh - build a bootable GameCube disc image (.iso) with the FF7-style launcher menu
# and your own N64 ROM(s). The disc boots on a modded GameCube (Swiss from SD, or burned DVD) and in Dolphin.
#
#   make_ff7_gc_disc_v002.sh [options] ROM.z64 OUT.iso
#   example: make_ff7_gc_disc_v002.sh --fps ROM.z64 OUT.iso
#
#   ROM.z64     your N64 ROM (big-endian .z64; byte-swapped .v64 / little-endian .n64 are converted).
#               It becomes "Part 1" in the menu. Size must be 1-64 MB.
#   OUT.iso     the disc image to write (not overwritten unless --force).
#
# Options:
#   --part N=ROM[@Title]  add another ROM as Part N (N = 2..8); same checks as ROM.z64
#   --title TEXT          menu title for Part 1 (default: the name in the ROM header)
#   --fps                 show the on-screen FPS / VI counter in game (writes "FPS = 1" to ff7/settings.cfg)
#   --core N              CPU core: 1 = dynarec (default), 2 = pure interpreter, 0 = cached interpreter
#   --dol FILE            emulator DOL to put on the disc (default: the release DOL below)
#   --force               overwrite OUT.iso if it exists
#   --allow-small-test-roms  accept ROMs down to 64 KB (small homebrew test ROMs for the hardware test disc only;
#                         without it anything under 1 MB is rejected)
#   -h, --help            this text
#
# Exit codes: 0 ok, 1 usage, 2 bad ROM (missing/unreadable/wrong size/not N64), 3 output problem, 4 build failure.
# The disc contains only the emulator, the menu art and the ROMs you pass in. Do not share discs that contain ROMs.
set -euo pipefail

# Helper files are looked up next to this script first (release-v002 layout: dols/, bin/, art/), then at the
# fixed release-v002 location on this machine, so a copy of this script works from any folder.
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
REL_ABS=/home/tim/gc-port/ff7/work/release-v002
WORK_ABS=/home/tim/gc-port/ff7/work
if [[ -f "$HERE/dols/ff7-release_v715.dol" && -f "$HERE/bin/build_gc_iso.py" ]]; then REL="$HERE"; else REL="$REL_ABS"; fi
if [[ -d "$(dirname "$REL")/menu-bg-v001/art" ]]; then WORK="$(dirname "$REL")"; else WORK="$WORK_ABS"; fi
DOL_DEFAULT="$REL/dols/ff7-release_v715.dol"
ISO_PY="$REL/bin/build_gc_iso.py"
ART="$WORK/menu-bg-v001/art"
THUMBS="$REL/art/thumbs-v001"
SOUND="$ART/ff7menu_select_v001.pcm"
MIN_SIZE=$((1024 * 1024))
MAX_SIZE=$((64 * 1024 * 1024))

die() { local code="$1"; shift; echo "make_ff7_gc_disc_v002: error: $*" >&2; exit "$code"; }
usage() { sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; }

FPS=0; CORE=1; DOL="$DOL_DEFAULT"; FORCE=0; TITLE1=""
declare -A PART_ROM PART_TITLE
POS=()
while [[ $# -gt 0 ]]; do
	case "$1" in
		-h|--help) usage; exit 0;;
		--fps) FPS=1;;
		--force) FORCE=1;;
		--allow-small-test-roms) MIN_SIZE=$((64 * 1024));;
		--core) [[ $# -ge 2 ]] || die 1 "--core needs a value"; CORE="$2"; shift;;
		--dol) [[ $# -ge 2 ]] || die 1 "--dol needs a file"; DOL="$2"; shift;;
		--title) [[ $# -ge 2 ]] || die 1 "--title needs text"; TITLE1="$2"; shift;;
		--part)
			[[ $# -ge 2 ]] || die 1 "--part needs N=ROM[@Title]"
			spec="$2"; shift
			[[ "$spec" =~ ^([2-8])=(.+)$ ]] || die 1 "--part '$spec': expected N=ROM[@Title] with N from 2 to 8"
			n="${BASH_REMATCH[1]}"; rest="${BASH_REMATCH[2]}"
			[[ -z "${PART_ROM[$n]:-}" ]] || die 1 "Part $n given twice"
			if [[ "$rest" == *@* ]]; then PART_ROM[$n]="${rest%%@*}"; PART_TITLE[$n]="${rest#*@}"; else PART_ROM[$n]="$rest"; fi;;
		--) shift; POS+=("$@"); break;;
		-*) die 1 "unknown option '$1' (see --help)";;
		*) POS+=("$1");;
	esac
	shift
done
[[ ${#POS[@]} -eq 2 ]] || { usage >&2; die 1 "need exactly two arguments: ROM.z64 OUT.iso"; }
PART_ROM[1]="${POS[0]}"; PART_TITLE[1]="$TITLE1"; OUT="${POS[1]}"
[[ "$CORE" =~ ^[012]$ ]] || die 1 "--core must be 0, 1 or 2"

# ---- tools and bundled files
command -v python3 >/dev/null || die 4 "python3 not found"
[[ -f "$ISO_PY" ]] || die 4 "disc builder missing: $ISO_PY"
[[ -f "$DOL" && -r "$DOL" ]] || die 4 "emulator DOL missing or unreadable: $DOL"
[[ "$(head -c 4 "$DOL" | od -An -tx1 | tr -d ' \n')" != "7f454c46" ]] || die 4 "$DOL is an ELF, need a DOL"

# ---- ROM checks: exists, regular file, readable, 1-64 MB, N64 header magic
MIN_TXT="1 MB"; (( MIN_SIZE >= 1024 * 1024 )) || MIN_TXT="$((MIN_SIZE / 1024)) KB (test-ROM mode)"
rom_magic() { head -c 4 -- "$1" | od -An -tx1 | tr -d ' \n'; }
check_rom() {  # $1 label, $2 path -> prints the byte order (z64|v64|n64)
	local label="$1" p="$2" size magic
	[[ -e "$p" ]] || die 2 "$label: file not found: $p"
	[[ -f "$p" ]] || die 2 "$label: not a regular file: $p"
	[[ -r "$p" ]] || die 2 "$label: file is not readable (check permissions): $p"
	size=$(stat -L -c %s -- "$p") || die 2 "$label: cannot read the size of $p"
	(( size >= MIN_SIZE )) || die 2 "$label: file is too small ($size bytes): an N64 ROM is $MIN_TXT to 64 MB: $p"
	(( size <= MAX_SIZE )) || die 2 "$label: file is too large ($size bytes): an N64 ROM is 1 MB to 64 MB: $p"
	magic=$(rom_magic "$p") || die 2 "$label: cannot read $p"
	case "$magic" in
		80371240) echo z64;;
		37804012) echo v64;;
		40123780) echo n64;;
		*) die 2 "$label: not an N64 ROM (header bytes ${magic:-none}, expected 80371240 for .z64): $p";;
	esac
}
declare -A PART_FMT
for n in 1 2 3 4 5 6 7 8; do
	[[ -n "${PART_ROM[$n]:-}" ]] || continue
	fmt=$(check_rom "Part $n ROM" "${PART_ROM[$n]}") || exit 2
	PART_FMT[$n]="$fmt"
done

# ---- output checks
OUT_DIR="$(dirname -- "$OUT")"
[[ -d "$OUT_DIR" ]] || die 3 "output folder does not exist: $OUT_DIR"
[[ -w "$OUT_DIR" ]] || die 3 "output folder is not writable: $OUT_DIR"
OUT_ABS="$(readlink -m -- "$OUT")"
for n in "${!PART_ROM[@]}"; do
	[[ "$(readlink -m -- "${PART_ROM[$n]}")" != "$OUT_ABS" ]] || die 3 "output would overwrite the Part $n ROM: $OUT"
done
[[ ! -e "$OUT" || "$FORCE" -eq 1 ]] || die 3 "$OUT already exists (use --force to replace it)"
[[ ! -d "$OUT" ]] || die 3 "output is a folder: $OUT"

# ---- staging: convert byte-swapped ROMs to .z64, default titles from the ROM header
TMP="$(mktemp -d "$OUT_DIR/.ff7disc.XXXXXX")" || die 3 "cannot create a temp folder in $OUT_DIR"
trap 'rm -rf "$TMP"' EXIT
header_name() {  # internal name, header bytes 0x20..0x33 of a .z64, printable ASCII only
	dd if="$1" bs=1 skip=32 count=20 status=none | tr -c ' -~' ' ' | sed 's/  */ /g; s/^ //; s/ $//'
}
ARGS=(--dol "$DOL" --out "$TMP/disc.iso" --id FF7G01 --name "FF7 N64 GameCube disc")
PARTS_TXT=""
for n in 1 2 3 4 5 6 7 8; do
	[[ -n "${PART_ROM[$n]:-}" ]] || continue
	src="${PART_ROM[$n]}"
	case "${PART_FMT[$n]}" in
		z64) z="$src";;
		v64) z="$TMP/part$n.z64"; python3 -I -c 'import sys
d=bytearray(open(sys.argv[1],"rb").read()); d[0::2],d[1::2]=d[1::2],d[0::2]; open(sys.argv[2],"wb").write(d)' "$src" "$z";;
		n64) z="$TMP/part$n.z64"; python3 -I -c 'import sys
d=bytearray(open(sys.argv[1],"rb").read()); n=len(d)//4*4
a=bytes(d[:n]); b=bytearray(n); b[0::4]=a[3::4]; b[1::4]=a[2::4]; b[2::4]=a[1::4]; b[3::4]=a[0::4]; d[:n]=b
open(sys.argv[2],"wb").write(d)' "$src" "$z";;
	esac
	[[ "$(rom_magic "$z")" == 80371240 ]] || die 4 "Part $n: byte-order conversion failed"
	t="${PART_TITLE[$n]:-}"; [[ -n "$t" ]] || t="$(header_name "$z")"; [[ -n "$t" ]] || t="$(basename -- "$src")"
	t="$(printf '%s' "$t" | tr -d '\r\n=' | cut -c1-38)"
	ARGS+=(--file "ff7/part$n.z64=$z")
	PARTS_TXT+="part$n=$t\n"
	echo "Part $n: $src (${PART_FMT[$n]}, $(stat -L -c %s -- "$src") bytes) title '$t'"
done
SETTINGS="Core = $CORE\n"; [[ "$FPS" -eq 0 ]] || SETTINGS+="FPS = 1\n"
ARGS+=(--text "ff7/parts.txt=$PARTS_TXT" --text "ff7/settings.cfg=$SETTINGS")

# ---- menu art: ten backgrounds (03/06/09 reframed), thumbnails 1-8, cursor sound. Missing art = plain menu.
for i in 01 02 03 04 05 06 07 08 09 10; do
	case $i in
		03) f="$ART/rgb565-reframe-v003/bg03_barrett_reframe_v003.tpl";;
		06) f="$ART/rgb565-reframe-v003/bg06_cid_reframe_v003.tpl";;
		09) f="$ART/rgb565-reframe-v003/bg09_yuffie_reframe_v003.tpl";;
		*) f="$(ls "$ART"/rgb565-v001/bg${i}_*.tpl 2>/dev/null | head -1)";;
	esac
	if [[ -n "$f" && -f "$f" ]]; then ARGS+=(--file "menubg_bg$i.tpl=$f"); else echo "warning: background $i not found, skipped" >&2; fi
done
for i in 01 02 03 04 05 06 07 08; do
	[[ ! -f "$THUMBS/ff7menu_th$i.tpl" ]] || ARGS+=(--file "ff7menu_th$i.tpl=$THUMBS/ff7menu_th$i.tpl")
done
if [[ -f "$SOUND" ]]; then ARGS+=(--file "ff7menu_select.pcm=$SOUND"); else echo "warning: menu sound not found, menu will be silent" >&2; fi

# ---- build
DEVKITPRO="${DEVKITPRO:-$WORK/deps/dkp}" python3 -I "$ISO_PY" "${ARGS[@]}" >"$TMP/build.log" 2>&1 || { cat "$TMP/build.log" >&2; die 4 "disc build failed"; }
mv -f -- "$TMP/disc.iso" "$OUT"
echo "OK: $OUT ($(stat -c %s -- "$OUT") bytes, disc ID FF7G01, Core=$CORE, FPS counter $([[ $FPS -eq 1 ]] && echo on || echo off))"

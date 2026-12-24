#!/usr/bin/env bash
# Boot a menu disc (ISO) in headless Dolphin under the shared bench lock and drive the menu with a scripted pad.
#   run_menu_disc.sh --iso X.iso --out DIR/TAG [--wait SEC] [--pad STEPS] [--clip SECS] [--clip-at N]
# STEPS: comma list. BUTTON:SEC presses (A B X Y Z L R START D_UP D_DOWN D_LEFT D_RIGHT, chords with +, BUTTON/HOLD
# holds HOLD s), then waits SEC and saves TAG-NN.png. @REGEX#N:SEC waits (max 300 s) until REGEX matched N log lines.
# WAIT:SEC just waits and shoots. --clip SECS records the 640x480 game area to TAG.mp4 starting before step --clip-at
# (default 1). Saves TAG-00.png after --wait, TAG.log (Dolphin log incl. OSReport).
# Dolphin settings forced: DSP.Volume=0, Analytics off, DumpTextures=False, no panic dialogs.
set -uo pipefail
W=/home/tim/gc-port/ff7/work
ISO=""; OUT=""; WAIT=20; PAD=""; CLIP=0; CLIPAT=1
while [[ $# -gt 0 ]]; do
	case "$1" in
		--iso) ISO="$(readlink -f "$2")"; shift;;
		--out) OUT="$(readlink -m "$2")"; shift;;
		--wait) WAIT="$2"; shift;;
		--pad) PAD="$2"; shift;;
		--clip) CLIP="$2"; shift;;
		--clip-at) CLIPAT="$2"; shift;;
		*) echo "unknown arg $1" >&2; exit 2;;
	esac; shift
done
[[ -f "$ISO" && -n "$OUT" ]] || { echo "need --iso and --out" >&2; exit 2; }
mkdir -p "$(dirname "$OUT")" "$W/tmp"
U="$(mktemp -d "$W/tmp/menurun.XXXXXX")"
mkdir -p "$U/Logs" "$U/Config" "$U/Pipes"
cat > "$U/Config/Logger.ini" <<'INI'
[Logs]
BOOT = True
OSREPORT = True
OSREPORT_HLE = True
[Options]
Verbosity = 3
WriteToConsole = False
WriteToFile = True
WriteToWindow = False
INI
printf '[Analytics]\nEnabled = False\nPermissionAsked = True\n[Interface]\nUsePanicHandlers = False\nConfirmStop = False\n[DSP]\nVolume = 0\n[Core]\nSIDevice0 = 6\n[Input]\nBackgroundInput = True\n' > "$U/Config/Dolphin.ini"
printf '[Settings]\nBackend = OGL\nDumpFrames = False\nDumpTextures = False\n' > "$U/Config/GFX.ini"
mkfifo "$U/Pipes/gcpad"
{
	printf '[GCPad1]\nDevice = Pipe/0/gcpad\n'
	for b in A B X Y Z; do printf 'Buttons/%s = `Button %s`\n' "$b" "$b"; done
	printf 'Buttons/Start = `Button START`\n'
	for t in L R; do printf 'Triggers/%s = `Button %s`\n' "$t" "$t"; done
	for d in Up:UP Down:DOWN Left:LEFT Right:RIGHT; do printf 'D-Pad/%s = `Button D_%s`\n' "${d%:*}" "${d#*:}"; done
} > "$U/Config/GCPadNew.ini"
export ISO U OUT WAIT PAD CLIP CLIPAT W
flock -x "$W/dolphin_bench.lock" timeout 1500 xvfb-run -a -s "-screen 0 1280x960x24" bash -c '
	exec 3<>"$U/Pipes/gcpad"
	flatpak run --filesystem="$W" org.DolphinEmu.dolphin-emu -u "$U" -e "$ISO" \
		-C Dolphin.DSP.Volume=0 -C Dolphin.Analytics.Enabled=False -C Dolphin.Analytics.PermissionAsked=True \
		-C GFX.Settings.DumpTextures=False >"$U/stdout.log" 2>&1 &
	P=$!
	sleep "$WAIT"; import -window root -crop 640x480+0+0 "$OUT-00.png"
	C=""; i=0
	set -f
	for step in ${PAD//,/ }; do
		i=$((i+1))
		if [[ "$CLIP" -gt 0 && "$i" -eq "$CLIPAT" ]]; then
			ffmpeg -nostdin -loglevel error -y -f x11grab -framerate 30 -video_size 640x480 -i "$DISPLAY+0,0" \
				-t "$CLIP" -c:v libx264 -crf 23 -pix_fmt yuv420p "$OUT.mp4" & C=$!
		fi
		b="${step%:*}"
		if [[ "$b" == @* ]]; then
			re="${b#@}"; n="${re##*#}"; re="${re%#*}"
			for ((t = 0; t < 300; t++)); do
				(( $(grep -acE -e "$re" "$U/Logs/dolphin.log" 2>/dev/null || true) >= n )) && break
				sleep 1
			done
			(( t < 300 )) || echo "warning: $b not seen in 300 s" | tee -a "$U/stdout.log" >&2
		elif [[ "$b" != WAIT ]]; then
			h=0.4; [[ "$b" != */* ]] || { h="${b#*/}"; b="${b%/*}"; }
			for bb in ${b//+/ }; do echo "PRESS $bb" >&3; done; sleep "$h"; for bb in ${b//+/ }; do echo "RELEASE $bb" >&3; done
		fi
		sleep "${step##*:}"; import -window root -crop 640x480+0+0 "$OUT-$(printf %02d $i).png"
	done
	[[ -z "$C" ]] || wait $C || echo "warning: clip not recorded" >&2
	kill $P 2>/dev/null; sleep 2; kill -9 $P 2>/dev/null; pkill -f "dolphin-emu -u $U" 2>/dev/null; true'
cp "$U/Logs/dolphin.log" "$OUT.log" 2>/dev/null || cp "$U/stdout.log" "$OUT.log"
echo "shots: $OUT-NN.png  log: $OUT.log  user: $U"

#!/bin/bash
# Timed native Linux run for evidence (experimental; WSLg or X11 desktop).
#   run_timed.sh <d3d11|gl|sw> <seconds> <out_dir> [event ...]
# Events, applied in order, are "T:key:NAME" (xdotool key at T seconds) and
# "T:dump:N" (dump frames from T for N seconds via RECOMP_FB_DUMP_FLIPS) and
# "T:rec:N" (gl only: record the back-end stream to $out/stream.bin from the
# first flip after T for N seconds, at most REC_FLIPS flips (default 4); see
# platform/linux/backend_recorder.cpp) and "T:shot:NAME" (window capture,
# including the F1 menu, to $out/NAME.png) and "T:pad:HEX/MS,..." (controller
# presses for the F1 menu through PUNISHER_MENU_PAD_LIVE), "T:live:BUTTON:MS,..."
# (game pad input through RECOMP_PAD_LIVE) and "T:touch:FILE".
# The window stays at scale 1 (640x480). Run from the build tree root
# (private/extracted must resolve). Saves start empty unless SAVES is set.
set -u
mode=$1; seconds=$2; out=$3; shift 3
mkdir -p "$out"
saves=${SAVES:-$out/saves}; mkdir -p "$saves"
export PUNISHER_SAVE_DIR="$saves" RECOMP_PB_EXEC=1 RECOMP_AC97_READY=1
export RECOMP_FB_WINDOW=1 RECOMP_WINDOW_SCALE=1 RECOMP_KEYBOARD=1 SDL_VIDEODRIVER=x11
export RECOMP_FB_DUMP="$out/frame_" RECOMP_FB_DUMP_FLIPS="$out/dumping"
: > "$out/menu_pad.txt"; export PUNISHER_MENU_PAD_LIVE="$out/menu_pad.txt"
: > "$out/pad_live.txt"; export RECOMP_PAD_LIVE="$out/pad_live.txt"
if [ "$mode" = d3d11 ]; then
  # The Windows D3D11 renderer on DXVK-native (docs/LINUX_DXVK.md).
  export PUNISHER_RENDERER=d3d11
elif [ "$mode" = sw ]; then
  export PUNISHER_RENDERER=software
elif [ "$mode" = gl ]; then
  export PUNISHER_RENDERER=gl
  export PUNISHER_BACKEND_RECORD="$out/stream.bin" PUNISHER_BACKEND_RECORD_TRIGGER="$out/recording" PUNISHER_BACKEND_RECORD_FLIPS=${REC_FLIPS:-4}
  # WSLg: Mesa's d3d12 driver on the discrete GPU (ignored elsewhere).
  if [ -e /dev/dxg ]; then export GALLIUM_DRIVER=${GALLIUM_DRIVER:-d3d12} MESA_D3D12_DEFAULT_ADAPTER_NAME=${MESA_D3D12_DEFAULT_ADAPTER_NAME:-NVIDIA}; fi
fi
start=$(date +%s.%N)
"${PUNISHER_LINUX_BIN:-./build/linux/punisher_linux}" > "$out/game.log" 2>&1 &
pid=$!
elapsed() { echo "$(date +%s.%N) - $start" | bc; }
wait_until() { while (( $(echo "$(elapsed) < $1" | bc) )); do sleep 0.2; kill -0 $pid 2>/dev/null || return 1; done; }
for ev in "$@"; do
  t=${ev%%:*}; rest=${ev#*:}; kind=${rest%%:*}; arg=${rest#*:}
  wait_until "$t" || break
  case $kind in
    key) # Focus the window, then real (XTEST) key events; SDL ignores the
         # synthetic ones "key --window" sends.
         win=$(xdotool search --name "^The Punisher" 2>/dev/null | tail -1)
         [ -n "$win" ] && xdotool windowactivate --sync "$win" key "$arg" 2>/dev/null
         echo "$(elapsed) key $arg" >> "$out/events.log" ;;
    rec) touch "$out/recording"; echo "$(elapsed) record start" >> "$out/events.log"
         sleep "$arg"; rm -f "$out/recording"; echo "$(elapsed) record window closed" >> "$out/events.log" ;;
    shot) win=$(xdotool search --name "^The Punisher" 2>/dev/null | tail -1)
          [ -n "$win" ] && import -window "$win" "$out/$arg.png" 2>/dev/null
          echo "$(elapsed) shot $arg" >> "$out/events.log" ;;
    live) # Game controller input through the framework's live pad file
          # (RECOMP_PAD_LIVE, as private test harnesses use on Windows):
          # "button:ms" items separated by commas, e.g. live:a:300,down:150.
          for item in ${arg//,/ }; do echo "$item" >> "$out/pad_live.txt"; done
          echo "$(elapsed) live $arg" >> "$out/events.log" ;;
    touch) touch "$arg"; echo "$(elapsed) touch $arg" >> "$out/events.log" ;;
    pad) # Controller presses for the F1 menu (PUNISHER_MENU_PAD_LIVE, shared test
         # hook): "hex/ms" items separated by commas, e.g. pad:30/300,1000/200.
         for item in ${arg//,/ }; do echo "${item%/*} ${item#*/}" >> "$out/menu_pad.txt"; done
         echo "$(elapsed) pad $arg" >> "$out/events.log" ;;
    dump) touch "$out/dumping"; echo "$(elapsed) dump start" >> "$out/events.log"
          sleep "$arg"; rm -f "$out/dumping"; echo "$(elapsed) dump stop" >> "$out/events.log" ;;
  esac
done
wait_until "$seconds"
kill -TERM $pid 2>/dev/null; sleep 2; kill -KILL $pid 2>/dev/null
wait $pid 2>/dev/null
echo "exit after $(elapsed)s" >> "$out/events.log"
grep -c "STOP\|CRASH\|UNRESOLVED\|UNIMPL" "$out/game.log" | sed 's/^/fault_lines=/' >> "$out/events.log"

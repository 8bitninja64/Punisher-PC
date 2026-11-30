#!/bin/bash
# Linux counterpart of the Windows mission harness (private levels.sh): one
# fresh process per mission from a copy of the checkpoint saves, the game's own
# unlock_all (PUNISHER_TEST_UNLOCK_ALL), War Zone -> mission i -> Start, skip
# the intro, move and fire, captures. Renderer and settings come from the
# environment (export the launcher's --check settings first).
#   levels_linux.sh <mode d3d11|gl> <saves_dir> <out_root> <mission>...
# Timings are generous for software Vulkan (lavapipe) under WSL.
set -u
mode=$1; saves=$2; root=$3; shift 3
here="$(cd "$(dirname "$0")" && pwd)"
for i in "$@"; do
  out="$root/mission_$(printf %02d "$i")"; rm -rf "$out"; mkdir -p "$out"
  cp -r "$saves" "$out/saves"
  trig="$out/unlock.trigger"; export PUNISHER_TEST_UNLOCK_ALL="$trig"
  # The checkpoint saves leave the War Zone cursor on Crackhouse (mission 0) and
  # hold an autosave of another mission: the game then asks before starting a
  # new one, with No selected (left, then A, accepts).
  downs=""; t=53; for d in $(seq 1 "$i"); do downs="$downs $t:live:down:150"; t=$((t + 1)); done
  SAVES="$out/saves" bash "$here/run_timed.sh" "$mode" 330 "$out"     25:live:start:300 30:live:start:300 35:live:a:300 40:live:a:300 45:touch:"$trig"     49:live:a:300 $downs     $((t + 2)):shot:list $((t + 4)):live:a:300 $((t + 8)):live:left:200 $((t + 10)):live:a:300     $((t + 16)):shot:briefing $((t + 20)):live:a:300     $((t + 96)):live:a:300 $((t + 106)):live:a:300 $((t + 116)):shot:start     $((t + 120)):live:lup:2000:100,rright:700:60,rt:200,lup:1500:100,rleft:1200:60,rt:200     $((t + 160)):shot:play1 $((t + 200)):shot:play2 >/dev/null 2>&1
  rm -rf "$out/saves"
  echo "mission $i: $(tail -n 1 "$out/events.log") $(grep -c "TEST UNLOCK ALL" "$out/game.log") unlock"
done

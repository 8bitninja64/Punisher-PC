# Every mission, not just the checkpoint (2026-11-28)

Until now almost every measurement used the same two scenes: the paused checkpoint
and its scripted active workload. This survey runs all missions.

## How

`private/test_evidence/levels_01/levels.sh PREFIX "first last" [ENV]` does the
following for each mission, in a fresh process:

1. Boots a copy of the user's save (`private/test_evidence/garage_01/saves`) with the
   launcher's defaults (`play_env.json` is `play_native.py --check`).
2. Loads the profile.
3. Touches a trigger file. With `PUNISHER_TEST_UNLOCK_ALL=<file>`, a test-only entry
   hook in `src/probe_audio_capture.c` then runs the game's own `unlock_all`
   debug-console handler (0x000B8D70) once, on the game thread. This happens only on
   the copy; the game marks such a session as unable to save progress.
4. Opens War Zone, moves to the mission's cursor index, and starts it.
5. Skips the intro.
6. Measures 900 frames of moving, looking and firing.
7. Takes shots, and scans the log for faults.

Castle's Apartment cannot be selected; the cursor skips it. So cursor index 8 is
Grand Nixon Island, and the later indices shift by one.

`start_shot.sh NAME INDEX [ENV]` only starts a mission and takes shots.

## Results (lv1_*, one run each, launcher defaults, game vsync on)

| Cursor | Mission | Mean ms | fps |
|---|---|---|---|
| 0 | Crackhouse | 14.93 | 67 |
| 1 | The Chop Shop | 24.76 | 40 |
| 2 | Lucky's Bar | 17.09 | 59 |
| 3 | Central Zoo | 15.63 | 64 |
| 4 | Grey's Funeral Home | 23.53 | 43 |
| 5 | Gnucci Estate | 15.08 | 66 |
| 6 | Pier 74 | 10.91 | 92 |
| 7 | The Igor Baltiysky | 14.92 | 67 |
| 8-9 | Grand Nixon Island (two runs) | 25.98 / 28.20 | 38 / 35 |
| 10 | Fisk Industries | 10.82 | 92 |
| 11 | Pier 74 Revisited | 17.21 | 58 |
| 12 | Meat Packing Plant | 12.00 | 83 |
| 13 | Stark Towers | 12.57 | 80 |
| 14 | The Takagi Building | 14.00 | 71 |
| 15 | Ryker's Island | 10.24 | 98 |

**Health.** All missions load and play their opening with no fault lines, no
RunPushBuffer return corrections and no crash.

**Variance.** One run per level is not enough. A later Grand Nixon Island run took
18.55 ms (54 fps) on the same route; the scene state (enemies, effects) differs from
run to run. Comparisons therefore use paired, repeated runs on several missions
(below).

## Findings

**Dark player at The Chop Shop start.** The player is nearly black at the spawn point,
then lit normally after moving. The same image appears with:
- GPU fixed-function off (`PUNISHER_RESIDENT_FIXED=0`, CPU lighting);
- vertex programs off;
- draw merging off.

Brightness is steady over a 0.3 s burst. The CPU and GPU lighting paths agree, so it
is the game's lighting of dark hair and leather in the shelf's shadow, not a renderer
path.

**Slow missions:**
- Grand Nixon Island (jungle);
- The Chop Shop (fog);
- Grey's Funeral Home (a crowd of about 30 people at the start).

At Grand Nixon Island the game thread waits about 60% of its time, so the pushbuffer
walk is the bound there. Its profile:
- program draws and their triangle lists (about 6% in `batch_triangles`, done twice
  per merged draw);
- texture lookups (`Renderer::sample`, `guard_texture`);
- method dispatch.

## Rejected: triangle-fast (private/test_evidence/trifast_01)

Copying triangle lists whole, and converting in the draw merger only for real merges, was tested with an AB/BA across 4 missions (ref,new,new,ref each, gate declared first). It was slower in 3 of 4 missions, so it was reverted.

| Mission | ref (ms) | new (ms) |
|---|---|---|
| The Chop Shop | 25.06, 25.63 | 26.68, 25.45 |
| Lucky's Bar | 18.02, 17.14 | 17.14, 17.64 |
| Grey's Funeral Home | 22.17, 23.68 | 31.46, 32.41 |
| Grand Nixon Island | 20.01, 21.24 | 21.53, 26.50 |

**Lead found in the same logs.** In Grey's Funeral Home about 490,000 merged batches per run (about 30%) are refused by the GPU paths and replayed draw by draw, in both arms. Those draws take the CPU transform even without merging. Next: find which check refuses them.

## Refused draws: lit with no lights (private/test_evidence/reject_01)

`RECOMP_REJECT_STATS=1` (patch fixed-no-lights) groups draws the resident paths refused by the state their checks read. In Grey's Funeral Home, 4.7 M draws per run (about 5,000 per frame, the crowd) were fixed-function draws with lighting on but SET_LIGHT_ENABLE_MASK 0. The admission check `!s_reg[0x3BC]` sent them all to the CPU transform. With no light, `fixed_function.hlsl` and `lit_color` both give the scene ambient plus the alpha rule, clamped.

`RECOMP_FIXED_NO_LIGHTS=1` admits them:
- refusals of that kind fell from 4.7 M to 11 k, and merge replays from 433 k to 28 k;
- the crowd renders identically (`levels_01/nolights_cmp.png`).

**Four-level AB/BA** (gate declared first, ref,new,new,ref; mean ms):

| Mission | ref | new | new/ref |
|---|---|---|---|
| The Chop Shop | 25.03, 23.92 | 25.20, 24.52 | 1.016 |
| Lucky's Bar | 17.15, 16.92 | 15.80, 15.84 | 0.929 |
| Grey's Funeral Home | 21.78, 21.61 | 20.07, 24.03 | 1.016 |
| Grand Nixon Island | 16.53, 17.69 | 15.26, 17.42 | 0.955 |

The median ratio is 0.986, and only 2 of 4 missions were faster, so it **failed** the gate and stays opt-in. Run-to-run spread inside one mission (Funeral Home 20.1 vs 24.0 ms) is as large as the effect.

## About the frame-rate counter

The title bar counts the game's flips per ~1 s window, so its number is accurate. It moves with scene cost: crowds, jungle, fog. Motion stays smooth because the game advances by elapsed time and the presenter follows the display refresh. Visible stutter would come from single long frames; p95 frame times in these runs stay around 20-30 ms.

## Upload ring (2026-11-29, ring_ab_01)

Profiling the three slowest missions led to the driver's DISCARD throttling on the submit thread. The geometry upload ring is now a default; it passed a four-mission AB/BA (median -5.7%, 4 of 4 faster). See docs/UPLOAD_RING.md.

Swizzled render-target tracking followed (swz_ab_01, median -9.7%, 4 of 4 faster); see docs/UPLOAD_RING.md.

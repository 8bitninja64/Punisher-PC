# GPU fog and the RunPushBuffer fixup throttle (2026-11-28)

Default in the launcher since 2026-11-28. These came from the user's playtest of the
garage level (The Chop Shop). It "needs a lot of work": very low frame rate, a black
player silhouette and false-colour characters.

## 1. GPU fog (PUNISHER_GPU_FOG=1)

**Cause.** Both resident GPU paths in the executor (programmable and fixed-function)
rejected any draw with fog enabled. Every draw in a fogged level therefore went
through the CPU transform/interpreter. In the garage that was about 3.7 million fixed
and 0.5 million program draws in one run, at 12-25 fps.

**Fix.**
- Framework patch `*-gpu-fog.patch` adds `nv2a_backend_set_gpu_fog(int)`. When a
  back end declares it, fogged draws stay on the resident paths, and
  `Nv2aRenderState` carries `fog_enable`, `fog_mode` and `fog_param[2]`
  (SET_FOG_ENABLE/MODE/PARAMS). Without it, behaviour is upstream.
- The D3D11 renderer passes the fog state in the resident cbuffer
  (`residentFog`; `program_state` grows to 48 bytes).
- `resident_geometry.hlsl` computes the executor's own `fog_factor()`:
  - EXP (0x800/0x802), EXP2 (0x801/0x803), otherwise linear;
  - abs for 0x802-0x804, NaN gives 1, clamp to 0..1.
- Its input is the same fog coordinate the CPU path uses:
  - `oFog.x` for vertex programs (resident_program.cpp wrapper);
  - 0 for fixed function, as in the executor's ffp_vertex.
- The coordinate is interpolated across clipped vertices like other attributes.

**Rollback:** `play_native.py --cpu-fog`.
**Receipt capability:** `gpu_fog`, which needs the patch hash plus the four renderer sources.

## 2. RunPushBuffer fixup throttle (PUNISHER_FIXUP_THROTTLE=40)

**Cause of the black player and false colours with vsync off.** XDK RunPushBuffer
defers the fixup of a busy static pushbuffer to software method 13, with a record in a
64-slot table (device+0x264) that it reuses without waiting. The runpb-return guard
already fixes the return address. The fixup *data* of a reused record still belonged to
a later run, and all 64 records were pending at times.

**Fix.** At each guest KickOff (sub_00323100, called from 0x00322F6C or 0x0032301B),
the host hook counts pending records (word 4 != 0xFFFFFFFF). Above 40, it waits until
the walk consumes them back to 40, or until GET==PUT, with a 250 ms cap.
- Measured: at most 14-17 new records per kick; max_pending 50-55 after the throttle;
  0 timeouts; 0 return corrections in all garage runs.
- `PUNISHER_FIXUP_THROTTLE=stats` only counts.

**Defaults.** The guard (RECOMP_PB_RUNPB_RETURN) and the throttle now run in every
mode, including vsync on, where one unguarded garage run hung in a pushbuffer FLOW
loop. `--no-runpb-guard` is the reference.

## Evidence (private/test_evidence/gpu_fog_01)

**Garage A/B v2.** Declared before running, in `garage_ab2.sh`:
- arms: vsync on, guard+throttle in both arms, 900 frames, same inputs;
- order: ref, new, new, ref, ref, new.

| arm | means (ms) | median |
|---|---|---|
| ref (CPU fog) | 48.76, 44.62, 49.18 | 48.76 |
| new (GPU fog) | 30.05, 32.24, 29.32 | 30.05 |

- Change: -38%, about 21 to 33 fps with the game's vsync wait.
- Every pair favours new. Gate passed.
- With vsync off, GPU fog runs the garage at 66-92 fps.

**Scene review.** `garage_vis.sh`; grid at `vsync_off_stress_01/gfvis_grid.png`. The
same route and the same three spots in both arms show:
- matching fog depth and lighting;
- a textured player;
- no false colours.

**Checkpoint non-regression AB/BA.** `gate.json`, `run_ab_active.py`; result in
`gf_active_result.json`.
- Setup: standard active workload, 900 frames, vsync on, guard+throttle in both arms,
  same exe 4e7c493f.
- Gate: mean at most +3%, p95 at most +5%.
- Result: median mean 17.89 to 17.60 ms (-1.6%); p95 22.35 to 21.89 ms (-2.0%).
  All six runs valid. Passed (non-regression only; no gain claimed).

**Default checks, with GPU fog and the throttle active in the logs.**
- ctest 107/107;
- f1_menu_check, runtime_check_default, widescreen_check: pass;
- launcher tests 33/33; benchmark tests 21/21.
- The throttle never waited in those short runs (max_pending 0).

# Exact decode hot paths (PUNISHER_DECODE_FAST) — 2026-11-27

Default in the launcher since decode_hot_paths_02 (`decode_fast_capability`);
`--decode-reference` is the rollback. The first active-gameplay AB/BA failed its
release-delay gate; the second, with the shader cache warm in both arms, passed every
gate.

## Finding (private/test_evidence/decode_profile_01)

Active workload, 900 frames, normal engine:
- The decode thread (the executor thread, which feeds the submit thread) used
  14.7 s of CPU in a 15.5 s window. The game thread used 8.9 s.
- The decode thread is therefore the frame-rate limit: about 58 fps.

Line-level samples (1,856 in total), with inlined frames resolved, showed these exact,
removable costs:

| Cost | Samples | Share |
|---|---|---|
| `std::vector::push_back` for each index in the indexed batch queues | about 68 | 3.7% |
| `isfinite` (MSVC calls the CRT's `fpclassify`): 36 checks per fixed-function vertex | about 62 | 3.3% |
| 16 KiB `memset` per programmable draw for vertex de-duplication | 24 | 1.3%, plus CRT memset time |
| Triangle-list setup, with the primitive and winding re-tested for each triangle | about 26 | 1.4% |
| `std::string` key of up to 2 KiB plus a `std::map` lookup for each program draw | about 30 | |

## Change

- **Framework patch 57z (decode-hot-paths)**:
  - `batch_finite()`: an exponent bit test instead of `isfinite`;
  - `batch_triangles()`: the primitive and winding decided once per batch;
  - colour and texcoord attribute selection hoisted out of the vertex loop;
  - program-batch vertex de-duplication uses epoch tags instead of clearing.
- **Renderer**:
  - a one-entry program cache in front of the map (validation and keying are
    skipped only for byte-identical programs);
  - bulk index append (`append_indices`).

Unset, every site runs its original form. `PUNISHER_DECODE_VERIFY=1` runs both forms
and stops (exit 92) on any difference in:
- finite tests;
- triangle lists;
- attribute selection;
- de-duplication;
- program cache identity.

## Evidence (private/test_evidence/decode_hot_paths_01)

- Exactness:
  - verify mode over a full active-workload session, including loading, ran
    with no mismatch (decode_verify_active_01);
  - ctest 107/107, and 107/107 again with PUNISHER_DECODE_VERIFY=1 (7 processes
    ran in verify mode).
- Gate declared first (gate.json); one executable, 4913c0df..., for both arms.
- **Checkpoint AB/BA (df_ckpt_ab_result.json): PASS.**
  - Median mean 13.91 -> 12.37 ms (-11.1%, about 72 -> 81 fps); p95 -9.4%.
  - Every pair favours the new arm; release delays 16 ms.
- **Active AB/BA (df_active_ab_result.json): FAIL (release_delay).**
  - Median mean 17.61 -> 17.07 ms (-3.1%); p95 -7.0%. Pairs -3.1%, -9.0%, -7.3%.
  - The mean, p95, pairs and validity gates pass.
  - The release_delay gate fails: new run 6 had max_delay_ms=282.
  - The reference arm's run 1 had 250 ms. Both delays came from the release
    publisher thread, right after the level-load SetDisplayMode (log line about
    4,740) and before measurement. So this is the pre-existing intermittent
    load-time delay, not a decode effect.
  - Under the declared rule this is not a default. The delay must be explained
    or fixed first, then a new AB/BA run.

## Second AB/BA (private/test_evidence/decode_hot_paths_02): PASS, now the default

The first AB/BA's release-delay failure was the renderer lock held during HLSL
compiles (docs/SHADER_CACHE.md). With a new gate declared first and the warm shader
cache in both arms (executable 21b3bf72):
- **Active:**
  - median mean 17.67 -> 17.29 ms (-2.1%); p95 -1.0%;
  - pairs -9.6%, -1.7% and -11.8%;
  - release delays 16 ms in all six runs.
- **Checkpoint:**
  - median mean 14.01 -> 12.61 ms (-10.0%, about 71 -> 79 fps); p95 -9.2%;
  - every pair favours the new arm.
- With both defaults on: f1_menu_check, runtime_check_default and widescreen_check
  pass, and the game log shows `[DECODE FAST] mode=1` and cache hits. Launcher tests
  30/30, benchmark tests 21/21, ctest 107/107.
- Active new-arm runs averaged 15.6-17.3 ms (58-64 fps). Gameplay is around 58 fps
  at the median, not a locked 60.

## Level 2 (patch 58z, PUNISHER_DECODE_FAST=2): default since decode_hot_paths_03

Re-profile with level 1 (decode_profile_02):
- fetch_attr is now the top cost at 8% (per-read setup: memory base, element size,
  the inline/absent decision);
- zbuf_clear is 1.7%: the CPU rasteriser's 1.2 MB software depth buffer was filled
  at every Z clear, although almost nothing reads it.

Level 2 changes both:
- per-batch `AttrReader`s with exactly fetch_attr's defaults, bounds checks and
  conversions;
- the depth clear is recorded and applied at the buffer's next use (`zbuf_current`
  is its only reader).

Verify mode compares every attribute fetch with fetch_attr.

Evidence (private/test_evidence/decode_hot_paths_03, exe 71e14e12):
- ctest 107/107, and 107/107 with PUNISHER_DECODE_VERIFY=1;
- in-game verify run at level 2 clean (decode_verify_active_02).
- **Active AB/BA: PASS.**
  - Median mean 18.39 -> 17.27 ms (-6.1%); p95 -5.4%;
  - pairs -8.3%, -3.5% and -4.8%; delays 16 ms.
- **Checkpoint: neutral.**
  - -0.46%, with pairs -1.0%, -0.7% and +1.2%. Its own mean and pairs gates fail.
  - The declared default rule only requires no regression (<= +1%), so it holds.
- f1_menu_check, runtime_check_default and widescreen_check pass, with
  `level=2` in the log.
- Launcher tests 31/31.
- Rollback: `--decode-level1`.
- This machine's reference arm ran slower today (18.4 ms, against 17.7 ms in
  decode_hot_paths_02), so compare within one AB/BA only.

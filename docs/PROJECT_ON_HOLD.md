# Project on hold — 2026-11-19

**2026-11-26: HOLD LIFTED by explicit user request.** This file is kept as the record of the 2026-11-19 state. Current work: UNCENSOR_ENV_KILL_COLOR.md.

**Paused at the user's request. Do not resume engineering, profiling, playthroughs, tool installation or cleanup until the user asks.** This supersedes earlier instructions to continue independently. The project is playable but unfinished; the60FPS target remains open. Existing goal status is already paused.

## Start here when returning

Last engineering checkpoint: `415f5ff9b61fffa939b62f875df2c4be0159cb21` (`415f5ff`). This hold documentation is a subsequent documentation-only checkpoint. Read this file, CLAUDE.md, git status, docs/STABLE60_2026-11-19.md and the relevant qualification report before changing anything. Preserve the dirty working tree described below.

## Playable builds and rollback

| Purpose | Launcher under project root | Executable SHA-256 |
|---|---|---|
| Latest qualified development candidate: clock optimization, raw vertex input, controller support, event-paced D3D presentation | `private/test_evidence/clock_conversion_native_01/play_candidate.py` | `78e46e4ac4d5deab6fbc456cc3c8146da26142eaac731719f5e1bfee79d83126` |
| Previous paced/controller build, direct rollback | `private/test_evidence/frame_pacing_event_01/play_candidate.py` | `0237c49f3c4bac0cc795c605c6c16b02a3e76377d3b7509a82c3018c7dace449` |
| Earlier user-confirmed gameplay/controller build, GDI presentation | `private/test_evidence/controller_sdl_01/play_candidate.py` | `237ef36eaf54bcceb3b32074936507ac4c831c25cb55d7b2abcef6ba0b5638bd` |

Each executable is in its launcher's `native/punisher_probe.exe` subdirectory. Launch through Python, not the bare executable: the launcher selects required runtime settings and verifies receipts. Example from the project root:

```powershell
& python private/test_evidence/clock_conversion_native_01/play_candidate.py
```

These launchers use the existing **`private/play/raw_candidate_1097/saves`** profile. Preserve it; never use it for benchmarks or overwrite it with the checkpoint fixture. The default `build/native/RelWithDebInfo/punisher_probe.exe` is the older9070dff1 build, not the latest playable candidate. The rejected plain-periodic-D3D experiment under `frame_pacing_01/play_candidate.py` is not the recommended launcher.

Controller support combines the existing XInput interface with an optional SDL2 mapping backend for the user's Bluetooth8BitDo Ultimate2. Preserve `SDL2.dll`, mappings, licenses and `controllers.json` alongside the executable. The user confirmed controller gameplay on237ef36e; later builds retain the same controller implementation/package. No fresh physical-controller test was performed for78e46e4a. See CONTROLLERS.md and FRAME_PACING.md. The Bluetooth mapping does not expose rumble.

## Verified state and limits

- Latest candidate: six million exact clock-conversion checks across three CTests; four600-frame quiet reference/candidate comparisons;900-frame look/move/fire smoke with all24 inputs delivered. All native runs completed cleanly with unchanged benchmark save fixtures; scene images reviewed.
- Candidate quiet averages36.46–37.16FPS. Active smoke30.67FPS, mean32.602492ms andp9543.324535ms. The active smoke includes screenshot overhead and has no matched active control. **Not stable60FPS and not a proven active-performance gain.**
- Clock change improved both predeclared directional mean/p95 comparisons. The first mean improvement was only0.53%; the second7.03% occurred with a slower reference. Do not advertise a reliable7% gain.
- Event-paced presentation is retained byte-for-byte. Earlier replay measured host ready-to-submit latency, not physical display scanout. Plain D3D-vsync without the new-frame notification path regressed throughput and was rejected.
- Historical normal runtime passed95/95 tests; that full suite was not rerun for the latest candidate. Do not transfer historical test counts to a new executable.
- Full campaign completion and broader fidelity remain unverified. The user explicitly owns mission-completion playtesting; do not make repeated mission testing the engineering focus. Uncensor restoration and release/distribution readiness remain separate, unproven gates.

Authoritative latest evidence: `private/test_evidence/clock_conversion_native_01/qualification.json`, `comparison.json`, `pairs.json` and `docs/STABLE60_2026-11-19.md`. Dual-thread/GPU diagnostic: `stable60_profile_live_01`. CPU times overlap frame wall; inclusive scopes nest. GPU draw durations do not measure full-frame utilization. All25 sampled clock stacks were in the outer acknowledgment loop, so not all graphics-thread CPU time is productive rendering work.

## Backups and unfinished work

New verified local hold package: **`private/holds/2026-11-19/`**:

- `playable_78e46e4a.zip`:29,426,044bytes; executable/PDB/receipt, controller package, launcher, candidate/original source snapshots and qualification evidence. Members are relative to `private/test_evidence/clock_conversion_native_01`.
- `unfinished_work.zip`:3,849,361bytes; exact copies of the six protected files below plus the untracked gore ZIP. Members are relative to the project root.
- `unfinished.patch`: binary-capable tracked diff against415f5ff before documentation edits.
- `working_tree_before.txt` and `manifest.json`: paths, full hashes, archive/member verification, checkpoint and scope.

Existing verified rollback ZIPs remain at `private/test_evidence/stable60_profile_01/working_0237c49f_backup.zip` and `private/test_evidence/frame_pacing_01/working_237ef36e_backup.zip`.

Protected uncommitted work remains intentionally uncommitted and in place:

```
CMakeLists.txt
tools/fixed_function_probe/oracle.c
tools/fixed_function_probe/prepare.py
tools/fixed_function_probe/submission.cpp
tools/fixed_function_probe/submission_bridge.c
tools/fixed_function_probe/strip_benchmark.h  (untracked)
the_punisher_gore_patch.zip                  (untracked; not applied by this work)
```

The original six protected hashes match `private/test_evidence/controller_sdl_01/protected_before.json`. Do not reset, clean, stash away, stage wholesale or overwrite this work. The hold ZIPs contain no complete asset/save/runtime installation: user saves, original assets, generated proprietary code and dependency checkouts remain at their original locations. Keep the whole local project; these ZIPs alone are not a standalone game or off-machine disaster backup. To recover, extract into a separate directory and verify against manifest hashes before selectively restoring. Never overwrite newer saves or edits automatically.

## Rebuild and storage cautions

The latest playable build includes isolated raw-input renderer/executor/header substitutions. A plain build from the root sources does not necessarily recreate it. Archived `.candidate` sources and `experiment_source_sha256` receipts are authoritative. Framework patch60 records the exact clock change; the candidate was built before adding that patch file, so its experimental bridge hash, rather than a60-patch receipt count, proves the compiled change.

The isolated builder is `tools/fixed_index_epoch/build_native.py`. On an explicit future resume, create a fresh experiment directory and manifest using the then-current source hashes/originals; old manifests predate patch integration and must not be blindly reused. Preserve the normal executable and unfinished work before substitution. Dependencies and provenance are recorded in dependencies.json, framework patches and build receipts.

Keep reported project size below100 decimalGB. Last engineering measurement89.443GB; this hold adds about33.3MB plus small documentation/manifests. All six new completed diagnostic/comparison/smoke disk/cache copies were losslessly archived with full reconstruction verification under `private/analysis/storage_*`; retain their restore scripts/manifests. Do not recreate large disposable images or asset copies. See STORAGE.md.

## Resume priority — only when requested

Preserve controller support and event-paced presentation, then target the graphics worker's combined fixed-input preparation, ownership/copying and upload work. Reuse retained raw-fixed fixtures and current captures before another playthrough. Measure a complete candidate, including ownership and validation costs, against the preserved playable baseline. Keep whole-strip validity, exact fallback, texture mutation/alias coherence, fence/completion semantics and error handling.

Do not spend another iteration on clock/polling tweaks, lowering the GPU threshold or interpreting idealized strip consolidation as a game-speed gain. Do not restart the runtime or broaden tooling research without a specific unresolved question. RenderDoc is appropriate for a concrete rendering mismatch; xemu/GDB for a specific original-execution discrepancy. Existing frame pacing/controller work is the baseline to protect, not a reason to restart those investigations.

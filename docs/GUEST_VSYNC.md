# The game's own vsync switch off by default — 2026-11-29

**Launcher default again since the 2026-11-29 freeze-route playtest.** The user loaded their
checkpoint and walked the 2026-11-27 freeze route toward the door, then kept playing, with
`--guest-vsync-off` (runpb-return guard on): no freeze, about 98,000 frames, no STOP/CRASH/
bad-target lines, fixup throttle timeouts 0 (log private/play/raw_candidate_1097/logs/
20261129_125407_966194.log). That was the last condition of the declared rule. `--guest-vsync`
is the rollback; without the guard (`--no-runpb-guard` or an unpatched build) the switch stays on.
Chop Shop, levels harness: 18.04 / 18.49 ms with it off against about 21 ms on (vo1, vo2).

## History
# The game's own vsync switch off by default — 2026-11-27

**Opt-in since the 2026-11-27 playtest freeze** (`--guest-vsync-off`; the default keeps
the game's switch). A user walking from their checkpoint toward the door froze after
about 11,000 frames: the executor hit a pushbuffer 'bad target' during area streaming.
With the switch kept, the user finished the whole level. Re-enable only after that
desync is explained (docs/BLOCKERS.md, private/test_evidence/playtest_freeze_01).

Explained 2026-11-27: the engine re-patches its static pushbuffer blocks every frame and relies on this wait to keep the GPU within a frame. Under decode lag the walk runs a block whose return jump was already re-pointed for the next frame. A stall stress run reproduces it 3 of 3 times with the switch off and never with it on (private/test_evidence/vsync_off_stress_01). Safe overlap needs the stream captured at kick time; see docs/BLOCKERS.md.

Fixed 2026-11-27 (later), behind `--guest-vsync-off`. XDK RunPushBuffer (`0x003219F0`)
defers a busy static pushbuffer's return patch to software method 13, using a 64-slot
record table that it reuses without waiting. Without the vsync wait, the walk can be more
than 64 deferred runs behind, and a reused record sends the block back to a later run's
ring position. Framework patch runpb-return makes the walk return to the ring position
RunPushBuffer's own code chose (`RECOMP_PB_RUNPB_RETURN=1` with
`RECOMP_PB_RING_DEVICE=0x32E928`). The launcher and benchmark apply it with
`--guest-vsync-off`, and the launcher refuses the flag on a build without the patch.
The stall stress that failed 3 of 3 now survives 3 of 3. The default stays on until
the AB/BA in private/test_evidence/runpb_return_01 and a user playtest of the freeze route.

AB/BA with the guard (private/test_evidence/runpb_return_01; gate declared first,
executable 90bb5460 in both arms; reference = the current default, vsync wait on):
- **Active, 900 frames: PASS.** Median mean 18.68 -> 15.57 ms (-16.7%, about
  53.5 -> 64 fps), p95 -13.8%. Every pair favours vsync off; release delays 16 ms.
  The new-arm runs averaged 60.9, 64.2 and 65.4 fps.
- **Checkpoint, 600 frames: PASS.** 13.21 -> 12.56 ms (-4.9%, about 76 -> 80 fps),
  p95 -4.3%.
- The guard found nothing to correct in any of the 12 runs: about 1.2 million block
  returns, all to RunPushBuffer's position. It only acts once the walk falls behind.

Under the declared rule, the one thing left before guarded vsync off becomes the launcher
default is a user playtest of the freeze route.

## Finding

The game thread spent about half its time in XDK D3D's `BlockOnFence`
(`sub_00322C90`). Its call sites:
- `0x00095730` (the gameplay loop), `0x001318C7`, `0x0016CEDD`, `0x0016FDEB`,
  `0x0017003D` and `0x001C327D/32F2/333C` all run right after the present
  (`sub_00321250`);
- each does `if (byte[0x00BA7BA1]) { fence = sub_003229A0(0); sub_00322C90(fence, 4); }`.

The game therefore waits for the GPU to finish each frame before building the next.

`0x00BA7BA1` is the debug-console "vsync" switch (registration `0x0028F2F0`, handler
`0x0016F880`):
- D3D setup (`0x0016FD10`) sets it to 1;
- the present-parameter builder (`0x00176ED0`) also turns it into the presentation
  interval, which this runtime does not enforce;
- the game clears it itself around loading: `0x000BBD40` saves it, clears it and
  resets the device, and `0x000BCA26` restores it.

The host window presents finished frames on its own vsync without tearing, so the
guest's per-frame wait only serialises the game thread and the renderer. The engine's
variable timestep (minimum 1/120 s, docs/TITLE_FRAME_TIMING.md) keeps simulation time
correct at higher rates.

## Change

- `src/patches/frame_sync/frame_sync.c` (PUNISHER_GUEST_VSYNC=0) holds the byte at 0.
  It is re-applied whenever the game sets it again.
- Host switches (widescreen, cheats, vsync) are now re-applied on:
  - software method 1 (the XDK swap, once per present);
  - method 5;
  - and on Windows, the device-poller idle hook about every 8 ms.

  This matters because with the switch off the game no longer issues per-frame
  fences, and the first widescreen check with method 5 as the only tick failed
  (guest_vsync_ws_01). Linux hooks tick on methods 1 and 5.

## Evidence (private/test_evidence/guest_vsync_01)

Pre-declared gate (gate.json): default only if the active-gameplay AB/BA passes and the
checkpoint shows no regression.
- Active workload, 900 frames (gv_active_ab_result.json): median mean 19.35 -> 17.56 ms
  (-9.3%, about 52 -> 57 fps), p95 -5.3%. Every pair favours it, release delays 16 ms;
  all gates pass.
- Checkpoint (gv_ckpt_ab_result.json): median mean 14.04 -> 13.22 ms (-5.8%, about
  76 fps), p95 -4.9%, every pair favours it. One new-arm run had a 265 ms release
  delay. The reference arm's first run had the same (and io_epoch_01 had 250 ms), so
  that intermittent delay predates this change and is tracked as open.
- Sustained 120 s look/move/fire with the switch off: 12,762 frames, clean, 106 fps
  average (p95 18 ms) (sustained_vsyncoff_01).
- ctest 107/107 (new frame_sync test). widescreen_check, f1_menu_check,
  runtime_check_default and the cheat probe pass on the final executable.

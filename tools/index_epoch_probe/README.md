# Index bookkeeping generation experiment

The program executor clears a 4,096-entry index-slot table (16 KiB) per draw.
This probe tests generation tags instead: a slot is reusable only if its tag
matches this draw. The original index hash, collision replacement, vertex-read
order, output packing and fallback remain unchanged. No guest vertex bytes or
transformed results survive a draw. Wrap clears the tag table before reusing
generation 1. This relies on the executor's existing single-worker contract;
its input/stream/triangle buffers were already static and non-reentrant.

Build independently of the unfinished root CMake work:

```powershell
cmake -S tools/index_epoch_probe -B build/index_epoch -G "Visual Studio 17 2022" -A x64
cmake --build build/index_epoch --config RelWithDebInfo --parallel 1 -- /nr:false
build/index_epoch/RelWithDebInfo/reference.exe
build/index_epoch/RelWithDebInfo/candidate.exe
build/index_epoch/RelWithDebInfo/wrap.exe
```

Stop on a failed command. The generator copies the actual public executor and
existing compact-input corpus; production source is not modified by this tool.
`wrap` forces the actual wrap branch every 255 draws and is never timed.
Reference, candidate and wrap each pass 15,378 callbacks and 45,050,726,688
compared bytes. Populated input/index corpus digest matches across all three:
`CF75E08A6EE7E2D8`. Existing checks cover state, topology, mutation, collisions,
maximum batches, callback rejection, inline/current attributes and fallback.

Run each timing binary with `--bench` in reference/candidate/candidate/reference
order, writing `0-reference.log` through `3-reference.log`; then invoke
`python tools/index_epoch_probe/report.py <evidence-directory>`. Each log contains
54 rows, including alternating full/compact pairs. Timings include method
submission, index work, input decoding, packing and an owning CPU sink. They
exclude graphics-driver work, GPU execution and gameplay.

Evidence: `private/test_evidence/index_epoch_01`, including source receipts,
binaries/PDBs, build/test logs and all 216 timing rows. Digests and copied-byte
counts agree across timing variants. At 4 vertices, median reference/candidate
ratios range 1.277-1.610; at 16 vertices, 0.998-1.250; at 512 vertices,
0.974-1.058. This supports a native experiment, not an FPS prediction. Larger
compact cases include small regressions, so title workload cost is decisive.

The archived native candidate has a startup-only `PUNISHER_INDEX_EPOCH=1` opt-in
and retains clearing by default. Its archived benchmark's `--index-epoch` selects it explicitly.
The offline timing binary has no mode branch and must not be confused with that
native binary. Keep actual executable identities in every result. Normal-play
promotion requires a quiet native benefit and unchanged correctness checks.

## Native result: rejected, prior runner restored

Native candidate `4725569f9b658042555ac59f684eff0b2c5e4c3e36b2a0cf1beef32df5cefb3a`
passed 95/95 CTests with the option enabled (140.14 seconds). Patch-stack tests
passed 4/4; benchmark tests passed 7/7. The quiet same-binary comparison used
600 unpaused checkpoint intervals per run, compact inputs, protection leases,
the existing GP JIT and scalar HRTF reference. No profiler or RenderDoc capture
was enabled during timing.

| Mode | Mean ms | p95 ms | FPS | Graphics-thread CPU ms |
| --- | ---: | ---: | ---: | ---: |
| Clearing control | 27.667607 | 32.012730 | 36.14335 | 15375.0 |
| Generation tags | 28.468416 | 33.529760 | 35.12665 | 15531.25 |

Both runs exited cleanly, completed 600 intervals and left the immutable fixture
unchanged. Pre-measurement scene00004 images were reviewed: matching room,
player/weapon, score2276 and ammunition008; this is not full visual equivalence.
One ordered pair does not prove a universal regression. It fails the integration
gate and does not warrant further threshold tuning or additional boots here.

The run logs also expose why tiny-draw ratios are a weak predictor: resident
counter deltas strictly inside the measured windows average about 1,056 output
triangle indices per callback in both runs. This is not unique vertices or a
distribution, but it prevents presenting the 4-vertex fixture as representative.

The runtime patch and benchmark option were reversed, and the exact original
native executable/PDB/build receipt restored (b73a7619... executable). The
candidate binary, patch, benchmark script, receipt and evidence are retained
privately under `index_epoch_01/native_candidate`. Completed-run partition images
were archived with verified full reconstruction hashes and restore scripts.
**No production change or game-speed benefit is claimed.**

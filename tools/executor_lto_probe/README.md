# Executor link-time optimization experiment

Not promoted. Unchanged executor sources with MSVC `/GL` and `/LTCG` pass the
offline corpus and improve all18 workload medians, but the native improvement
does not hold up in reverse order: mean improves only0.67% and p95 worsens5.84%.
No active-input candidate run was warranted. The working b73 runner remains intact.

## Offline experiment

Both targets compile identical generated sources with `/O2 /Ob2 /fp:precise`.
Only the candidate adds `/GL` and `/LTCG /INCREMENTAL:NO`. No decoder rewrite,
ownership/cache layer, floating-point reassociation option or guest-state change.
The copied upstream executor retains its MIT license and generation receipt.

Both correctness runs pass15,378 callbacks/45,050,726,688 compared bytes.
SHA256 over the active snapshot fields agrees across both executables:
`e8263a8e66c391d721d70373c82b86bf56729f65567f3c68030701b94ba04260`.
This covers the registered full/compact transport corpus, not all game behavior.

Reference/candidate/candidate/reference timing yields216 rows. Each includes
actual executor method dispatch, index handling, decoding and an owning CPU
sink. Digests, counts and copied bytes match. All18 per-workload medians improve;
reference/candidate ratios range1.0102–1.1600. No GPU, driver or frame time is
included. The fixture's memory-base helper and cross-module visibility differ
from the full native application; offline ratios cannot predict native gains.

```powershell
cmake -S tools/executor_lto_probe -B build/executor_lto_probe -G 'Visual Studio 17 2022' -A x64 -DPython3_EXECUTABLE=python
cmake --build build/executor_lto_probe --config Release --parallel 2 -- /nr:false
build/executor_lto_probe/Release/reference.exe
build/executor_lto_probe/Release/candidate.exe
```

Run `--bench` in the four orders above, individually bounded to60 seconds and
without simultaneous builds/gameplay. Final generation used Python3.12.10;
the initial auto-detected3.15 configuration was replaced before qualification.

## Native gate

A private top-level CMake deferred injection added `/GL` only to xbox_kernel and
`/LTCG /INCREMENTAL:NO` to the native executable. The root CMake file was never
edited. An initial injection incorrectly ran in subprojects and failed configure;
the corrected injection was restricted to the top-level project. The full native
build then succeeded and all95 rebuilt CTests passed in138.74 seconds.

Control19c0d0f is the prior diagnostic-source build with instrumentation disabled;
candidate8c7c88f uses LTO. All recorded production source hashes and53 framework
patch hashes match. Each quiet unpaused600-frame run uses the same compact,
protection-lease, GP-JIT and scalar-HRTF settings, isolated save copy and no
per-frame cycle/stack/GPU instrumentation.

| Quantity | Control | Candidate |
|---|---:|---:|
| Mean frame ms |28.202878|27.393330|
| p95 frame ms |33.019570|32.181890|
| Completed-flip FPS |35.4574|36.5052|
| Graphics-thread CPU total ms |15687.5|15078.125|

Both runs exit0, complete600 intervals, preserve fixture hashes and report no
recognized faults. Fresh scene00004 images show the expected room/score/ammo;
doorway and actor appearance differs between these unsynchronized frames, so
no pixel-equivalence or broad gameplay-fidelity claim is made.

The predeclared forward gate required at least3% lower mean frame time with no
p95 regression before a reverse-order confirmation. Observed mean reduction is
2.87%; that original gate remains unmet. A subsequent process review recognized
that3% was a triage choice, not a correctness requirement. Rather than discard a
potentially useful modest gain solely on that choice, a separately documented
confirmation gate required at least1% reverse-order mean benefit and no p95
regression. This is an explicit reconsideration, not a claim the first gate passed.

The same candidate ran first, then the same control, each600 frames:

| Reverse-order quantity | Control | Candidate |
|---|---:|---:|
| Mean frame ms |28.150399|27.961306|
| p95 frame ms |32.916870|34.839610|
| Completed-flip FPS |35.5235|35.7637|

Both exit0 with unchanged fixtures and no recognized faults. The mean signal
shrinks to0.67%, while p95 regresses5.84%. Reject integration on repeatability and
frame consistency, not merely the original arbitrary cutoff. No further timing
or active-input candidate run is justified. The proposed public CMake switch was
removed without configuring it; normal build flags and b73 stay unchanged.

Evidence and exact binaries/generated sources are retained under
private/test_evidence/executor_lto_01. Native rows/captures are in
executor_lto_native_{control,candidate}_{01,02}. Each run's five sparse partitions has
full reconstruction verification and recovery scripts under private/analysis.
Normal executable/PDB/receipt and build configuration were restored; all six
unfinished source hashes match. No production behavior or default changed.

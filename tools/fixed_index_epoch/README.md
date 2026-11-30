# Fixed-input index bookkeeping trial

Production8a66bf5a now includes receipt-qualified fixed index epochs. This experiment changes
only the fixed producer's per-draw index table, in copied source. The earlier
programmable index-epoch candidate remains rejected: its large native batches
were a different workload.

Current evidence: indexed_fixed_profile_01 on b1dc found21/469 graphics wall
samples in a CRT vector-fill loop called with0x4000 bytes by try_fixed_backend.
The newly admitted fixed callbacks average roughly6 vertices in retained evidence.
That supports this bounded experiment, not a predicted FPS improvement.

The candidate keeps the4096-slot hash and collision replacement order. Tags mark
which slots belong to this draw; no guest bytes or transformed data survive it.
A generation wrap clears tags before generation1 is reused. This uses the existing
single-worker, non-reentrant producer contract (input/stream buffers already static).
All projection/finite checks, fallback, state validation and ownership remain.

```powershell
cmake -S tools/fixed_index_epoch -B build/fixed_index_epoch -A x64 -DPython3_EXECUTABLE=python
cmake --build build/fixed_index_epoch --config Release --parallel 1
ctest --test-dir build/fixed_index_epoch -C Release --output-on-failure
build/fixed_index_epoch/Release/indexed_fixed_state.exe --epoch-bench
```

Seven tests pass53.66s. The actual producer compares630 cases across7 skinning
modes,3 topologies,5 counts through21844,3 collision patterns and2 input versions.
Reference/candidate/forced-wrap callbacks have identical populated inputs,
indices, state, acceptance and counts;630 forced wraps pass. Corpus34ee9ed3fd95def7.
Existing exact GPU pixels, CPU coverage/color tolerances, shared-state verification,
textured alias checks and wrong-position/index controls remain. This fixture
uses the preserved unfinished fixed_function_probe inputs without modifying them.

The same-binary ABBA timing includes preparation, owned input/state copying,
GPU submission and completion over100 sequences of125 changing states. At4 strips
per state, total wall improves12.49%/14.97%; at16,12.67%/22.91%. The first1-strip
control68.47ms is an outlier versus reverse30.26ms and is retained explicitly;
its large apparent gain is not used alone. These synthetic totals are not GPU
durations or game FPS. See private/test_evidence/fixed_index_epoch_01/report.json.

`prepare_native.py private/test_evidence/NEW_NAME` generates an opt-in native
candidate from the tested source; removes fixture-only forced-wrap controls.
`build_native.py` builds it, records the receipt, and restores normal sources and
exe/PDB/receipt in finally. Normal executable identity is checked against the
manifest. The private runner accepts PUNISHER_FIXED_INDEX_EPOCH=1; indexed GPU
states must also be selected. Exact shared-state auditing is allowed for smoke
only and excluded from quiet comparisons.

Candidate f26049212c2cd7e55b33bd1ad6eccb3aa19b5ad57e7387ae6f7b496bab1b4e26
was isolated under fixed_index_epoch_native_01. Its120-frame exact-state smoke
passed, with clean exit/unchanged fixture and scene00003 reviewed live2276/008.
The predeclared native gate was:
clean reviewed120-frame smoke, then600-frame same-exe control/candidate; require
at least3% mean reduction and betterp95 before a reverse pair with the same gate.


## Native result and integration

Four quiet600-frame same-executable f260 windows pass the declared gate:
control32.435203 ->candidate30.672140ms mean (5.44%),p9537.342235->34.743365;
reverse control32.518062 ->candidate30.283854ms (6.87%),p9537.621420->34.376985.
All exits clean, fixtures unchanged, scenes reviewed. Thread CPU savings are
separate from wall time; no GPU-duration/sustained/60FPS claim. See
fixed_index_epoch_native_01/comparison_summary.json.

Reviewed framework patch56 integrates the exact tested runtime source. The
fixture generator now also accepts that integrated source, retaining its test-only
selector and forced wrap. Production8a66bf5a passes95/95 CTests(163.45s), integrated
fixture7/7(64.75s), launcher13/13 and harness16/16. The normal launcher checks the
patch receipt; --clear-fixed-indices retains control. Benchmark explicitly uses
--indexed-fixed --fixed-index-epochs and rejects stale receipts before cloning saves.
The integrated900-frame active smoke completes24 inputs, clean exit, unchanged
fixture and reviewed live images, including ammo008->002. Its28.944FPS is not
an A/B gain. Sources/compiler settings match the trial but .text hashes differ;
no byte-identical rebuild or specific cause is claimed. Normal b1 recovery remains
in fixed_index_epoch_native_01/normal. Unfinished work is preserved.

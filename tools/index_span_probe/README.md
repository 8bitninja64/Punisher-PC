# Bulk index packet experiment

Copied actual XboxRecomp executor and DMA walker; production is not edited.
Only non-incrementing subchannel0 ARRAY_ELEMENT16/32 packets qualify, with at
least4 available words. The scalar first word preserves initialization; later
words retain ordered reads, register updates, primitive checks and exact index
buffer saturation. There are no cached guest values or skipped completion calls.
Trace/verbose modes decline; software methods, fences, other subchannels and
packet/PUT/RAM boundaries retain their existing dispatch behavior.

The integrated fixture compares all65,536 indices and8,192 register bytes after
partial PUT and after completion, inactive/active primitives, six saturation
starting points including odd capacity, seven packet sizes through2047, and a
software callback that patches a later packet before consumption. Existing
walker tests preserve call/return/jump, callback mutation and DMA_GET controls.
It uses sparse virtual memory, not large asset copies. No GPU or game runs.

Initial `index_span_01`:4032 equivalence cases and3/3 CTests pass4.66s. Larger
packets are consistently cheaper in the isolated20000-replay ABBA dispatch test;
two-word results are inconsistent. The revised prototype restricts batching to
at least4 words and additionally measures noneligible constant packets. These
are CPU wall measurements of command delivery, not GPU or frame duration.

```
cmake -S tools/index_span_probe -B build/index_span_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/index_span_probe --config RelWithDebInfo --parallel 1
ctest --test-dir build/index_span_probe -C RelWithDebInfo --output-on-failure -V
```

Current native3cfd profile has77/459 disjoint graphics stacks under command
processing, including7 scalar16-bit index sites. This establishes activity, not
eligible packet volume or speedup. Before integration, an isolated native audit
must establish admission and then same-executable quiet comparisons must show
lower mean andp95 in both orders with unchanged saves and reviewed scenes.
Do not infer that the entire command-path share is removable or lower the
threshold to manufacture admission. All renderer/alias/error/fence gates remain.

Revised `index_span_02`: the4-word threshold passes4032 cases/3 CTests, but
checking eligibility in the per-word loop measurably slows unrelated constant
uploads. `index_span_03` moves the check before that loop, once per partial
packet delivery; all4032 cases and3 tests pass4.86s. Eligible4–2047-word dispatch
remains faster in every ABBA pair. Noneligible16/64-word constant medians are
3.2036->3.2339ms and10.53355->10.54115ms per20000 replays;4-word medians are
1.28095->1.31615ms. Those residual packet costs must be included in native
acceptance. Small index packets remain scalar. Source bytes and full results
are retained by report.py; no native or production change yet.

## Native result

`prepare_native.py` prepares an opt-in candidate and an exact-receipt runner;
the guarded fixed_index_epoch builder now accepts the explicit scanner source
alongside renderer/executor and restores all three plus normal exe/PDB/receipt.
Candidate2c072cbf,56 framework patches unchanged, passes one120-frame admission
run with unchanged fixture/no faults and reviewed live scene00003 (2276/008).
Cumulative counters reach2,124,675 deliveries/97,178,400 words; these include
loading and are not window efficiency. Normal3cfd is restored byte-for-byte.

`compare_native.py` defines both mean andp95 improvement in each run order and
stops if the first pair fails. The first quiet600-frame pair fails:
control29.681553ms mean/34.48649p95; candidate29.837592ms/36.81023p95.
Mean worsens0.526%,p95 worsens6.738%. Both runs are clean/fixture unchanged and
scene00003 is reviewed live. Audit, profiling and RenderDoc are off; no concurrent
build/GPU fixture. No reverse pair or production integration is warranted under
this gate. Retain the actual result rather than promoting synthetic gains.

Evidence: private/test_evidence/index_span_native_01, including exact candidates,
patches, receipt, restoration checks and pair_01.json. The private runner rejects
normal/nonexperiment receipts before cloning saves. Archived historical symbols
and completed-run partitions retain full reconstruction hashes and inventories.

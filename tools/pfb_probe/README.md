# Offline PFB diagnostic and walker controls

No title assets, GPU backend replacement, or production cadence change. Build:

```
cmake -S tools/pfb_probe -B build/pfb_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/pfb_probe --config RelWithDebInfo --parallel 3
python -m unittest discover -s tests -p test_pfb_capture.py
build/pfb_probe/RelWithDebInfo/pfb_probe.exe stress NEW_PRIVATE_TRACE.csv
python scripts/benchmark_pfb_walker.py --output NEW_PRIVATE_REPORT.json
```

The deterministic fixture feeds the production recorder and a full reference with
identical timestamps, including a next request preceding the prior post-clear
callback. Tests compare paired latency, exclusive phases and nested completion
spans. Whole-capture phase time is deliberately unavailable for sparse traces.
`stress` runs two threads for 30 seconds and verifies bounded completion. Analyze
its CSV with scripts/summarize_pfb.py. Preserve files; outputs are exclusive.

prepare_walker.py copies the actual reviewed walker into ignored build output,
records hashes, preserves its source/license, and makes exactly two offline
cadence variations. The 256-header control, 64-header variant, and 64-parameter
variant process identical synthetic short/long packets. An executor callback
hashes every delivered value and published GET. An acknowledgment while published
GET trails internal consumption is counted as a safety failure for integration.
The parameter variant is an intentional negative control, not a proposed fix.

Synthetic service gaps are counted in **delivered words**, not milliseconds or
frames. Timed runs include synthetic CPU work, not actual rendering. No concurrent
PUT mutation, GPU fence, or flip-hold acceptance follows from this fixture.

The optional PFB_COMPLETION_CONTROL build uses the saved pre-task recorder from
private/test_evidence/pfb_sparse_01/before with the same current renderer, shader
library and completion fixture. It was used to investigate a repeated 30-second
completion-reference timeout; it is not a fallback that makes that test pass.
Configure with -DPFB_COMPLETION_CONTROL=ON, then build pfb_completion_control.
The archived private baseline and a built native shader library are required.

The same optional configuration also builds pfb_completion_progress. Its copied
fixture logs every 128 completed queries, stops after 20 seconds of loop progress
with explicit code 97, and retains original assertions for any fully completed
run. Set PUNISHER_COMPLETION_TRACE to a new private CSV path to enable the preserved
full recorder's completion phases (no game requests). A complete CSV is not a
completed correctness test. The outer invocation must still impose a 30-second
process timeout. This trace was used to localize the reference timeout to pending
event polling; it does not distinguish GPU execution from GPU queue scheduling.

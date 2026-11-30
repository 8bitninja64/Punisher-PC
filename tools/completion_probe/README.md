# Offline completion diagnostics

Configure and build from the project root:

```powershell
cmake -S tools/completion_probe -B build/completion_probe -DCOMPLETION_RENDERER_SPLIT=ON
cmake --build build/completion_probe --config RelWithDebInfo --parallel 2
```

`completion_probe.exe` runs 192 bare D3D11 queries across event-only/timestamp
and SwitchToThread/Sleep(0)/processor-spin variants, forward then reverse. CSV
is stdout; diagnostics are stderr. Internal limits are 25 seconds total and
2 seconds per query; additionally enforce a 30-second subprocess timeout.

`completion_renderer_split.exe --completion-reference` runs a generated copy of
the resource-alias fixture and renderer with exclusive GetData/yield counters.
It retains every actual completion and error check. It stops after 20 seconds
with exit 97 if partial; exit 0 requires the original 2,048-iteration assertions.
It needs the existing native shader library and preserved recorder evidence in
private/test_evidence/pfb_sparse_01/before. Generation records input/output hashes.
Neither executable changes the production renderer or benchmark settings.

Example bounded invocation (use a fresh output name):

```python
import subprocess
with open('split.log', 'xb') as log:
    result = subprocess.run(
        ['build/completion_probe/RelWithDebInfo/completion_renderer_split.exe',
         '--completion-reference'], stdout=log, stderr=subprocess.STDOUT, timeout=30)
print(result.returncode)
```

`wait.wprp` is an optional bounded-memory WPR profile for CPU scheduling and GPU
queue attribution. It requires Windows tracing privileges, which were unavailable
in the recorded run. Check for an existing WPR session first; never stop another
session. No trace is needed to run these offline fixtures. See
`docs/COMPLETION_ISOLATION.md` for findings and limitations.

`frame_deadline` exercises the real FrameBenchmark header and CPU/PFB recorders
with synthetic flips. Build with `--target frame_deadline`; run
`python tests/test_frame_deadline.py`. Covers full completion, retained partial
output, invalid deadlines, output errors, and disabled/untriggered behavior.
The fixture uses only 40 sleeps because Windows timer granularity can round
Sleep(5) upward. It does not simulate a guest or assert game performance.

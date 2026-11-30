# Mixed submission reproducer

This offline model failed to reproduce the retained expensive ordinary Map tail.
It is not suitable for promoting an upload-policy optimization.

```powershell
cmake -S tools/mixed_upload_probe -B build/mixed_upload_probe -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
cmake --build build/mixed_upload_probe --config RelWithDebInfo --parallel 2
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
python scripts/probe_mixed_uploads.py --sequence private/test_evidence/mixed_upload_01/sequence.json --name NEW_NAME
```

The sequence is exported by tools/renderdoc_upload_sequence.py inside official
qrenderdoc --python, with PUNISHER_REPLAY_CONFIG naming JSON capture/output paths.
Capture and output remain private. No game geometry/shaders are exported.

The runner uses four ordered, individually 30-second-bounded child runs. All
work is copied under build/mixed_upload_probe/generated with source hashes.
Native source and default behavior are not changed. Synthetic output/geometry,
unknown resident input counts and diagnostic overhead remain explicit limitations.
Event queries and completion errors are real; no success stubs or early fences.
Run the generated executable without arguments for the original renderer fixture.
See docs/MIXED_UPLOAD_REPRODUCER.md for the gate, failures and final result.

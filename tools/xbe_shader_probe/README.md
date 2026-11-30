# Offline shader probes

These tools link the pinned XboxXBERecomp generator and XboxRecomp interpreter.
They do not switch the game runtime or embed commercial shader programs.

`vertex_asset_corpus NEW_DIRECTORY FILE.xvu...` validates ordinary Xbox vertex
program headers (`0x2078`, instruction count), exact lengths and the final bit
on only the last instruction. It rejects malformed/state programs and existing
output directories. It then emits 64 deterministic input/constant cases per
program in the existing 5,648-byte vertex-record format. Embedded instructions
are unchanged. Expected outputs come from the actual interpreter source;
these are controlled cases, **not original-hardware captures**. Both attributes
and constants vary, with positive and signed input cases. The index records
nonfinite outputs instead of hiding them.

```powershell
cmake --build build/xbe_shader_probe --config Release --target vertex_asset_corpus vertex_compare
python tools/xbe_shader_probe/test_asset_corpus.py build/xbe_shader_probe/Release/vertex_asset_corpus.exe
# Supply one or more private .xvu paths explicitly:
build/xbe_shader_probe/Release/vertex_asset_corpus.exe private/NEW_CORPUS private/PATH/program.xvu
build/xbe_shader_probe/Release/vertex_compare.exe private/NEW_CORPUS private/NEW_FULL_OUTPUT
build/xbe_shader_probe/Release/vertex_compare.exe private/NEW_CORPUS private/NEW_PACKED_OUTPUT --packed
```

The existing comparison tool requires exact CPU replay, compares all 32 raw
output components against D3D11 with `1e-4 + 2e-5 * abs(reference)` tolerance,
and preserves generated HLSL/CSV output privately. Its full and packed layouts
exercise the same generator used by resident rendering. This is not a pixel
coverage, clipping, material-binding or whole-game performance test. The separate
native renderer regressions cover clipping/depth and submission ownership.

`test_asset_corpus.py` uses only project-authored MOV microcode. It checks all
64 record layouts/outputs, deterministic reruns, six invalid representations,
validation of every input before output creation and existing-output preservation.

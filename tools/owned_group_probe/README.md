# Owned fixed-function grouping probe

This rejected offline experiment extends generated copies of the unfinished
fixed_function_probe files. It never edits those sources or production behavior.

```powershell
cmake -S tools/owned_group_probe -B build/owned_group_probe -G 'Visual Studio 17 2022' -A x64
cmake --build build/owned_group_probe --config RelWithDebInfo --parallel 2
build/owned_group_probe/RelWithDebInfo/test_owned_group.exe
build/owned_group_probe/RelWithDebInfo/owned_group_probe.exe --strip-groups private/test_evidence/fixed_strip_groups_01/groups.txt
```

Requires the existing native renderer/shader libraries and local pinned framework.
Bound the benchmark child to 90 seconds. Set PUNISHER_GROUP_QUALIFY_ONLY=1 for
pixel/group-count qualification without timing. Clear unrelated PUNISHER_/RECOMP_
settings before comparing variants. Generation records input and derived hashes.

Variants 0–3 retain the original CPU, consolidated CPU, idealized consolidated GPU,
and real per-strip GPU controls. Variant 4 runs the actual executor for every strip,
then snapshots fixed constants/render state, copies input records, rebases indices,
and calls the actual renderer for compatible groups. State, capacity, callback
identity and explicit fixture drains split groups. Unsupported textured, combiner,
query or ordinary-vertex batches drain and go directly to the renderer.

This fixture has no concurrent guest memory access or textures. The adapter does
not implement guest alias/page protection or all runtime callbacks and must not
be installed as a game callback. It fails its performance gate even in the narrow
fixture. Exact GPU completion/readback remains in the existing renderer. See
`docs/OWNED_GROUPING.md` for measured identities, rejection and limits.

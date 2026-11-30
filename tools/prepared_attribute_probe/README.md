# Prepared float attributes: rejected executor experiment

This standalone probe copies the current patched public xboxrecomp executor into
reference and candidate translation units. It does not edit the runtime or root
CMake files. The candidate prepares float descriptors once per compact draw and
retains vertex-major, attribute-major input fetching, defaults, bounds checks,
fallback and ownership. Guest bytes are not cached. Generated source and the
upstream license remain in the ignored build directory.

Build and run from the project root (stop on any nonzero exit):

```powershell
cmake -S tools/prepared_attribute_probe -B build/prepared_attribute -G "Visual Studio 17 2022" -A x64
cmake --build build/prepared_attribute --config RelWithDebInfo --parallel 1 -- /nr:false
build/prepared_attribute/RelWithDebInfo/reference.exe
build/prepared_attribute/RelWithDebInfo/candidate.exe
```

Both executables use the existing compact-input correctness corpus. Each passed
15,378 callback calls and 45,050,726,688 compared bytes with zero failures. This
establishes reference equivalence for the corpus, not complete Xbox fidelity.

Run `--bench` sequentially in reference/candidate/candidate/reference order,
retaining logs as `0-reference.log` through `3-reference.log`. Then run
`python tools/prepared_attribute_probe/report.py <evidence-directory>`.
Do not run the benchmark concurrently with builds or other performance tests.
Each binary produces 54 rows: three inner alternating full/compact pairs for
three vertex counts and three input masks. Compare the same mode across binaries.
Timings include method submission, index deduplication, input packing and an
owning CPU sink. They exclude graphics driver and GPU work.

## Result

`private/test_evidence/prepared_attribute_01` retains binaries, generated source,
receipts, correctness logs and all 216 timing rows. Output and index digests and
copied byte counts agree. Reference/candidate median ratios for compact masks
0x209 and 0xA5A5 at 4/16/512 vertices are respectively 0.934/0.920/0.914 and
0.951/0.924/1.009. Less than one means slower. Full-path controls also regress;
code layout/compiler effects are not separated from preparation overhead.

The existing mixed-format fixture has no eligible float lane in mask 0x209 and
one in mask 0xA5A5 (attribute 13). Mask 0xFFFF uses the full path. This is not a
measured title workload distribution, and these results do not prove that all
possible float-heavy workloads regress. They do reject this implementation for
general integration: common fallback/control workloads must not pay for an
unproved win. Do not rerun an all-float-only fixture to hide those costs.

**Not integrated. No native speedup.** The earlier isolated batch decoder result
does not transfer to this read-order-preserving executor implementation. Close
this branch unless a distinct mechanism avoids its per-draw overhead and shows
benefit including controls. The current native executable remains unchanged.

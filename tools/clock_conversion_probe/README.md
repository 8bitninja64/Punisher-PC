# Exact clock conversion experiment

The current pacing build (0237c49f) 120-frame profile has 20/412 graphics-thread exclusive samples in kernel_clock_ms and25/412 first-application stacks. The function divides a QPC count twice by a runtime frequency. This experiment specializes only a10MHz counter: integer count/10000 produces exactly the same millisecond value, with no polling, vblank ownership, timeout, synchronization or presentation change. Other frequencies retain the original expression. No floating-point conversion.

prepare.py extracts the actual public runtime helper from the pinned xboxrecomp checkout. Generated files stay in build/. The public-runtime donor is MIT-licensed; see external/xboxrecomp/LICENSE. Correctness tests use the extracted reference and candidate functions, mocked counter values, and two alternative frequencies. Each tests2,000,000 values including integer boundaries and the maximum positive64-bit range. Live QPC timing is separate and alternates order.

```powershell
cmake -S tools/clock_conversion_probe -B build/clock_conversion_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/clock_conversion_probe --config RelWithDebInfo --parallel 1
ctest --test-dir build/clock_conversion_probe -C RelWithDebInfo -V
```

2026-11-19:3/3 tests pass. Two-million-call helper comparisons reference71.67–93.66ms versus candidate27.63–32.38ms. Native benefit is not implied. Private clock_conversion_native_01 contains the isolated executable, source originals/candidates, restoration manifest, predeclared600-frame AB/BA gate and results. Production integration requires both mean andp95 improvement in both pairs, clean exits and unchanged fixture. Initial configure failed because the donor UTF-8 was read as Windows cp1252; explicit UTF-8 fixed extraction.

Native gate passes both600-frame pairs; first mean improvement only0.53%, reversed7.03% amid reference variability. No precise gain claim.900-frame24-input active smoke clean. Patch60 integrated; normal executable unchanged and0237 rollback preserved. See docs/STABLE60_2026-11-19.md for exact timings and limits.

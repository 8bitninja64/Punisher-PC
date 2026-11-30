# Guest timestamp initialization regression

The real kernel_hal.c counter is extracted with its provenance and license.
The baseline is read from the pinned upstream revision, and the generator accepts
only the reviewed old or fixed implementation in the current patched source.
No generated title code is embedded in this tool.

```
cmake -S tools/clock_probe -B build/clock_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/clock_probe --config RelWithDebInfo --parallel 1 -- /nr:false
python tools/clock_probe/verify.py build/clock_probe/RelWithDebInfo NEW_OUTPUT
```

The deterministic fixture blocks the initializing thread immediately after the
host frequency has been written. A second thread calls the actual counter while
the origin is still uninitialized. With a constant mocked host clock, correct
guest results are all zero. Baseline returns 733333333000000 then drops to zero;
its expected exit is exactly 1. An infrastructure error (exit 2) is not accepted
as the negative control. The fixed function uses Windows once initialization,
so the second thread cannot observe a partial frequency/origin pair.

Two real-clock executables independently bracket guest reads with host QPC reads,
then sleep between them. Each checks four intervals against the bracket-derived
bounds (including only two guest ticks of rounding tolerance). Both baseline and
fixed implementations pass after initialization; this is not a steady-state rate
change or an FPS benchmark. It does not establish the title's complete simulation
loop cadence, or explain an unrelated live crash/death.

The runtime patch is integrated through scripts/apply_framework_patches.py.
The source defect and controlled interleaving are proven; occurrence in a retained
Punisher run is not. See docs/GUEST_CLOCK_INITIALIZATION.md and clock_origin_01.

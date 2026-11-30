# Contiguous memory pressure coverage

No allocator defect was established and no runtime policy changed. High-water
is the highest end address ever allocated, not current occupancy. It never falls
(`xbox_memory_layout.c:4141,4368`). Freeing clears pages and decrements live usage
at line 4302; the actual live counter is exposed at line 4381. Existing log output
is throttled (line 4119), so its last line is not a final-state census.

The current 2d291147 capture `pfb_deadline_live_01/run.log:4589` reports a
45,584-KiB peak and 41,984 KiB live after a 2,400-KiB free. The following line
reuses the same address, bringing live usage to 44,384 KiB. High-water stays
63,736 KiB. These establish reclamation in this window, not absence of later
leaks. The older 64,300-KiB high-water is also not evidence of 64,300 KiB live.

## Actual-runtime regression

`tests/test_contiguous_pressure.c` links the existing runtime, loads only its
synthetic conformance XBE and sets synthetic image bounds to the title's observed
0x10000..0xDD8608 interval. It uses strict image exclusion and reclamation, as the
launcher does. No original image or save is loaded or changed.

Three complete cycles independently account for 12,822 available pages
(51,288 KiB), including constrained low-memory requests after general allocations
exhaust. Every allocation must be unique, outside image/reserved pages, zeroed,
and have exact block-size answers. Invalid/exhausted requests must preserve live
data. Alternating physical pages are freed; an 8-KiB request must then fail despite
substantial total free space. After the remaining pages are freed, a 2,400-KiB,
64-KiB-aligned surface must fit again. Each cycle ends at zero live bytes, with
high-water still 65,408 KiB. An independent page oracle checks ownership.

Positive: **348,371 checks, zero failures**. The same oracle with reclamation
disabled exits 1 with 64,125 failures; this is an expected negative control,
not a production regression. Five related CTests pass in 1.17 seconds (new
pressure case, three existing image policies, existing heap-name churn).
The full suite now enumerates one additional test; no new full-suite pass claimed.

Reproduce after building target `test_contiguous_pressure`:

```powershell
ctest --test-dir build/native -C RelWithDebInfo -R '^(contiguous_pressure|audio_image_policy_[012]|audio_heap_name_churn)$' --output-on-failure
build/native/RelWithDebInfo/test_contiguous_pressure.exe external/xboxrecomp/tools/conformance/test.xbe --no-reclaim
# The second command must exit 1 with a completed nonzero-failure summary.
```

Evidence: `private/test_evidence/contiguous_pressure_01` contains successful and
negative logs, source/library/binary identities, build logs and preservation
inventory. Native 2d291147 and six unfinished paths are unchanged.

## Limits and next work

This is single-threaded allocator pressure, not the title's allocation lifetime
trace, a memory throughput benchmark, or mission acceptance. Capacity available
to a particular request also depends on alignment, physical range and live
fragmentation; subtracting peak from 51,288 KiB does not prove it will fit.
Do not enlarge the pool or relax image/alias rules. Investigate a real refusal
with requested size/range, live ownership and largest eligible free extent.
The existing cold audio-JIT/startup starvation question is independent and can
be investigated using retained traces before another integration run.

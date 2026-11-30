# Bounded effects-header write diagnosis

This Windows x64 diagnostic attaches to an owned native-port process. Four
hardware data breakpoints cover a 32-bit guest pointer slot and the pointed
header's contiguous, tiled and renderer-private aliases. It captures a full
dump and native context when a header observed with the expected first word
changes to a different value. No target instructions or game data are patched.

Build and validate before title use:

```powershell
cmake -S tools/write_watch -B build/write_watch -G "Visual Studio 17 2022" -A x64
cmake --build build/write_watch --config RelWithDebInfo --parallel 2 -- /nr:false
python tools/write_watch/verify.py --output private/test_evidence/UNIQUE_NAME
```

The fixture checks writes through all three shared-memory views from newly
created threads, recovery after explicitly cleared watch registers, timeout
detach, and forwarding of unrelated access-violation/breakpoint exceptions.
It validates captured memory and context through `tools/minidump_memory.py`.

`scripts/watch_effect_header.py` accepts a retained benchmark manifest, a
private JSON spec and a unique output name. The spec requires exact
`executable_sha256` and `pdb_sha256`, plus reviewed `pointer_slot`, `guest_base`,
`renderer_rva`, `private_offset`, and `expected_word`. Numeric addresses may
be decimal numbers or `0x` strings. The renderer RVA locates a native pointer;
the private offset selects its mapped contiguous-memory view. The harness
verifies build/fixture hashes, clones the save, runs the existing input script,
and stops its own target after the bounded watcher detaches. It retains the
build and output locally. It never requests benchmark timing or reports FPS.

Thread contexts are audited every 250 ms and missing watch registers are
rearmed. The pointer is also polled to discover publication missed during a
context restore or kernel copy. Such gaps mean complete write coverage is not
guaranteed. A damaged first observation is inconclusive, never a successful
capture. The first title attempt had no watch events and a cleared main-thread
context; its full crash dump motivated this independently tested recovery.
There is no claim yet about which native operation cleared those registers.

The tool requires exclusive diagnostic ownership of the target's four debug
registers. It forwards trap-flag single steps independently of its watches,
clears its registers on detach, and bounds both duration and event count.
It does not diagnose arbitrary executables from guessed layouts. Dumps contain
private assets and stay under ignored `private/`.

API behavior follows Microsoft's [DebugActiveProcess](https://learn.microsoft.com/en-us/windows/win32/api/debugapi/nf-debugapi-debugactiveprocess),
[thread debugging APIs](https://learn.microsoft.com/en-us/windows/win32/debug/thread-functions-for-debugging),
and [MiniDumpWriteDump](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/nf-minidumpapiset-minidumpwritedump).

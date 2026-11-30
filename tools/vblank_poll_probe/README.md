# Vblank ownership query probe

The retained `strict_profile_01` GPU-worker stacks include six timed samples
inside `kernel_clock_ms`, called through `xbox_VblankAckHeld` and the NV2A ack
loop. That loop queries ownership for every ack register, but only PMC_INTR_0
and PCRTC_INTR_0 use the answer. The candidate skips the unused queries and
retains a fresh query for each relevant register. It does not cache time or
ownership across registers, skip GPU work, or acknowledge unfinished work.

`prepare.py` extracts the actual public-runtime ack table/function, ownership
helper and QPC conversion into build-only copies. It supports the original
condition and reviewed patch 46, rejecting an unknown condition. Each extraction
has a receipt; the donor's MIT license is copied beside it. Source is the pinned
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp/tree/343b6d8901723b37ce568b2418c5df4e1fe1d223)
checkout with the reviewed local patch stack. No title data is used.

```powershell
cmake -S tools/vblank_poll_probe -B build/vblank_poll_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/vblank_poll_probe --config RelWithDebInfo --parallel 2 -- /nr:false
build/vblank_poll_probe/RelWithDebInfo/vblank_poll_probe.exe
```

The comparison covers owned/unowned and busy/idle states, held/released flips,
timeout boundaries, unsigned clock wrap and random register words. It compares
all resulting register values and an entire sentinel-filled aperture. A control
that clears an owned vblank bit must differ. Both candidate and runtime reference
switch are covered. Query counts prove that the optimized path performs only the
two relevant calls. Timing uses the actual QPC conversion and ownership helper,
with counters disabled, for three alternating one-million-poll pairs.

After integration: 1,835,010 checks pass. Polling takes roughly 79–82 ms versus
206–214 ms for one million polls (2.54–2.66x). This is local helper cost, not
game throughput. The initial build missed four constants because extraction
stopped at an intervening comment; its failed log is retained. The corrected
extractor requires exactly the five acknowledgement constants.

Runtime `PUNISHER_ACK_POLL_REFERENCE` restores all-register queries for a
same-executable control. `benchmark_checkpoint.py --ack-poll-reference` sets
it; normal initialization records which path is active. The option is read
before the GPU worker starts. Native regression and game acceptance remain
separate from this synthetic measurement.

The one game pair showed no benefit: 26.3317 versus 27.1542 fps, both clean
600-interval runs on the same experimental executable. The candidate is archived
as candidate.patch here, outside the applied framework stack. Normal builds use
the original polling behavior; the reference flag only affects the archived
experimental build. See ../../docs/VBLANK_POLL_COST.md. Do not repeat game timing
without new evidence.

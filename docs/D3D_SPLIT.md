# Could a D3D-level replacement (HLE) beat the pushbuffer walk? (2026-11-28)

**Question.** Would decompiling and rewriting, or at least replacing the Xbox D3D8
library at its API calls, remove the decode-thread bound? An API-level replacement can
only reach work that comes from D3D calls. It cannot reach pre-recorded static
pushbuffers that the game replays through RunPushBuffer.

**Instrument.** Framework patch `*-pb-split-stats.patch`, RECOMP_PB_SPLIT_STATS=1
(benchmark `--split-stats`). It is diagnostic only and inert unless set. It records:
- host time, words and draws the walk spends consuming method parameters, in the D3D
  ring versus in jumped-to static blocks;
- the same time split by method;
- departures to static blocks, and distinct block addresses.

**Run.** Active workload, 900 frames, launcher defaults (decode level 2, GPU fog,
guard+throttle, game vsync on).
- Result: mean 19.06 ms, measurement complete, exit 0, no faults.
- Evidence: `private/test_evidence/d3d_split_active/run.log`.

## Result

**Steady gameplay, per 5 s report window:**

| | ring | static blocks |
|---|---|---|
| consume time | 54-58% | 42-46% |
| draws (BEGIN_END) | about 0.4-0.6 M | about 1.2-1.4 M (about 72%) |

- Static departures: about 4,000 per second, about 70 per frame.
- Only **37 distinct static blocks** in the whole run.

**Time by method.** Whole run, cumulative, so loading is included. Shares are of all
consume time:

| method | ring | static |
|---|---|---|
| 0x17FC BEGIN_END (draw execution: vertex work, renderer packing) | 29.7% | 27.7% |
| 0x0130 FLIP_STALL (waiting on the flip with vsync on) | 11.5% | - |
| 0x1800 inline indices (draw data) | 6.4% | 1.4% |
| 0x0100 NOP / software methods (fixups) | - | 2.0% |

Every other method is below 4% each: clears and semaphores (0x1D8C, 0x1D70), vertex
program and constant uploads (0x0B00, 0x0B80), formats, matrices.

## Verdict

1. **About 44% of walk time is in 37 pre-recorded blocks.** No D3D-API replacement can
   reach these. They would still need pushbuffer interpretation, so a full HLE
   still keeps an NV2A executor.
2. **About 57% of all walk time is executing draws** (BEGIN_END) in either region. That
   is our own vertex and renderer code at about 1 us per draw, over about 6,000+
   draws per frame. An HLE would have to do that drawing too.
3. **What HLE would actually remove is small.** That is the method decode and dispatch
   of ring state words: roughly the ring share minus draws, flip waits and index data,
   about 15-20% of walk time, before the cost of the replacement itself. LTCG also
   inlined many D3D state writes into game code (XbSymbolDatabase finds 407 SDK
   symbols), so not every call can be hooked.
4. **A decompile/rewrite of game code would not touch the bound.** The game thread is
   about 62% busy and waits on the decode thread.

**Better levers this points to:**
- Per-draw cost (the 57%): batching, more draws on the resident GPU paths, cheaper
  renderer packing.
- Static-block caching: 37 constant blocks replayed about 70 times per frame. Their
  decoded draw/state stream could be memoised, keyed on block words plus a generation
  of the memory they reference.
- The 11.5% flip-stall wait disappears with guarded vsync off (pending user playtest).

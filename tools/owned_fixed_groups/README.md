# Owned fixed-function group experiment

Copies the existing unfinished fixed-function fixture without editing it. Uses
the actual executor, preflight and renderer; only generated fixture sources
change. This tests a distinct missing cost in `fixed_strip_groups_01`: immediate
ownership of each accepted strip's prepared inputs, indices, constants and render
state before delaying a compatible group. Textured/combiner batches are declined.

The state-sharing variant rebuilds the68-float4 constant block and validates
finite values only after conservative register invalidation or a changed
composite, viewport offset, AA or normal-flip value. Direct register writes and
matrix-span writes also invalidate. In the regression mode, every resulting
constant block is byte-compared with fresh reconstruction. No current attribute,
position preflight or per-strip rejection is cached or removed.

```powershell
cmake -S tools/owned_fixed_groups -B build/owned_fixed_groups -A x64 -DPython3_EXECUTABLE=python
cmake --build build/owned_fixed_groups --config Release --parallel 1
ctest --test-dir build/owned_fixed_groups -C Release --output-on-failure
build/owned_fixed_groups/Release/owned_fixed_groups.exe --strip-groups private/test_evidence/fixed_strip_groups_01/groups.txt
```

Final evidence `private/test_evidence/owned_fixed_groups_01`:3/3 tests pass12.83s,
including the required failing wrong-position control. Borrowed-input mutation
does not change owned attributes, indices, constants or state; textured input
is declined. All six paths match the same120 visible pixels and final digest.
The shared path builds state4 times and reuses it1122 times while retaining1126
original strip preflights and producing4 renderer handoffs in this sequence.

| Round | CPU strips | Owned groups | Owned groups + shared state |
|---|---:|---:|---:|
|0|198.387ms|176.393ms|150.205ms|
|1|182.137ms|166.900ms|145.434ms|
|2|176.296ms|171.670ms|142.373ms|
|3|176.086ms|172.500ms|138.470ms|

These are wall times for100 repetitions of four groups containing1126 strips
and5989 vertices. Submit time is nested within total completion time; neither
is GPU duration. The final shared variant saves19.2–24.3% in this fixture.
Earlier ownership-only orders were mixed; state preparation is material here.
The reference shares isolated invalidation branches, so this is not a comparison
with an untouched production executable. No game-speed estimate is justified.

**Not ready for native integration.** The synthetic groups use no textures and
have few visible pixels. The fixture drains at explicit test boundaries, but
does not yet implement all production ordinary-draw, CPU fallback, query, fence,
readback and alias-mutation boundaries. Delaying borrowed GPU resources or
letting fallback draws overtake a pending group would be incorrect. Mixed valid
and rejected strips must retain individual rejection. Test these boundaries in
isolation next; keep the production fixed-function threshold unchanged.

The four handoffs count calls into the renderer, not measured D3D draw calls.
The existing renderer can already merge compatible per-strip calls internally;
this experiment removes repeated preparation before that queue.

## Boundary audit and renderer-owned alternative

Evidence `owned_fixed_boundaries_01` supersedes the proposed native use of the
external collector. All1126 historical draws in the four source groups are
textured: the untextured collector admits zero. `audit_applicability.py` checks
every primitive/index count against the original trace and records that result.
The collector also hid pending work from the renderer's target/alias tracker.
It must not be enabled in the game on the earlier synthetic timing alone.

Copied-executor boundary handling now drains pending groups at public flush,
submit/finish, state changes, program input handling and CPU fallback. Tests
exercise submit, finish, state changes, rejected fixed callback/CPU fallback,
query reset, semaphore release, an individually rejected strip and overflow.
The deliberate missing-drain control must fail with the expected diagnostic.
This fixes command ordering in the fixture; it does not solve invisible target
ownership in the external collector.

Variant6 instead uses `renderer_append.inc`: compatible fixed inputs append to
the renderer's **existing** owned input/index queue. It still calls the full
`draw(s,b,true)` for target, texture, combiner and state validation every time.
If validation flushes, it falls back to the existing path. It avoids rebuilding
the larger constant block and repeated queue setup; it does not skip texture
mutation checks or create work outside existing completion tracking.

The real-alias fixture exercises a successful textured append, tiled texture
mutation between draws, CPU reads through both target aliases without explicit
finish, and a native-I/O texture update. Earlier blue draws remain blue, later
red/green draws show the new texture. Final6/6 CTests pass23.03s. This is not a
claim that the entire game or every pipeline state is validated.

| Round | CPU strips | Renderer-owned append + shared state |
|---|---:|---:|
|0|193.844ms|147.920ms|
|1|174.409ms|149.091ms|
|2|170.522ms|147.837ms|
|3|173.912ms|149.092ms|

Each row covers100 synthetic sequences. Variant6 performs1122 renderer appends
and4 constant-state builds per sequence, with no external pending groups. Its
13.3–23.7% offline reduction warrants an isolated native trial, not integration.
The timed geometry is still untextured and tiny in screen coverage. Native GPU
admission, scene correctness and a matched performance benefit remain required.
Normal GPU admission thresholds and productiona4f46363 remain unchanged.
Use `report_boundaries.py` for this experiment; `report.py` refuses to overwrite
the earlier historical report with a later executable's identity.


## Isolated native qualification

`prepare_native.py private/test_evidence/NEW_NAME` generates a separate native
candidate and private benchmark runner. It reuses the fixture's shared-state
construction and renderer-owned append, removes every external-collector hook,
and restores the original software-flush ordering. `PUNISHER_FIXED_BATCH_TRIAL=1`
plus fixed rendering enables this experiment; normal sources/launcher are not
modified. Build with `tools/vertex_lease_probe/build_observation.py`, which restores
the original sources/executable/PDB/receipt even if compilation fails.

Native-patch review caught an invalidation insertion before an unbraced
subchannel guard. That made the following register store unconditional in the
copied executor. Invalidation now follows the store. The fixture verifies that a
non-3D subchannel leaves the 3D register unchanged with caching both off and on.
Six tests pass in24.27s. This defect never reached the production runtime.

Candidate77dae4ef completes a120-frame exact-state-checked native run with exit0,
unchanged save fixture and no logged faults. Live and RenderDoc replay images show
the expected Crackhouse scene. RenderDoc pipeline audit has no debug messages.
This is bounded scene evidence, not mission or full visual equivalence. Controlled
benchmark exit skips renderer shutdown, so shutdown-only hit counters are absent;
periodic fixed-draw admission is present. Do not infer exact append/state hit counts.
Evidence: `fixed_append_native_04`, `fixed_append_live_01`,
`fixed_append_replay_01`, `fixed_append_pipeline_01`.

The instrumented47.228ms/frame is not a performance comparison. Quiet same-build
control/candidate trials require both mean and p95 to improve in both orders,
with clean exits, unchanged fixtures and reviewed live scenes. No integration
from offline results or RenderDoc GPU replay duration alone.


Native quiet gate **failed**:600-frame control35.1555ms/p9542.2190 versus
candidate40.9798ms/p9546.9317 (+16.57%/+11.16%). No reverse run or integration.
Graphics-thread CPU increases3.177ms/frame; this is separate from frame wall.
RenderDoc has692 fixed draws/912 total, median24indices,406 draws<=30indices.
Fixed draws sum8.134656ms of11.316224ms GPU replay duration; diagnostic replay is
not native wall time and lacks a matched CPU-control GPU capture.

`inspect_capture.py` runs through qrenderdoc against that saved capture. It
identifies144-byte fixed inputs and verifies selected shaders/textures. Ten
adjacent transitions sampled in two runs all change active normal matrices;
nine retain texture bindings and pixel constants. Controls[5,1,42,0] mean four
normal matrices are used. Ignoring those changes is invalid. A possible next
architecture uses immutable state records indexed by vertices, allowing matrix
variation within a GPU batch; its ownership/uploads and other state boundaries
must be tested. This is a hypothesis, not a measured remedy. Detailed evidence:
`fixed_append_native_04/boundary_diagnosis.json`.

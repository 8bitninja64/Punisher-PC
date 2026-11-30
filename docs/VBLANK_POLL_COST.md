# Redundant vblank ownership queries — after 5070831

The retained diagnostic `strict_profile_01` includes six GPU-worker samples
in `kernel_clock_ms`, with callers `xbox_VblankAckHeld`, `nv2a_ack_busy_bits`
and `nv2a_ack_thread`. These are sparse observations, not a prediction of
game speedup. Source inspection identifies independent redundant work: the
ack loop calls the ownership helper for all six registers, while only the
PMC and PCRTC masks use the result. The helper reads QPC and performs integer
time conversion when the dedicated vblank thread owns acknowledgements.

The experimental patch skips the four unused calls (three when a held flip skips the PFB
entry). It keeps independent ownership checks at the existing PMC/PCRTC
positions and leaves their masks/interlocked operations intact. It neither
shares a potentially stale ownership answer nor changes any clock conversion,
timeout, busy bit, DMA completion, flip hold or scheduling policy.
`PUNISHER_ACK_POLL_REFERENCE` restores the old calls in the same executable;
the option is sampled during memory initialization before worker startup.

The isolated probe extracts and hashes the actual runtime functions and tests
random register words, all ownership/busy/flip states, timeout edges, wrap,
sentinels and the reference switch. All 1,835,010 checks pass; deliberately
clearing an owned bit is detected. Three alternating one-million-poll timings:
213.6927 -> 80.2396, 208.0509 -> 82.0276, 205.5354 -> 79.2723 ms. These are
2.54–2.66x local reductions, not game FPS. See tools/vblank_poll_probe/README.md.
An initial constant-extraction build failure is retained and corrected.

Evidence: private/test_evidence/vblank_poll_01. The prior executable/PDB/receipt
are preserved in before/. New exe:
a68c2bf45ca11184135134610a972d137a7177867193506c2353c9ab711a595a.
PDB: 7bb4866cb2d8828674e6d1ba6ba93d35d31002bf91185537e2e483b9ba899ea0.
All four patch-stack tests (3.324 s) and six benchmark tests (0.905 s) pass.
Full native regression passes 80/80 (108.53 s). The same-executable, scalar-HRTF,
GP-JIT pair completes 600 unpaused intervals each, without faults or fixture
changes. Both fresh scene00003.bmp captures show the expected Crackhouse room,
score 0002276 and ammo 008; reviews are separate JSON files. Dispatch logs confirm
the intended polling paths. The reports retain the raw scene_verified=false
field; the separate manual reviews provide the visual acceptance.

| Measurement | All-register reference | Candidate |
|---|---:|---:|
| FPS | 27.1542 | 26.3317 |
| Mean interval, ms | 36.8268 | 37.9770 |
| p95 interval, ms | 41.7213 | 45.4178 |
| GPU-worker CPU, ms | 20,171.875 | 20,718.750 |
| Process CPU, ms | 50,015.625 | 50,296.875 |

This pair shows no game benefit (-3.03% FPS, +0.56% process CPU). It is not a
statistical claim that the candidate always regresses. Do not repeat it to seek
a preferred result. Retain the local helper finding, but remove the candidate
from the applied framework stack: tools/vblank_poll_probe/candidate.patch is
an archived experiment, not an active production patch. The experimental
executable/PDB/receipt are retained in vblank_poll_01/experimental_build.
The benchmark reference flag applies only to that experimental build.

The normal runtime is rebuilt with the original 45-patch behavior. Restored exe:
a9d2b8eacdd03c6a46e04a2f4c7767ee6bea216508d365bf963ddd5aa43894c9.
Four allocator/GP-memory/physical-alias regression tests pass (0.11 s); this
restores the same runtime sources that previously passed 80/80 and the scalar
600-interval gate. Scalar HRTF remains default after its separate pair also
showed no benefit. Next functional work is original-execution checkpoint
comparison through an isolated xemu disk; loading compatibility is unverified.

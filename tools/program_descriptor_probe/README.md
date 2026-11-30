# Program descriptor experiment

Not integrated. This copies the real executor and vertex-program interpreter;
production sources, native a4f46363, saves and unfinished work are unchanged.

The candidate removes repeated program export and input-mask scanning. It keeps
a dirty flag at all three program-memory/start-address revision sites. Constants
are copied fresh on every accepted export. Vertex reads, order, ownership,
callbacks and completion behavior are unchanged. The program pointer has the
same synchronous callback lifetime as the former stack export. Context-write
and unterminated/invalid programs retain rejection. No guest-data cache exists.

Three CTests pass. Reference/candidate full-executor corpora produce identical
SHA-256 e8263a8e66c391d721d70373c82b86bf56729f65567f3c68030701b94ba04260.
The owning sink compares inputs, indices, program, constants, surface, render
state and textures. Another 15,716 comparisons cover cold/warm metadata, partial
program and constant writes, start changes, context-write mode and invalid ends.

Four same-core ABBA processes time the full executor plus owning CPU sink.
The first workload uses the actual dominant nine-instruction program from the
retained input capture; its geometry and attributes remain synthetic. Other
masks are controls. All input/index digests and copied-byte totals agree.
These are CPU wall times, not GPU duration or native FPS.

| Dominant layout, compact inputs | Reference ms | Candidate ms | Scope |
|---|---:|---:|---|
| 4 vertices | 8.71325 | 8.07320 | 20,000 batches |
| 16 vertices | 18.50340 | 18.36790 | 20,000 batches |
| 512 vertices | 19.91935 | 19.97840 | 1,000 batches |

Of 477 retained dominant-layout callbacks, only 15 have at most four vertices;
the median is 258. The tiny-case gain does not justify a native experiment when
the larger representative case shows no benefit. No more compiler/timing tuning
is planned for this candidate. Cross-frame reuse under exact write tracking is
a different architectural question; no such optimization is established here.

Evidence: private/test_evidence/program_descriptor_01. Generated code, original
license, source hashes and capture/program hashes remain under the build tree.
An initial sandbox parallel MSBuild stalled before compilation; the positively
identified tree was stopped. A single-worker host build succeeded. The initial
Not Run tests are not correctness failures or passing evidence.

Reproduce from the project root with CMake source tools/program_descriptor_probe,
build directory build/program_descriptor_probe and Release configuration.
Optional PROGRAM_DESCRIPTOR_CAPTURE names a retained input-footprint capture;
without it all timing programs are synthetic. Run CTest for correctness; run
reference.exe --bench and candidate.exe --bench for the bounded CPU workload.
Use one worker if MSBuild worker startup stalls. Never infer native gains from
these fixture timings.

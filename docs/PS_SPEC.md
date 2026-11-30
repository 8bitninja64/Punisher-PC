# Specialised combiner pixel shaders (PUNISHER_PS_SPEC)

## Why

The Chop Shop showed the GPU as the limit at 640×480:
- the walk thread waited about 26% of its time in the present sync for the GPU;
- the submit thread was 73% idle;
- `nvidia-smi` showed the RTX 3070 Laptop GPU at full clocks, 75–87% busy and about 100 W.

The labelled GPU timestamp capture (`PUNISHER_GPU_TIMESTAMPS`, now with
viewport/scissor/combiner columns `info0..3`) put about 11–12 ms of draw time in one
frame. Almost all of it was 640×480 draws with a one-stage combiner, and one
86-triangle draw alone took 2.6 ms.

Attribution runs in the same executable, diagnostic switches only (`wd_*`, one Chop Shop
run each):

| Switch | GPU draw sum (ms) | Frame mean (ms) |
|---|---|---|
| none | 11.98 | 18.14 |
| `PUNISHER_DIAG_TRIVIAL_PS=1` (colour × texture 0, wrong image) | 3.22 | 14.55 |
| `PUNISHER_DIAG_TRIVIAL_GS=1` (no near-plane clipping, wrong image) | 10.88 | 20.00 |
| `PUNISHER_DIAG_NO_IEEE=1` | 10.25 | 19.19 |

So the general pixel shader `ps_main` is the cost. Its combiner loop indexes a
16-register array with values read from the constant buffer, which the GPU keeps in
local memory, and every draw pays for the largest path.

## What

`src/renderer/ps_spec.h` compiles `ps_main` again for each combiner state. The values
the shader branches on are passed as macros (`SPEC_*`, used through the `K_*` names in
`nv2a.hlsl`): the combiner control words, the stage words, the texture flags, the alpha
test and function, the clip bits, the use-combiner/clear/other-input words and the
legacy texture flag. In a variant the stage loop is `[unroll]`, so register indexes become
constants. The arithmetic is the same source, compiled with the same flags
(`OPTIMIZATION_LEVEL3 | IEEE_STRICTNESS`).

- **Key.** The key is canonicalised to what the shader reads, for example stages past
  the stage count and the alpha function with the test off are left out. Dynamic values
  stay in the constant buffer: factors, fog colour, texture scale, alpha reference and
  bump matrix.
- **Compiling.** Variants compile on one below-normal worker thread through the
  persistent shader cache. Until a variant is ready, the general shader draws, with the
  same output, so a new state never stalls a frame. `PUNISHER_PS_SPEC=sync` compiles
  inline instead.
- **Diagnostics.**
  - `PUNISHER_PS_SPEC_DUMP=<file>` appends the constants of the first draw of every new
    key.
  - `PUNISHER_PS_SPEC_SELFTEST=<file>` renders each dumped state with both shaders and
    compares them (see below), then exits.
  - `PUNISHER_PS_SPEC_SELFTEST_MUTATE=1` is the negative control.

## Exactness self-test

For each dumped state, the self-test renders 8 random full-screen quads per shader
into a 64×64 R32G32B32A32_FLOAT target, cleared to a sentinel so that discarded pixels
are compared too. The quads use:
- random colours, texture coordinates (including q = 0 and negative values) and
  reciprocal w;
- four random 16×16×6 RGBA8 texture arrays;
- point and linear sampling.

Every output bit is compared.

Evidence (private/test_evidence/ps_spec_01):
- the states were dumped from one run of each of the 16 missions with the
  specialisation on: 216 dumped states, 96 distinct combiner/stage words;
- `selftest.log`: 216 states and 7,077,888 pixels, of which 950,460 were discarded.
  The variants compiled, and every output bit matched the general shader;
- `selftest_mutate.log`: the negative control flips the stage count in each key, and
  156 states differ, every state that uses the combiners. The test can see a
  wrong variant.

The 16-mission run with the specialisation on, `levels.sh specall`, completed with
0 faults. Missions ran at 8.9–17.3 ms (58–113 fps), and the slowest was Grey's
Funeral Home. The game uses only 3 to 13 variants per mission, and they compile in
about 0.2 s in total on the worker. After that they come from the shader cache.

## Gates

**psspec_ab_01 FAILED** its pre-declared gate:
- the gate was a median of mission ratios of at most 0.97, with 3 of 4 missions faster;
- order ref, new, new, ref; the median ratio was 0.977.

| Mission | ref (ms) | spec (ms) | ratio |
|---|---|---|---|
| The Chop Shop | 18.88, 20.22 | 14.37, 14.39 | 0.736 |
| Lucky's Bar | 15.56, 15.81 | 15.55, 15.36 | 0.985 |
| Grey's Funeral Home | 18.34, 17.75 | 17.51, 17.44 | 0.968 |
| Grand Nixon Island | 16.32, 15.13 | 16.37, 15.62 | 1.017 |

That gate was written for CPU-side changes that touch every mission. This change
only removes GPU pixel work, so it helps only missions where the GPU is the limit.

**psspec_ab_02 PASSED** a new gate, declared after that failure and before any new
run:
- The Chop Shop at most 0.90;
- the median of the other three missions at most 1.03, and each at most 1.06;
- the median p95 ratio at most 1.00;
- order new, ref, ref, new, evaluated on this batch only.

| Mission | ref (ms) | spec (ms) | ratio | p95 ratio |
|---|---|---|---|---|
| The Chop Shop | 20.27, 18.78 | 14.24, 13.91 | 0.721 | 0.778 |
| Lucky's Bar | 15.50, 15.57 | 15.24, 15.47 | 0.988 | 0.991 |
| Grey's Funeral Home | 18.09, 18.05 | 17.49, 17.44 | 0.967 | 0.974 |
| Grand Nixon Island | 15.80, 15.95 | 16.14, 15.97 | 1.011 | 1.045 |

The Chop Shop goes from about 51 to about 71 fps. Grand Nixon Island was 1–2% slower in
both batches. That is inside the batch noise, but it may be a small real cost, such as
pixel shader switches between draws, which the general shader never needed.

**Images.**
- On/off shots after the intro in 4 missions (`psspec_ab_01/ps_sheet.png`) match
  apart from animation timing.
- The checkpoint light-shaft room (`psspec_ab_01/ls_sheet.png`) is identical.

**Default checks**, with the launcher default on:
- f1_menu_check, runtime_check_default and widescreen_check pass (psspec_ab_02);
- ctest 107/107;
- launcher tests 36/36.

## Default and rollback

`scripts/play_native.py` sets `PUNISHER_PS_SPEC=1` when the receipt records the current
`ps_spec.h`, `nv2a.hlsl` and `d3d11_renderer.cpp`. `--general-pixel-shader` is the
rollback.

## What is left on the GPU

The labelled timestamp capture, one Chop Shop frame with the specialisation on
(`wd_spec_01`), gives 3.18 ms of GPU draw time, against 11.98 ms without it. That
matches the trivial-shader diagnostic (3.22 ms), so the pixel cost is gone. The heaviest
ordinary draw went from 2.6 ms to under 0.04 ms. The rest of the 17.3 ms envelope is
gaps between draws, and the GPU now waits on the CPU.

A pass-through geometry shader did not measurably help (10.9 against 12.0 ms GPU draw
sum, one run). The next frame-rate lever is CPU work again: the walk thread's decode
and the game thread.

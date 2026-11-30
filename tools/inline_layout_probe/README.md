# Inline attribute layout discrepancy

This offline probe uses the real patched command executor and decoder. It sends
array and INLINE_ARRAY data with float3 position, normal and trailing D3DCOLOR.
The generated observation hook compares values immediately before primitive
dispatch. It does not claim framebuffer equivalence, title reachability or FPS.

Build with `cmake -S tools/inline_layout_probe -B build/inline_layout_probe -G "Visual Studio 17 2022" -A x64`, then
`cmake --build build/inline_layout_probe --config RelWithDebInfo --parallel 1 -- /nr:false`.
Run both executables under build/inline_layout_probe/RelWithDebInfo.
Baseline is expected to exit 1 with three layout failures; candidate exits 0.
The existing upstream backend tests run first in both executables.

Current layout assigns 4*size bytes to signed-short formats 1/5 and packed normal
format 6. Their actual decoders consume 2*size and 4 bytes respectively. For three
vertices this overestimates stride enough to reject the whole primitive (count<3).
The isolated candidate fixes those widths. Float3 remains a passing control;
short4 normalized, short4 unnormalized and packed normal now each yield nine exact
attribute comparisons against array input, including the following color.

Pinned xemu aa54c34cae1c09410d74c69a44210a9867fe2d16 pgraph/vertex.c confirms the
format widths. pgraph/gl/vertex.c aligns each attribute to its component size;
its code labels that alignment FIXME. This probe deliberately uses dword-aligned
formats only. Mixed subword alignment, trailing padding, clipped/lighting output,
and actual title use are not established. No production patch is applied.

The first framebuffer-equivalence fixture was invalid: batch_is_ffp deliberately
excludes inline input, so it did not test equivalent transform semantics. Those
failed logs remain, followed by the corrected decoder-boundary fixture. A build
error in the fixture and a stalled sandboxed MSBuild are also retained. No stale
binary result was used after a failed build.

Evidence: private/test_evidence/inline_layout_01. Generated source and patch
receipts retain the runtime provenance; source copies and license are private.
Next test full mixed-format layout and inline transform selection against pinned
reference semantics before promoting any change. Do not remove the existing
inline transform exception without auditing the title's screen-space inputs.

## Expanded mixed-format and transform controls (inline_layout_02)

There are now four executables. All begin with the upstream backend test.
Baseline, width-only candidate and aligned candidate are expected to exit 1;
transformed exits 0. This is a fidelity comparison, not a performance test.

| Variant | Original layout failures / 4 | Mixed failures / 64 | Output failures / 4 |
| --- | ---: | ---: | ---: |
| Baseline | 3 | 62 | 4 |
| Width-only candidate | 0 | 56 | 4 |
| Component alignment + element bounds | 0 | 0 | 4 |
| Above + fixed transform for inline | 0 | 0 | 0 |

Mixed cases put byte1..4 before short1..4, followed by D3DCOLOR and a trailing
byte1..4 attribute. The payload follows the pinned xemu component-alignment rule,
including non-dword vertex strides and dword padding only at the packet end.
Each case requires 15 exact decoded-value comparisons. The aligned variant also
checks the full element span rather than assuming four bytes for every fetch.
This both rejects truncated wide attributes and admits valid short final elements;
the present fixture exercises the latter, not every malformed-input boundary.

The output control uses the original four normal formats, explicit identity
matrices, enabled lighting and identical array/inline values. Position, reciprocal
w and diffuse float components must match exactly for all three emitted vertices.
The runtime's batch_is_ffp excludes inline input even when fixed transform is
selected. The transformed variant removes only that exception after layout fixes.
The pinned xemu GL draw path binds inline attributes to the existing shader path,
without a corresponding unconditional transform bypass. This is source evidence,
not a measured Xbox hardware oracle or exact pixel comparison.

Do not promote the candidate yet. Inspect retained title packets or a bounded
packet capture for inline mode/composite/position use first: title screen-space
inputs may currently depend on the bypass. Add wide-element truncation and state
restoration controls before integration. The existing native executable, framework
patch stack, saved games and all six unfinished files are unchanged. No game run
was performed. All source changes are generated offline with hashed receipts.

# NV2A bump mapping

The complete asset census identified two supplied pixel programs using
`BUMPENVMAP` (texture shader mode 6). Before this change the D3D11 renderer
stopped on that mode. Their presence establishes a compatibility requirement;
it does not establish a particular mission's use or a previously observed crash.

## Verified semantics and implementation

The pinned [xemu method decoder](https://github.com/xemu-project/xemu/blob/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/nv2a/pgraph/pgraph.c)
establishes that methods `0x1B28..0x1B34`, repeated every `0x40` bytes, send
matrix entries in **00, 01, 11, 10** order. Stage-zero writes are discarded.
Runtime patch 50 records the matrix as 00, 01, 10, 11 in the existing combiner
state. Normal draw-state copies own it, and a matrix change splits queued draws.
No generated game code is changed.

The pinned [xemu shader generator](https://github.com/xemu-project/xemu/blob/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/nv2a/pgraph/glsl/psh.c)
and [XboxXBERecomp generator](https://github.com/TGP482/XboxXBERecomp/blob/cc9edda3a821a4204dc28783f429b88a27ade4f9/runtime/gpu/shaders.cpp)
agree on unsigned-texture input interpretation. Multiply the selected previous
texture's blue/green values by 255; values at least 128 subtract 256; divide by
127. Keep fractional filtered values and the -128/127 endpoint. The matrix
offset is `(00*B + 10*G, 01*B + 11*G)`. Add it to the current texture's
**unprojected** x/y coordinates, then apply the existing linear/normalized
texture coordinate scale. Mode 6 does not divide those coordinates by q.
Project-authored HLSL and scalar raster code implement these rules.

Stage 1 selects stage 0. Stages 2 and 3 use their existing other-input fields;
the input must precede the destination. Mode 7 (luminance), stage-zero mode 6,
forward/self dependencies and bump cubemaps remain explicit D3D11 stops.
This does not add signed-native texture uploads, volume textures, mip/LOD
features or other texture operations. Existing texture ownership, mutation
checks, alias tracking, completion and depth/clipping paths remain in use.

## Offline validation

`test_backend_state` checks every matrix register, stage-zero discard and a
later coefficient mutation through the actual command executor/backend ABI.
It then checks 24 actual scalar raster cases: six valid input selections times
four isolated coefficients, with linear target coordinates and q=2.

`test_renderer --bump` compares real D3D11 output against an independent
double-precision texel calculation for 480 combinations: all six input
selections, two coordinate layouts, five matrices and eight blue/green pairs.
The cases distinguish reversed channels, a transposed/zero matrix and unwanted
perspective division. Two filtered-input cases include a fractional byte and
crossing the signed-byte boundary. Queued matrix and palette edits check both
earlier draw preservation and visibility of the new state.

The same cases run with the optional constant cache and with compact resident
vertex-program drawing. Four separate negative processes must exit 94 with the
specific expected diagnostic; arbitrary failure is not accepted as a pass.

Evidence lives in `private/test_evidence/bump_mapping_01`. The original native
executable, symbols and receipt are preserved in `baseline/`. The first sandbox
build stalled in MSBuild; its log is retained and its verified child process
tree was stopped before the successful authorized rebuild. No game launch or
performance improvement is claimed for this change.

The GPU harness uses its existing simple decoded-texture fixture; it verifies
sampling, channel interpretation and linear/normalized coordinate handling,
not a new proof of Xbox swizzle/format decoding. The actual scalar executor uses
its production decoder in the 24 linear-texture cases.

All **94 native CTests pass in 166.85 s**, plus four patch-stack and four
resource-metadata tests. Native executable SHA-256 is
`4dd552653a1b15708c25a41c5eea3f9f08acf77d1ba93fb295efe354b37b2842`.
The three GPU variants each distinguish 264 reversed-channel, 144 transposed,
468 projected and 300 zero-matrix predictions. The 13 original packaged shader
hashes remain unchanged and now classify without unsupported mode numbers.

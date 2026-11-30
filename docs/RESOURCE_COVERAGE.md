# Offline resource coverage

The read-only census checks supplied assets before broader mission testing:

```powershell
python tools/inventory_game_resources.py private/extracted --out private/analysis/NEW_CENSUS.json
python -m unittest discover -s tests -p test_vpp.py -v
python -m unittest discover -s tests -p test_resource_inventory.py -v
```

Output must be new. It contains private names, metadata and hashes; no member
is extracted or changed. Every VPP member is decoded and hashed, including
members whose internal resource format is unclassified. Duplicate directory
names remain distinct by index. The extraction command continues to reject
duplicates, so a later member cannot overwrite an earlier file.

## Verified Xbox archive layout

The original limited reader accepted only 57 of 163 archives. Ghidra inspection
of the pinned original XBE confirms fixed 2048-byte header/directory sectors,
32-byte directory records and separate decoded/stored lengths. The in-memory
archive walkers use the header's fifth word for member alignment; the disc
reader uses sector offsets for the 2048-aligned archives. Supplied archives
use 64, 2048 or 4096-byte member alignment. Unequal lengths contain zlib streams.

The reader now enforces these observed alignments, directory/payload bounds,
safe names, a 64-MiB member analysis bound, exact decoded length, zlib checksum
and complete stream consumption. Uninterpreted trailing padding is reported.
No archive writer or compressed-asset replacement is introduced.

Ghidra evidence: original header/entry/offset functions at 0016D1D0, 0016D200,
0016D310, 0016D390 and in-memory walkers 000928D0/000A7CD0. Analysis uses the
existing verified XBE-loader project in read-only mode. The first sandboxed
attempt could not write Ghidra's Java preference; the authorized retry succeeds.
No original image/project code is changed.

[Punisher.VPPTool source](https://github.com/ermaccer/Punisher.VPPTool/blob/master/source/Punisher.VPPTool.cpp)
provided a useful compression/layout lead. Its use of the alignment value for
header/directory placement does not match the supplied Xbox 64-byte archives;
the Xbox loader and actual data checks determine our reader. No code copied.

## Complete census after 4287b99

`private/analysis/resource_inventory_01/census.json` validates all 163 archives,
57,320 members and 56,826 compressed streams, with zero archive errors in
13.031 s. Ordered duplicates in perm_mot.vpp are preserved. All 62 previously
extracted table-member hashes remain equal. All source archive hashes match
again afterward; native executable and original XBE hashes remain unchanged.
Thirteen Python tests pass, including truncated/checksum/length failures and
malformed metadata. Existing-output rejection preserves the completed census.

There are 1,707 XEG texture containers. The original loader accepts version 8;
1,705 are classified, with 26,552 texture records (including repeated assets):

| Original GPU format | Records |
| --- | ---: |
| 0x0B (paletted) | 25,879 |
| 0x06 | 470 |
| 0x02 | 203 |

The mapping is derived from the original 00179980 switch and dispatch bytes,
not from PC format names. Original 0016AE50 establishes 48-byte records after
the 32-byte header; 001799E0 establishes dimensions, format and mip fields.
Two version-7 XEGs in thp_guns.vpp remain explicitly unclassified. Their archive
payloads still validate. Presence does not establish runtime reachability, and
they are not converted or silently treated as version 8.

All 13 supplied PSB0 shaders have the expected 244-byte shape. Their 60-word
definition layout agrees with the pinned XboxXBERecomp shader reader. Two
definitions request texture stage mode 6: embm.xpu at stage 2 with input 1,
and embm_mask.xpu at stage 3 with input 2. At census checkpoint a0fd8aa the
native D3D11 renderer stopped on this mode. Patch 50 adds verified register
delivery and 2D mode-6 sampling; scalar/GPU/mutation and all 94 native tests pass.
This closes a static compatibility gap, not an observed later-mission crash.
The other packaged modes are 0, 1 and 16. All 13 definitions recheck unchanged
and now classify without unsupported modes; the original census is retained.

See BUMP_MAPPING.md for implementation and bounded evidence. The optional
`test_renderer --pixel-program FILE...` fixture now checks all 13 original
definitions (832 controlled input cases) against scalar combiner/texture-stage
reference output, with at most one byte of channel error. Eight malformed or
unsupported definitions are rejected; no runtime change or game launch.
Private evidence is in packaged_pixel_programs_01. Embedded constants are kept
in the first case, then runtime constants/textures/colors are varied without
changing program instructions. This checks point-sampled synthetic textures,
not actual material bindings.
Full resource decoding/rendering,
asset reachability and campaign acceptance remain separate.
The census does not establish performance or visual equivalence.


## Packaged vertex programs

All nine supplied .xvu files have ordinary 0x2078 vertex headers, 155 total
instructions, exact count/length agreement and the final bit only on the last
instruction. The interpretation agrees with the pinned SDK CreateVertexShader
reader. `tools/xbe_shader_probe/vertex_asset_corpus` generates 64 controlled
input/constant cases per program, preserving every instruction byte. The existing
`vertex_compare` pipeline passes all 576 cases in both full and packed layouts.
All 32 components are checked per case; exact CPU replay and the documented
absolute/relative GPU tolerance pass. All outputs are finite and each program
has 64 distinct output records. The malformed-input and stale-oracle controls
pass. See tools/xbe_shader_probe/README.md and private evidence
packaged_vertex_programs_01. No runtime change, original-hardware equivalence,
real material bindings or gameplay acceptance is implied.

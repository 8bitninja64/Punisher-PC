# Isolated xemu DSP interpreter probe

This builds the unmodified C interpreter from xemu v0.8.139, commit
`aa54c34cae1c09410d74c69a44210a9867fe2d16`, as a small independent executable.
It does not link into The Punisher, boot xemu, or require BIOS/HDD/game files.

The donor remains in an ignored sparse checkout:

```powershell
git clone --filter=blob:none --depth 1 --sparse --branch v0.8.139 https://github.com/xemu-project/xemu.git external/xemu-reference
git -C external/xemu-reference sparse-checkout set hw/xbox/mcpx/apu/dsp
python scripts/probe_xemu_dsp.py --name NEW_EVIDENCE_NAME
```

Use a new evidence name; existing results are not overwritten. The script checks
the donor revision and absence of source edits, records compile arguments/source
hashes, and bounds compilation/execution. The default compiler is the installed
VS2022 Clang; `--compiler` selects another compatible compiler.

The small host headers supply standard C declarations, explicit little-endian
loads/stores and disabled diagnostic tracing. Every DSP instruction, register,
memory access and opcode cache action uses the actual donor implementation.

Initial result: 29 checks pass. An intentional `--no-execute` control fails nine
execution assertions. Cases cover separate X/Y/P spaces, mix-buffer aliases,
peripheral callback values, reset, NOP, immediate arithmetic, REP, JSR/RTS and
program-memory replacement after decoding. These are transport/functional checks
with synthetic programs, not exhaustive instruction or real-hardware validation.

The probe also compiles the unmodified donor `dsp_dma.c`, `dsp.c` and `dsp_c.c`.
An additional 284 DMA checks cover X/Y/P descriptors and payloads in both
directions, 16/24-bit formats, circular wrap/writeback, four stereo FIFOs,
chained descriptors, freeze/unfreeze, completion and program-cache invalidation.
The completion assertions describe xemu's three-read model, not measured hardware
timing. Another 26 checks exercise actual wrapper bootstrap, peripheral DMA,
frame/halt flags, residual cycle accounting, reset and VM-state restoration.
All 339 checks pass. Disabled DMA fails 270 assertions; disabled bootstrap fails
four. The initial bootstrap control encountered donor uninitialized-memory poison;
the fixture now seeds valid 24-bit sentinels before testing omitted transfers.

Host adaptation additionally supplies allocation aliases and one C-backend
selection setting. Attempting to select the omitted JIT aborts explicitly; it
cannot report successful execution. The reference donor checkout stays unchanged.
Evidence: `private/test_evidence/xemu_dsp_transport_02` (successful build and all
three failing controls), with the earlier failed control retained in `_01`.

Remaining integration gates: GP/EP CPU MMIO, physical scatter/gather callbacks,
frame scheduling, actual title DSP workloads, output comparison and CPU cost. The
current runtime ignores most GP/EP MMIO and bypasses effects; a working isolated
interpreter does not complete those missing connections.

Provenance: [xemu source at the pinned commit](https://github.com/xemu-project/xemu/tree/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/mcpx/apu/dsp/interp).
The interpreter carries GPL-2.0-or-later notices (Hatari/ARAnyM/xemu ancestry).
They remain intact in the donor checkout. Its compiled probe is private; do not
describe this reference core as MIT or silently fold it into the game's runtime.

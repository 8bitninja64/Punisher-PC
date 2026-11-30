# Original GP graph through the device interface

`src/audio_gp_transport.c` connects the unmodified pinned xemu C DSP core to
CPU memory windows, reset/bootstrap, physical scatter/gather and FIFO callbacks.
The caller must serialize operations. Bus and execution-budget faults are sticky
until reset; they never acknowledge a guest command as successful. Its source is
GPL-2.0-or-later; device behavior is adapted from the LGPL xemu gp_ep.c, with
attribution in the source. The donor licenses remain intact.

```powershell
python scripts/probe_audio_gp_transport.py --name NEW_TRANSPORT_EVIDENCE
python scripts/probe_title_gp.py --name NEW_TITLE_EVIDENCE --decoded private/test_evidence/punisher_dsp_reverb_compare_02 --reference private/test_evidence/xemu_audio_capture_02
```

The first probe uses synthetic programs and real DMA: 53 checks pass; omitted
bootstrap fails four. The second extracts the original bootstrap from the
hash-verified private XBE and replays its reset/upload sequence, using the actual
SDK decoder's private artifacts. No original file or donor source is modified.
It runs all six effect programs without fixture terminators or code patches.
All title bytes and trace output remain under ignored private/.

Evidence `title_gp_bootstrap_verified_02`: 64 completed graph frames, all 1,824
code words exact, actual doorbell cleared, all 14 reverb delay lengths matching
the original-title xemu capture, initialized flags, 6,858 nonzero mix words.
Omitting the CPU doorbell request fails the upload-descriptor assertion (exit 2).
No FIFO output occurs: this bootstrap writes six output channels to scratch.
These are device/state checks, not audible fidelity or game performance claims.

The initial verification wrongly used the CPU-advertised bootstrap length as
the program destination. Actual original bootstrap instructions build a DMA
descriptor at X:$12 with destination $2971 (P:$171) and call P:$171. The host
descriptor advertises P:$173, two words later. Verification now reads the actual
DMA descriptor and checks its expected destination and count before comparing
code. Earlier assertions and traces are retained; donor poison/assertions and
original instructions were not suppressed. Do not change the game descriptor
based on this observation: its program pointer is not the execution entry.

Native serialized MMIO, physical alias routing and frame scheduling are now
integrated opt-in. See `docs/AUDIO_GP_JIT.md` for acceptance and remaining gates.

## C interpreter compatibility correction

The native C backend now includes the reviewed IFcc/IFcc.U correction generated
by `scripts/prepare_dsp_ifcc.py`; the pinned xemu checkout remains unchanged.
The original C backend is retained as a synthetic negative control. See
`docs/AUDIO_DSP_CONDITIONAL.md` for instruction and complete native-trace proof.
The existing JIT DLL uses its unchanged, correct conditional implementation.

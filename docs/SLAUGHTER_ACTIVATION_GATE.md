# Slaughter activation and bounded effect validation

The checkpoint's ordinary Slaughter refusal is explained by insufficient charge,
not a demonstrated graphics failure. Original-XBE analysis and a current-build
negative/positive control establish this for the tested checkpoint. The subsequent
effect test passes with explicitly modified diagnostic charge; the subsequent ordinary earned-charge and activation gate passed separately
in `combat_charge_live_02` (see COMBAT_CHARGE_GATE.md). Subsequent same-target lethal-hit and banked-reward evidence is recorded in
VERIFIED_ACTOR_DAMAGE.md; broader mission coverage remains unverified.

## Original requirements

Ghidra's read-only original `0010DF90` action dispatcher handles Slaughter in case
`0x1F`. Its shared entry checks and this case reject several player/action states,
including states 3, 4 and 6, unsuitable camera/entity conditions, and certain
weapon/animation transitions. These predicate meanings are not all resolved; do
not bypass them or claim a complete semantic inventory from decompiler names.

The narrow charge gate is unambiguous in original instructions `0010F3EF` through
`0010F42F`: active byte at player+`0x1F3`, flag `0x10000` at player+`0x28`, and
float charge at player+`0x1460`. With Slaughter inactive, charge must be positive
and at least 2.0. Original constants `003815DC` and `003815F0` contain 0.0 and 2.0.
The configured maximum at `0038DC4C` is 20.0 in this scene. Original `00100B00`
copies that maximum into charge when its existing Slaughter cheat is enabled;
normal active-mode logic drains charge and calls the exit path. These are title
rules, not proposed native substitutions.

Generated counterparts agree: `recomp_0020.c` around line 24260 contains the
charge gate, `recomp_0019.c` around line 24579 the original cheat-fill behavior.
Private generated code is inspected, never edited. A retained historical dump
already contained charge 1.5374999046; its age was explicitly labeled before use.

## Current-build control and diagnostic setup

Native SHA-256:
`b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e`.
The immutable section-2 fixture was copied into `slaughter_effect_02`; the current
compact transport, protection leases and GP-JIT settings were retained.

After resuming, an ordinary Y press leaves charge 1.5374999046 and active=0.
The diagnostic then writes exactly four bytes: player+`0x1460` becomes 20.0 in
this isolated process. It verifies executable identity, original threshold bytes,
player identity, unchanged below-threshold charge, unpaused state and configured
maximum before writing. No cheat flag, timer, enemy, completion or rendering
state is patched. A second ordinary Y press enters the original activation path.
This setup is not normal gameplay acceptance and is not integrated into the
launcher, native executable or ordinary save profile.

The active flag becomes 1 with charge 19.9578, then charge drains to zero and the
flag returns to 0 roughly 20.1 seconds later. Scene 00005 visibly contains Frank,
knives, the room and the Slaughter presentation; 00010 shows normal color and
shotgun rendering after expiry. Score stays 2276 and ammo 8; no kill is claimed.
Health restoration during the effect is visible, consistent with the title's
existing behavior, but is not independently compared against Xbox hardware.

The 180-second-bounded session finishes in 116.969 seconds, exit zero with the
controlled 30-flip exit, no logged faults and unchanged immutable save fixture.
The session helper now records its own child PID, avoiding guessed/reused PIDs
for external diagnostics. No native code changed; the existing 95/95 CTests
still describe this executable and were not unnecessarily repeated.

## RenderDoc evidence and workflow correction

RenderDoc was requested immediately after observed activation, approximately
88 seconds into the runtime input sequence, and completed within the test.
The capture is 72,409,434 bytes, SHA-256
`5bd1fa93593de0105542fd44c0d4832e492859dd8a7a2d9fc529b3b35e01db3d`.
Offline replay completes with 308 D3D11 draws. The capture records activation's
bright transition, not a later steady Slaughter frame; later live screenshots
provide that separate observation.

Draw event 9078 has stage program `0x201`: stage 0 mode 1 and stage 1 mode 16,
the dependent-GB lookup involved in the historical defect. Its bound source is
640x480 (`ResourceId::895`) and the lookup texture is 256x1 (`ResourceId::581`).
The exported source contains the actual room/transition image, rather than an
empty image. Pipeline inspection retains shaders, bindings and target previews.
RenderDoc reports no debug messages in this capture; that is not a substitute
for an enabled D3D validation layer or hardware equivalence.

The replay script's decoder recognized only historical 592-byte bridge constants.
Current `src/renderer/d3d11_renderer.cpp:71` appends 64 bytes of bump matrices,
with an explicit 656-byte assertion. The offline decoder now accepts those two
reviewed layouts and exposes the appended matrices. Before/after replay changes
decoded selected states from 0 to 9, including event 9078; final pixels are
byte-identical (SHA-256 5047772412bd2f3901766ac3f6149c5a11eead2043814ad8307b803a8f0874e0).
This is a verified reporting fix, not a rendering optimization. Replay counters
are offline GPU measurements and are not claimed as live frame time or FPS gains.

## Reproduction and next gate

Private evidence includes `slaughter_requirements_01` (Ghidra exports, exact
instructions, historical state, contract and diagnostic driver),
`slaughter_effect_02` (inputs, state samples, mutation receipt, scenes and .rdc),
`slaughter_replay_02`, `slaughter_replay_layout_02`, `slaughter_pipeline_02` and
`slaughter_effect_pipeline_02`. The private driver requires its uniquely named
isolated session; never apply its setup to an ordinary play session.

Use `scripts/replay_d3d11_capture.py` and `scripts/audit_renderdoc_frame.py` to
revisit this capture without another playthrough. No additional effect replay or
runtime workaround is justified by this result. Next work is bounded ordinary
combat/charge acquisition and interaction coverage, using the identified player
state to distinguish input/navigation problems from native defects. Full mission
completion, sustained combat and broader fidelity remain unverified.

## Activation prerequisite follow-up — 2026-11-18

Read-only Ghidra exports in `slaughter_predicates_02` extend the original-XBE
trace; no native changes or new gameplay run were needed. The existing bounded
effect and ordinary-charge tests already satisfy the requested activation gate.
The retained capture, eleven frame hashes, executable identity and six unfinished
file hashes were revalidated with `slaughter_predicates_02/revalidate.py`.

Original instructions 0010F347–0010F42F establish this case-specific order after
the dispatcher shared checks:

| Check | Original requirement | Confidence / limit |
| --- | --- | --- |
| Player +1458 | Not 3, 4 or 6 | Exact values; semantic state names unresolved |
| Camera +238 | Equals 1 | Required at dispatch; do not assume all camera modes allow Y |
| Actor +AE8 | Bit 10 clear | Exact mask, semantic name unresolved |
| 00045440 and 00045470 | Both return false in AL | Actor +90 and IDs +4A4/+4AC feed 00193B80; positive XMM0 rejects |
| 000454A0 | Actor state object (+280), field +4 is not 3 | Original SETZ AL; high EAX bytes are not a Boolean result |
| Weapon condition | If either weapon +8 equals 12 hex, helper checks first slot +4D0, field +8C against 9 | Caller explicitly sets ESI=9, EDI=0; a true result rejects |
| Already active | Separate exit/toggle path, not fresh activation | +1464 and +1468 gate that path; no new toggle acceptance test |
| Inactive | Player flag 10000 clear, charge positive and at least 2 | Existing ordinary negative and earned-charge positive controls |

The shared helper 00193B80 returns its meaningful scalar in **XMM0**. Its
Ghidra-inferred integer return is misleading: original instructions search a
0x2C-stride entry list, compute and clamp a signed difference to nonnegative,
convert it to float, and apply two scaling constants. Invalid IDs or absent
entries return zero in XMM0. These facts resolve the predicate mechanics, not
the gameplay names of the two IDs. The generated caller agrees with original
register setup (`private/generated/xboxrecomp/recomp_0020.c`, loc_0010F3D5).
Do not replace this helper with the decompiled integer-return expression.

A first follow-up export failed because the batch launcher split the combined
script path. A single private script directory resolved it; both logs remain.
The project database was opened read-only throughout.

Existing RenderDoc event 9078 and its pipeline/source exports remain the effect
rendering evidence. Scene 00005 was inspected again: Frank, knives and room are
visible during the effect. This is not Xbox-equivalent pixel validation. No new
capture or replay was justified by a new rendering discrepancy. Next functional
gate remains mission navigation/checkpoint progression, not another activation-only
boot; no threshold, synchronization or correctness checks were weakened.

# Ordinary combat/charge gate and trigger-sharing failure

The first ordinary-combat attempt, `combat_charge_live_01`, was interrupted
by the capture harness; it did not produce a verified kill or earned charge.
The corrected ordinary activation gate passed below; later lethal-hit and banked
reward gates passed in VERIFIED_ACTOR_DAMAGE.md. This is distinct from the successful diagnostic Slaughter effect
test in SLAUGHTER_ACTIVATION_GATE.md.

## Evidence and bounded attempt

Original read-only Ghidra exports identify charge-award paths in `000F04F0` and
generated references in `0003C9F0`. Positive rewards are multiplied by the original
approximately 0.005 constant and path-specific factors, added to player+0x1460,
and capped at the configured maximum. This does not justify assuming every kill
has the same reward. Player+0x14F8 was considered as a score observation but the
retained dump value did not match the HUD; it was not used as a score oracle.

Historical `snapshot_control` successful combat used `rthumb` fine aim, unlike
the recent failed navigation route. The new run used the immutable checkpoint,
native b73a7619, normal input and read-only charge observations. No charge, health,
enemy, save or gameplay state was patched. Its process ceiling was 240 seconds;
the observer's planned window was 110 seconds after checkpoint pause.

Fine aim, camera rotation and firing are visually confirmed. Ammo goes from 8
to 6 to 4; scene 00028 shows a visible enemy right of the reticle. Score remains
2276, and all retained charge samples remain 1.5374999046. The final requested
right/down aiming and four-shot sequence has no corresponding PAD live entries;
it arrived after interruption and must not count as executed. Last successful
observer sample was at 89.063 seconds of its window. No Slaughter activation,
kill, earned charge or controlled exit is accepted.

## Root cause and fix

The helper attempted to unlink `capture.trigger` while the native reader held it
open. Windows returned sharing violation 32. The old loop propagated that error,
ran its child-cleanup finally block, then skipped normal report generation.
The observer subsequently received partial-read error 299. That observation is
not evidence of a new native memory bug. There are no logged native fault markers;
the original helper did not retain the native exit code, which remains unknown.

`scripts/capture_trigger.py` now retries only Windows sharing/lock errors 32/33,
without blocking the polling loop. `checkpoint_session.py` enforces a two-second
release deadline. Persistent locks and unrelated errors still fail. Its exception
path now retains an orchestration error, child-stop reason and full report, then
uses the existing exact-build preservation path for a failed child. A cleanup
caused by an orchestration error is no longer mislabeled as an outer timeout.

`python scripts/test_capture_trigger.py` passes four tests: real CreateFileW
sharing denial then successful release; narrow retry/error discrimination;
persistent contention with bounded failure/report; and unrelated access error
with child cleanup/report/build preservation. Session lifecycle cases use a fake
child and isolated fixture; they are not game runs. Test scratch directories stay
under private/test_evidence. No additional playthrough was needed to reproduce or
verify this harness defect. The native executable and renderer are unchanged.

Private evidence: `combat_charge_01` (original-code trace, contract, observer,
tests) and `combat_charge_live_01` (inputs, frames, samples, reconstructed
interruption report and exact interrupted_build). The immutable fixture and all
six unfinished paths remain unchanged. The failed run's original missing report
is explicitly represented; the reconstructed report does not invent an exit code.

Next use the corrected harness and observed aim direction for one bounded normal
combat control. Success still requires a visible kill/score increase or directly
observed earned charge, followed by ordinary Y activation if charge reaches 2.
Do not repeat the prior movement route or count another input-only smoke as combat.

## Ordinary charge and activation control passed

The corrected harness completed `combat_charge_live_02` on unchanged native
`b73a7619` in 232.266 seconds (240-second ceiling), exit zero, controlled 30-flip
exit, no logged faults and unchanged immutable fixture. All six unfinished files
match their retained hashes. The observer used read-only process access throughout;
there was no charge, health, enemy, save or gameplay-state write.

Fine aim and short left/down corrections placed the visible target near the
reticle. During ordinary firing, charge rose from 1.5374999046 to 2.0374999046 at
observer elapsed 55.515 seconds. The HUD still showed score 2276, so this is a
directly observed earned-charge result, not a confirmed kill or score award.
Neither the precise award call site nor all reward conditions were sampled live.

An ordinary Y input at runtime 168016 ms activated Slaughter. Eleven 200-ms
samples show active=1; the first has charge 1.921421 at observer elapsed 84.094 s.
At 86.297 s, charge is zero and active=0. These are asynchronous observation
bounds, not an exact duration measurement. Scene 00059 visibly shows Frank with
knives and the effect; subsequent samples and frames return to ordinary mode.
This closes the earned-charge-to-activation gate for this fixture without the
diagnostic charge modification used in `slaughter_effect_02`.

Evidence: session manifest/report, `charge.jsonl` (696 samples),
`charge_summary.json`, `preservation.json`, actual PAD log and input file. The
private driver is `combat_charge_01/observe_retry.py`; further aim corrections
and Y were appended through the existing live input hook. An extra capture
trigger produced a short burst of retained frames; screenshots are diagnostic,
and no timing or FPS acceptance is inferred from this run. No new RenderDoc
capture was required: the existing Slaughter capture and pipeline audit already
answer the relevant binding question.

The earlier failed session's five partition scaffolds were retired only after
full-hash verification against sparse recovery data under
`private/analysis/storage_combat_retry_20261118`. Actual saves, unique evidence,
and the interrupted executable/PDB remain preserved.

Next prioritize a repeatable confirmed combat/interaction checkpoint and broader
mission coverage. Do not repeat activation-only boots or change original charge
thresholds. The current result does not establish mission completion, sustained
combat performance, Xbox-equivalent image output or uncensored behavior.

## Newly supplied archive

`the_punisher_gore_patch.zip` appeared as a new untracked file and is preserved,
not staged. SHA-256: c5604f876686a8d71b5d523d126bdd65196149297106d6d4e8d7cedbfabcf3c3.
Its directory lists US/UK PC patch executables and tables, not an Xbox patch.
Python zipfile and Windows tar cannot decode its Deflate64 members. Only its
directory and hash were read; no payload was executed, applied or modified.
It remains a possible restoration reference, not verified Xbox behavior.

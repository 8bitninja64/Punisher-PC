# Current-build bounded section restart

Native 13515c00cbe9b8f55d8e84c1ba197108b5e271f363d095b6467b72250d5f2b56
completed one normal-menu Restart Section scenario in 176.485 seconds, within a
240-second runtime watchdog and 245-second outer bound. Exit zero, controlled
30-interval finish, immutable baseline fixture unchanged. No logged crash/fault,
unresolved indirect call or unhandled exception was found. This is functional
evidence, not quiet timing; sparse frame capture was enabled throughout the test.

Observed sequence (hashed frames in functional_review.json):

1. scene00005: Crackhouse section-2 pause menu, score 0002276, ammo 008.
2. Resume and two right-trigger pulses; scene00013 shows ammo 006.
3. Start, Down, Down, A selects Restart Section; scene00019 shows confirmation.
4. Left and A confirm Yes; scene00027 returns to the same checkpoint with ammo 008.
5. One right-trigger pulse; scene00033 shows ammo 007, confirming post-reload input
   and firing. Score remains 0002276; no enemy kill is claimed.
6. finish.trigger requests the existing benchmark's controlled 30-flip exit.

Input events and exact times remain in run.log and input.txt. Screenshot review
was manual; the harness does not infer gameplay acceptance from process exit.
The paused menu background also displayed 008 after the two shots, so the ammo
assertion uses unpaused frames on both sides of the actual confirmed restart.
No claim about pause-background freshness is made without an original comparison.

Command:
```
python scripts/checkpoint_session.py --name reload_current_01 --reference-manifest private/test_evidence/quiet_current_gate_01/manifest.json --seconds 240
```

The helper reuses the hash-verified executable and configuration, creates isolated
saves from the verified fixture, and exposes the existing RECOMP_PAD_LIVE test
hook. It captures at most 60 sparse bursts and has a fixed watchdog. It does not
change guest state directly, patch gameplay, grant invulnerability or weaken
completion/coherence/error handling. Native source and all six unfinished paths
remain unchanged. The exact executed helper is retained as executed_session.py.
A subsequent reporting refinement returns failure unless the process reaches its
controlled exit with an unchanged fixture and no recognized faults; it was syntax
checked and checked against this retained log, not used to claim another game run.

Evidence: private/test_evidence/reload_current_01. This does not verify death/reload,
the old rare host TLS fault, sustained combat, Slaughter/interrogation on the
current build, full mission completion or simulation timing against Xbox.
Next use one bounded combat/effect scenario with a concrete assertion, preserving
failure evidence. Do not repeat idle benchmarking or this successful reload loop.

Storage is 96.7391 decimal GB. Completed quiet_current_gate_01 partitions were
archived and fully reconstruction-hash verified before retirement; recovery scripts
and extents are in private/analysis/storage_reload_gate_20261118. Original assets,
ordinary saves and active play profile were not changed.

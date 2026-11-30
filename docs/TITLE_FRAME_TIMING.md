# Title frame timing audit

The original game computes a variable elapsed-time delta. A higher completed-flip
rate alone is not evidence that gameplay runs faster. Read-only Ghidra inspection
of the original XBE identifies the timer path below; the generated native
counterparts preserve its constants and arithmetic. This audit does not yet prove
every gameplay consumer or every time-scale transition correct.

## Original contract

- `00187CD0` initializes the title clock. `00187D60(units_per_second)` reads the
  original RDTSC-backed performance counter, subtracts a shared origin, multiplies
  by the requested units and divides by 733333333. It also handles a counter that
  moved backwards. The returned value is 32 bits; it is not an unlimited-duration
  timestamp. Numerous callers request microseconds for local profiling.
- `00187730` initializes default delta 1/30 second, minimum 1/120 second,
  maximum 0.25 second, and time-scale divisor 1.0. These are original XBE float
  constants, not values inferred from observed FPS.
- `001877B0` reads elapsed microseconds, differences the previous reading, and
  converts with the original float constant approximately 1e-6. It records raw
  delta at `0038EBF4`, clamps the working delta, records the pre-scale value at
  `0038EBFC`, and divides by `0038EC08` to produce `0038EBF8`.
  Its minimum-delta branch can sleep/re-read once, then impose the minimum.
  Slow frames above the configured maximum therefore do not contribute their
  entire wall duration to simulation. Do not remove that original clamp.
- `00187E50` consumes both scaled XMM0 and the unscaled stack argument. It carries
  fractional milliseconds across calls. `0038EC20` and `0038EC24` advance only
  when suspension count `00BA7C9C` is zero; `0038EC28` advances independently of
  that suspension count. These names describe the inspected arithmetic, not
  every subsystem's use of those fields.
- `000965A0` increments the suspension count and `00096660` decrements it through
  the title's pause/resume state machine. The separate screenshot path
  `00096F00` brackets its work with the same count. Thus a stopped accumulated
  timer while paused is intentional, even if frames and raw time still advance.

Ghidra's inferred C signatures lose some register and x87 arguments. Conclusions
above were checked against instructions, especially the XMM0/stack inputs to
`00187E50`. Private exports initially labeled FrameLoop/MainLoop are merely
candidate labels; those early candidates were rendering functions, not identified
main loops. They are not evidence for the simulation timing contract.

## Measurement

`scripts/sample_guest_timers.py` uses only process-query and memory-read access.
It checks the executable hash and private, reviewed constant bytes before reading
bounded blocks every 100 ms for at most 60 seconds. It neither suspends threads
nor writes target memory. A private spec supplies addresses; the native mapping
offset comes from that run's startup log and is checked against constants.

Snapshots are asynchronous and not transactional. Never sum sampled deltas:
polling can repeat or skip frames. Compare accumulated timer differences with
the host monotonic interval over stable pause/scale windows instead. Transitions
and unusually long reads must be excluded or reported. This is a simulation
cadence diagnostic, not a quiet performance benchmark or GPU measurement.

Transport validation passes a ten-sample self-process fixture with exact integer
and float decoding. An invalid executable hash is rejected before output is
created; an unreadable address raises an error. These tests validate the tool,
not gameplay.

Evidence: `private/test_evidence/frame_delta_01` contains original-XBE Ghidra
exports, source references, constants, private sample spec and transport tests.
The original title hash remains
`890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3`.
No runtime behavior was changed by this audit or sampler.

## Current-build live result

`timer_live_01` ran native b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e
with the existing compact transport, protection leases and GP-JIT configuration.
450 read-only samples cover 45 seconds, including two pause/resume cycles. The
four stable windows exclude transitions; divisor remains 1.0 throughout them.

| Window | Host duration | Scaled timer advance | Unscaled timer advance | Independent timer advance |
| --- | ---: | ---: | ---: | ---: |
| Paused 1 | 6900.660 ms | 0 ms | 0 ms | 6918 ms |
| Unpaused 1 | 8899.894 ms | 8909 ms | 8909 ms | 8909 ms |
| Paused 2 | 6900.072 ms | 0 ms | 0 ms | 6917 ms |
| Unpaused 2 | 8899.579 ms | 8915 ms | 8916 ms | 8915 ms |

All windows pass the recorded gate: stable expected suspension/divisor, at least
6.5 seconds, active counters within 5% of host elapsed time, paused gameplay
counters unchanged, and reads shorter than 10 ms. Largest read in these windows
was 0.515 ms. Active counter differences are within 0.2% of elapsed host time;
the small endpoint differences are consistent with asynchronous frame sampling.
This establishes normal basic clock rate and pause semantics in this scene. It
does not establish all animation/AI consumers, altered time scales, long-session
counter wrap, or hardware-equivalent slow-frame behavior. No pacing fix is justified.

The session completed in 137.484 seconds with exit zero, controlled 30-flip exit,
no logged faults and unchanged immutable save fixture. Scene 00013 shows the
pause menu; 00022 shows the resumed checkpoint with score 2276/ammo 8. The
previous 95/95 native CTests still apply to this unchanged executable; they were
not rerun for a Python read-only diagnostic. This capture is not a speedup test.

Reproduction uses the current session reference, `scripts/checkpoint_session.py`
with a 180-second ceiling, and the retained private `run_timer_session.py`.
The latter's PID must be replaced with the new session PID; never reuse it blindly.
The exact sampler command, raw samples, inputs, criteria, reports and scene hashes
are retained under `private/test_evidence/timer_live_01`.

The historical TLS failure still has no register snapshot or matching dump;
CRASH_EVIDENCE.md already records that limitation. Re-inspection provides no new
causal evidence and does not justify seeking another crash by repeated play.
Next trace Slaughter activation prerequisites in original title code and reuse
retained effect fixtures before another combat/effect attempt. Do not repeat this
cadence capture, tune global time scale, or infer speed from combat difficulty.

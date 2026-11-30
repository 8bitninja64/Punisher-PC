# Original listener conversion replay

`scripts/probe_audio_conversion.py` selects the reviewed 14-function direct-call
closure of the original coefficient converter through the pinned recompiler's
supported metadata inputs. No generated body is edited. The small generated
source, original mapped data, captures and outputs stay under private evidence.

The harness supplies the same 48-byte listener and only changes the 0x118 bytes
that original GetEffectData supplies. It checks stack/callee-saved registers and
state-buffer sentinels. The original floating-point helpers and constants run,
with the native runtime's default 0x037F control word; no host effect substitute.

`audio_conversion_02` has three exact 264-byte results: zero GP matches the native
capture; captured GP and initial image GP each match xemu's original-title capture.
The zero-GP negative control differs from xemu in four dwords. Thus missing GP
state explains these observed coefficients without changing translated math.
This startup listener is muted. The result does not validate every listener,
floating-point case, DSP state update or audible output.

```powershell
python scripts/probe_audio_conversion.py --name NEW_EVIDENCE_NAME --native private/test_evidence/native_audio_capture_01 --reference private/test_evidence/xemu_audio_capture_02 --image-state private/test_evidence/punisher_dsp_reverb_strict_01/effect_0.state.bin
```

Native game code/binary and user firmware are not changed or launched by replay.

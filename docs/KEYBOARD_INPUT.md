# Windows keyboard button timing

## Input-to-USB integration coverage (after 954f5fd)

The offline `input_usb_chain` CTest builds the actual Windows XInput adapter,
keyboard, mapping, disabled raw-mouse path and USB report implementation.
Deterministic substitutes replace only the three Windows XInput endpoints;
independent expected packets verify all buttons/four ports, signed-axis
extremes, analog pressure, pad/keyboard merging and disconnect/reconnect.
Physical and keyboard holds each last 1,000 polls, including movement, camera
and firing. Release, opposite directions, the focus-clear entry, short taps,
short endpoint buffers and rumble forwarding/status also pass: 6,494 checks.
Five targeted input CTests pass in 0.28 s, with evidence in input_usb_chain_01.
No device is opened or vibrated. This does not test physical hardware, actual
window messages, OHCI DMA or the original title's response. Runtime unchanged.

## Original short-tap correction

Actual launcher checks reached the title/attract sequence and exited normally,
but short injected Enter taps did not open the menu. A focused run with the
existing window/input diagnostics logged VK_RETURN arriving and keyboard mode
enabled. The old table stored only current key state: a down/up pair drained
between guest polls disappeared. Scripted USB-pad success did not cover this path.

Framework patch 39 adds an optional Windows button minimum, selected by the local
play launcher with `RECOMP_KEY_TAP_MS=50`. The upstream default is zero. Values
outside 0..250 ms or malformed values disable the option; the setting is read
once. This is a host keyboard accommodation, not a change to the guest input code
or the physical controller path.

- Digital and pressure-button keys retain a short press until 50 ms from the
  first key-down message. Analog button pressure remains 255.
- Movement and camera keys keep their exact held-state behavior.
- Repeated key-down messages do not renew a hold. Physical holds longer than
  the minimum release immediately. Very rapid repeated taps can merge within
  that minimum, as expected from the held-state pad interface.
- Focus loss clears held and pending states immediately. Raw held-key diagnostics
  remain distinct from the padded button state. Windows event/poll access and
  packet increments share an SRW lock.
- Unsigned elapsed-time comparison handles the 32-bit millisecond wrap. Expired
  pulses are cleared so they cannot reappear on a later wrap.

`tests/test_keyboard_taps.c` uses a deterministic clock and the actual keyboard
mapping source. It covers all 16 button keys, pressure, simultaneous buttons,
movement/aim release, autorepeat, long holds, focus loss and timer wrap. The
unchanged source fails the short-tap checks; both sources pass the zero-minimum
control. Existing upstream keyboard and frozen-map tests are included in native
CTest with the original setting. Evidence is kept under
`private/test_evidence/keyboard_taps_*`; launcher logs are under `private/play/logs`.

The first two launcher runs verified initial save seeding, subsequent preservation,
normal Alt+F4 exit and unchanged benchmark fixtures. They did not verify keyboard
gameplay. Integration results for the correction are recorded in PROGRESS.md and
TEST_MATRIX.md; physical-controller testing remains a separate gate.

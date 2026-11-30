# Bounded guest-call entry trace

Windows x64 external debugger for an owned native-port diagnostic process.
It sets two hardware execution breakpoints at PDB-resolved native function entries.
It never patches target instructions or guest data. It temporarily changes debug
registers and the resume flag; debugger stops perturb timing, so this is not a
performance benchmark or a transparent gameplay run.

Build and test independently of the native game:

```powershell
cmake -S tools/call_watch -B build/call_watch -G "Visual Studio 17 2022" -A x64
cmake --build build/call_watch --config RelWithDebInfo --parallel 2 -- /nr:false
python tools/call_watch/verify.py private/test_evidence/UNIQUE_FIXTURE_NAME
```

CLI: `call_watch PID SECONDS EXE ENTRY1 ENTRY2 GUEST_BASE NEW_OUTPUT`.
Use only a PID from the currently owned session manifest. Before attachment,
verify EXE and adjacent PDB SHA-256 against that session and its build receipt.
The tool additionally checks the target's executable path, x64 PE, symbol bounds,
and TLS-relative register symbols. It refuses to overwrite the output file.
Its exact-symbol option is not a replacement for build/hash provenance checks.

The trace records QPC/frequency, thread, entry slot, native RIP, guest ESP/EBX,
ten guest stack words and sixteen words at guest EBX. Read-valid flags must be
checked before interpreting either block. EBX is a collision record only at a
reviewed call site; the tool does not assign game-specific meanings. Native
registers are not substituted for guest-register values.

`g_esp` and `g_ebx` are PDB TLS-relative offsets. Module `_tls_index` and the
Windows x64 TLS-array pointer at thread-local-base+0x58 locate each thread's
copy. This architecture-specific layout is confirmed by the compiled native
prologue and the two-thread fixture; do not apply it to x86/ARM targets.
Microsoft describes the debugger thread-local base in
[CREATE_THREAD_DEBUG_INFO](https://learn.microsoft.com/en-us/windows/win32/api/minwinbase/ns-minwinbase-create_thread_debug_info)
and TLS-relative symbol offsets in
[SYMBOL_INFO](https://learn.microsoft.com/en-us/windows/win32/api/dbghelp/ns-dbghelp-symbol_infow).
The thread-creation page's +0x2C example is the 32-bit layout, not this x64 offset.

A run stops at 1..60 seconds, 32 entries, target exit or error. It records its stop
reason and failure flag; zero entries are not evidence the game path never runs.
Existing enabled debug registers are rejected. The tool requires exclusive
ownership during attachment, handles new threads, audits registers every 250 ms,
and restores saved registers on detach. Context restoration can still introduce
coverage gaps between audits. Unrelated faults/breakpoints and independent
trap-flag single steps are forwarded. A failed cleanup is a failed diagnostic.
Do not attach a second debugger concurrently with this tool.

Five fixture cases cover both entry slots with distinct TLS values on two threads,
timeout detach followed by execution, unrelated access violation, unrelated
breakpoint, and the 32-event cap followed by successful remaining execution.
Latest verified evidence: `private/test_evidence/call_watch_fixture_05`.
The first attempt exposed output sharing denial; the output now uses CREATE_NEW
with FILE_SHARE_READ. A subsequent audit fix ignores reserved Dr7 bits.
No title capture or gameplay correctness is established by these fixture tests.

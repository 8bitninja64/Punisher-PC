# Event-driven PFB service

The graphics owner opens permission during a valid DMA walk and closes it before
final submission/GET publication. The guest flush-entry hook wakes a helper;
because that hook precedes the guest request store, each wake polls for at most
100 microseconds. If it misses a delayed store or permission is closed, the
original graphics owner remains the fallback. There is no idle busy-poller.

The helper clears only PFB bit16 atomically. It never writes GET, semaphore,
completion or flip state, and never accesses renderer resources. A shared lock
holds permission through the clear; exclusive closure waits out an admitted
acknowledgment. Actual GPU completion remains on the original backend-finish
paths. The scanner uses compare/exchange publication while this option is on.

The worker joins before register teardown. Native graphics initialization also
registers a one-shot shutdown callback in the existing benchmark diagnostic
bridge, after measurement and before output/process exit. Renderer-only fixtures
install no runtime worker. Startup/API/join failures terminate explicitly.

The launcher enables this only for matching source and patch receipts.
`python scripts/play_native.py --serial-pfb` selects the original service path.
The benchmark opts in with `--pfb-service` and requires positive acknowledgment
counts plus a joined-worker report. Counts include loading. The older
`--pfb-latency` recorder is incompatible until it observes helper acknowledgments;
combining those flags is rejected rather than producing misleading timings.

Evidence: `private/test_evidence/pfb_service_native_03` contains same-executable
AB/BA and preserved-normal comparisons; `pfb_service_integration_01` contains
integrated95/95 native tests,9/9 source fixtures, launcher/receipt checks and the
900-frame active-input smoke. Original generated guest routines remain unchanged.
The retained xemu/Ghidra audit and guest-handshake fixtures distinguish flush
acknowledgment from real completion. These results do not establish sustained
60FPS, campaign completion or every possible guest race.

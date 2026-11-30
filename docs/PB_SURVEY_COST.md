# Optional pushbuffer survey cost

The bounded compact-path capture has 53 direct samples in `nv2a_pb_scan.c`'s
`note` helper. Both command walkers populated its method inventory for every
word even when `RECOMP_PB_SCAN` was absent. The report already requires that
switch before printing the inventory. Execution and surveying have separate
cached switches, and the inventory does not drive execution.

Patch 47 gates the two `note` calls on the existing survey switch. It preserves
command decoding/delivery, GET publication, pending words, CALL/JUMP behavior,
parse-health counters, executor reports and strict fault checks. Survey mode
still counts all methods. No register values, guest code or renderer behavior
are changed. The preceding attribute-decoder experiment is rejected separately;
see tools/attribute_fetch_probe/README.md.

## Verification

`test_pb_survey` includes the actual production walker and compares all 4,096
delivered `(subchannel, method, value, GET)` records in both DMA and segment
modes, with the survey on and off. It verifies all eight subchannels' inventory
slots, zero inventory when disabled, output size, submissions, unknown-word
counts and final DMA GET. A changed-parameter control must change the digest.
**16,408 checks pass**, zero failures.

Existing DMA walk checks pass with survey off and on, including partial PUT,
resets, CALL/RETURN, self-jump release, timeslice boundaries and drain ordering.
Recorded-command delivery also passes: four targeted tests in 8.24 seconds.
The reproducible patch-stack tests pass 4/4 in 2.855 seconds. Initial patch
reconstruction rejected CRLF patch context against its LF scratch source;
normalizing the patch to LF resolves it. The failed log is retained.

`build/native/RelWithDebInfo/test_pb_survey.exe --bench` runs three alternating
pairs in each walker. Every row delivers 20,480,000 commands and 5,000 submissions;
digests match in all pairs. Median milliseconds:

| Walker | Survey on | Survey off | On/off ratio |
|---|---:|---:|---:|
| DMA | 136.4855 | 92.1122 | 1.482 |
| Segment | 121.2962 | 79.0969 | 1.534 |

This measures the actual walker with a synthetic consumer. It does not measure
rendering or establish a game FPS gain. No title run was spent on the rejected
decoder or this diagnostics-only change. Evidence and exact measured test
binary/PDB/source are in private/test_evidence/pb_survey_01.

Native executable SHA-256:
`7df2b33ac264fcca83e1cf2db8fc9047d594aeff55f30b4280c1153c944eb0b3`.
PDB: `0c5225d3b9a4a53162aa8a54ae459b4370c56347ea4f0176316ff131dd368cae`.
The previous accepted performance and diagnostic executables are preserved.
The final native regression suite passes **87/87 in 135.23 seconds**.

"""Generate offline-only cadence variants of the pinned, patched actual walker."""
from pathlib import Path
import sys,hashlib,json
root=Path(__file__).resolve().parents[2];src=root/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c'
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=src.read_text();needle='(++s_ack_tick & 0xFFu) == 0'
assert s.count(needle)==1;s=s.replace(needle,'(++s_ack_tick & PFB_HEADER_MASK) == 0')
needle='        (*words)++;';assert s.count(needle)==1
s=s.replace(needle,needle+'\n#if PFB_PARAMETER_ACK\n        if(s_exec_enabled && (++s_parameter_ack & 63u)==0) xbox_Nv2aAckBusyBits();\n#endif')
s=s.replace('static uint32_t s_ack_tick;','static uint32_t s_ack_tick;\nstatic uint32_t s_parameter_ack;')
(out/'walker.inc').write_text(s)
(out/'walker_receipt.json').write_text(json.dumps(dict(source=str(src),source_sha256=hashlib.sha256(src.read_bytes()).hexdigest(),generated_sha256=hashlib.sha256((out/'walker.inc').read_bytes()).hexdigest(),scope='Offline only; source implementation/license retained; no framework mutation'),indent=2)+'\n')

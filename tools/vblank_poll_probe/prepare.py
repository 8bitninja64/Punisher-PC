"""Prepare exact public-runtime ack/clock functions for an isolated comparison."""
from pathlib import Path
import argparse
import hashlib
import json
import re

ROOT=Path(__file__).resolve().parents[2]

def function(text,signature):
    start=text.index(signature);end=text.index('\n}\n',start)+3
    return text[start:end]

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('output',type=Path);args=ap.parse_args()
    sdk=ROOT/'external/xboxrecomp';memory=(sdk/'src/kernel/xbox_memory_layout.c').read_text();bridge=(sdk/'src/kernel/kernel_bridge.c').read_text()
    ack=function(memory,'static void nv2a_ack_busy_bits(int flip_held)')
    start=memory.index('static const struct { uint32_t offset; uint32_t busy_mask; } NV2A_ACK[]')
    table=memory[start:memory.index('\n};',start)+3]
    defines='\n'.join(re.findall(r'^#define NV2A_ACK_\w+[^\r\n]*',memory,re.M))
    if len(defines.splitlines())!=5:raise ValueError('Review changed ack register constants')
    clock=function(bridge,'static long long kernel_clock_ms(void)')
    held=function(bridge,'int xbox_VblankAckHeld(void)')
    needle='if (xbox_VblankAckHeld()) {'
    guarded='if ((s_ack_poll_reference || NV2A_ACK[i].offset == NV2A_ACK_PMC_INTR_0 ||\n             NV2A_ACK[i].offset == NV2A_ACK_PCRTC_INTR_0) && xbox_VblankAckHeld()) {'
    if ack.count(guarded)==1:
        candidate=ack;ack=ack.replace(guarded,needle)
    elif ack.count(needle)==1:
        candidate=ack.replace(needle,guarded)
    else:raise ValueError('Review changed acknowledgement source')
    generated='/* Build-only extracts from xboxrecomp (MIT); see donor LICENSE. */\n'+table+'\n'+defines+'\n'
    generated+=clock.replace('static long long kernel_clock_ms','static __declspec(noinline) long long native_clock_ms')
    generated+='\nstatic long long kernel_clock_ms(void){return timing?native_clock_ms():fixed_clock;}\n'
    generated+=held.replace('int xbox_VblankAckHeld','static __declspec(noinline) int real_held')
    generated+='\nstatic __declspec(noinline) int xbox_VblankAckHeld(void){if(!timing)++queries;return real_held();}\n'
    generated+=ack.replace('static void nv2a_ack_busy_bits','static __declspec(noinline) void reference_ack')
    generated+=candidate.replace('static void nv2a_ack_busy_bits','static __declspec(noinline) void candidate_ack')
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'functions.h').write_text(generated,encoding='utf-8')
    (args.output/'LICENSE.xboxrecomp').write_bytes((sdk/'LICENSE').read_bytes())
    receipt={'ack_sha256':hashlib.sha256(ack.encode()).hexdigest(),'clock_sha256':hashlib.sha256(clock.encode()).hexdigest(),'held_sha256':hashlib.sha256(held.encode()).hexdigest(),'generated_sha256':hashlib.sha256(generated.encode()).hexdigest(),'change':'Only call ownership helper for PMC_INTR_0 and PCRTC_INTR_0; retain separate calls.'}
    (args.output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')

if __name__=='__main__':main()

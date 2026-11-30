"""Summarize bounded PFB observations without adding overlapping durations."""
import argparse
import bisect
import csv
import json
from pathlib import Path

PHASES={0:'command_and_other_worker_work',1:'geometry_Map_wall',2:'completion_End_Flush_wall',3:'completion_poll_wall',4:'flip_held',5:'worker_yield_and_reschedule',6:'readback_Map_wall'}

def stats(xs):
    xs=sorted(xs)
    return dict(count=len(xs),total_ms=sum(xs),mean_ms=sum(xs)/len(xs) if xs else 0,
                p50_ms=xs[int((len(xs)-1)*.5)] if xs else 0,p95_ms=xs[int((len(xs)-1)*.95)] if xs else 0,max_ms=max(xs,default=0))

def analyze(path, allow_prefix=False):
    with Path(path).open() as f:
        meta=dict(token.split('=',1) for token in f.readline().removeprefix('# ').split())
        rows=[{k:int(v) for k,v in row.items()} for row in csv.DictReader(f)]
    complete=meta.get('complete')=='1'
    if not complete and not allow_prefix:raise ValueError('Incomplete/overflowed capture')
    freq=int(meta['frequency']);scale=1000/freq
    events=sorted(rows,key=lambda e:e['ticks'])
    begin=next(e['ticks'] for e in events if e['kind']==11)
    end=next((e['ticks'] for e in events if e['kind']==12),None)
    if end is None:
        if not allow_prefix:raise ValueError('Missing capture end')
        end=max(e['ticks'] for e in events)
        complete=False
    phases=[(begin,0)]+[(e['ticks'],e['value']) for e in events if e['kind']==2]+[(end,0)]
    intervals=[(a[0],b[0],a[1]) for a,b in zip(phases,phases[1:])]
    starts=[i[0] for i in intervals]
    pending=[];pre=None;pairs=[];ambiguous=0;unmatched=0;brackets=[]
    for e in events:
        t,k=e['ticks'],e['kind']
        if k==0:pending.append(t)
        elif k==3:
            pre=(t,pending.pop(0)) if len(pending)==1 else (t,None)
            if len(pending)>1:ambiguous+=len(pending);pending=[]
        elif k==1:
            if pre is None:unmatched+=1;continue
            brackets.append((t-pre[0])*scale)
            if pre[1] is not None:pairs.append((pre[1],t,pre[0]))
            else:unmatched+=1
            pre=None
    whole={name:0 for name in PHASES.values()}
    for a,b,p in intervals:whole[PHASES[p]]+=b-a
    whole={k:v*scale for k,v in whole.items()}
    if meta.get('phase_scope')=='requests':whole=None
    sums={name:0 for name in PHASES.values()}
    for start,stop,_ in pairs:
        i=max(0,bisect.bisect_right(starts,start)-1)
        while i<len(intervals) and intervals[i][0]<stop:
            a,b,p=intervals[i];sums[PHASES[p]]+=max(0,min(stop,b)-max(start,a));i+=1
    sums={k:v*scale for k,v in sums.items()}
    first=None;last=None;pending_gpu=[];uncertainty=[];ready_count=0
    for e in events:
        t,k=e['ticks'],e['kind']
        if k==7:first=t
        elif k==8:last=t
        elif k==9:
            ready_count+=1
            if first is not None and last is not None:
                pending_gpu.append((first,last));uncertainty.append((t-last)*scale)
            first=last=None
    overlap=0.
    for a,b in pending_gpu:
        for start,stop,_ in pairs:
            if start>=b:break
            overlap+=max(0,min(stop,b)-max(start,a))*scale
    return dict(complete_capture=complete,prefix_only=not complete,metadata=meta,events=len(rows),capture_wall_ms=(end-begin)*scale,
        request_entries=sum(e['kind']==0 for e in events),acknowledgments=sum(e['kind']==1 for e in events),
        paired_entry_to_ack_upper_bound=stats([(b-a)*scale for a,b,_ in pairs]),
        atomic_ack_bracket=stats(brackets),ambiguous_requests=ambiguous,unmatched_ack=unmatched,censored_requests=len(pending),
        exclusive_worker_phase_during_paired_wait_ms=sums,exclusive_worker_phase_whole_capture_ms=whole,
        completion_queries=ready_count,queries_observed_pending=len(pending_gpu),
        observed_pending_poll_span=stats([(b-a)*scale for a,b in pending_gpu]),
        last_false_to_ready_observation=stats(uncertainty),
        pending_poll_span_overlap_with_paired_wait_ms=overlap,
        limitations=['Entry precedes guest store; latency is an upper bound.',
        'Ack is inside pre/post observation bracket; callback scheduling remains included.',
        'Map/Flush/poll are CPU wall times, not GPU durations.',
        'False-poll span indicates an incomplete event; last-false-to-ready includes polling/scheduling uncertainty.',
        'No ETW context-switch trace: residual host work cannot be split into running, blocked and runnable.',
        'Pending span is nested within poll phase; do not add them.'])

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('capture',type=Path);ap.add_argument('--allow-prefix',action='store_true',help='Explicitly analyze retained overflow prefix; never marks the capture complete');ap.add_argument('--output',type=Path,required=True)
    args=ap.parse_args();result=analyze(args.capture,args.allow_prefix);args.output.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))

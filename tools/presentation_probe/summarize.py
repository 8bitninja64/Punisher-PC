"""Summarize host presenter wall times; never label them GPU/scanout durations."""
import csv,json,statistics,sys
from pathlib import Path

def percentile(xs,p):
    xs=sorted(xs);n=(len(xs)-1)*p;i=int(n)
    return xs[i]+(xs[min(i+1,len(xs)-1)]-xs[i])*(n-i)
def stats(xs):
    return dict(mean=statistics.mean(xs),p50=percentile(xs,.5),p95=percentile(xs,.95),p99=percentile(xs,.99),maximum=max(xs),stdev=statistics.pstdev(xs))
def summarize(path):
    rows=[{k:float(v) for k,v in row.items()} for row in csv.DictReader(path.open())]
    # Exclude startup and the held final frame after the producer stopped.
    rows=[r for r in rows if 10<=r['id']<=590]
    unique=[]
    for row in rows:
        if not unique or row['id']!=unique[-1]['id']:unique.append(row)
    intervals=[b['submit_ms']-a['submit_ms'] for a,b in zip(unique,unique[1:])]
    producer=[b['ready_ms']-a['ready_ms'] for a,b in zip(unique,unique[1:])]
    cadence_error=[abs(x-y) for x,y in zip(intervals,producer)]
    return dict(calls=len(rows),unique_frames=len(unique),skipped=sum(int(b['id']-a['id']-1) for a,b in zip(unique,unique[1:])),
        ready_to_first_submit_ms=stats([r['submit_ms']-r['ready_ms'] for r in unique]),
        ready_to_first_return_ms=stats([r['return_ms']-r['ready_ms'] for r in unique]),
        unique_submit_interval_ms=stats(intervals),producer_interval_ms=stats(producer),
        added_interval_error_ms=stats(cadence_error),present_call_wall_ms=stats([r['return_ms']-r['submit_ms'] for r in rows]))
if __name__=='__main__':
    result={Path(p).stem:summarize(Path(p)) for p in sys.argv[1:]}
    print(json.dumps({'scope':'Recorded guest intervals replayed through actual host presenter; no game workload. Submission/return wall times, not measured physical scanout or GPU duration.','results':result},indent=2))

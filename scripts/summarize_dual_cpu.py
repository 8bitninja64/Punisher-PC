"""Summarize two shared-clock wall-stack captures without adding overlapping costs."""
import argparse,json,csv
from collections import Counter
from pathlib import Path
from summarize_cpu_capture import analyze

def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('folder',type=Path);ap.add_argument('--executable',type=Path,help='Exact archived executable/PDB');ap.add_argument('--output',type=Path);a=ap.parse_args()
 report=json.loads((a.folder/'report.json').read_text());captured_exe=Path(report['executable_path']);exe=a.executable or captured_exe
 results={};raw={}
 for role,name in [('graphics','cpu_capture.json'),('game','game_cpu_capture.json')]:
  path=a.folder/name;raw[role]=json.loads(path.read_text())
  results[role]=analyze(path,exe,report['executable_sha256'],report['build_receipt']['pdb_sha256'],captured_executable=captured_exe)
 if raw['graphics']['thread_id']==raw['game']['thread_id'] or raw['graphics']['frequency']!=raw['game']['frequency']:
  raise ValueError('Invalid paired thread identities/clocks')
 frequency=raw['graphics']['frequency'];begin=max(r['begin'] for r in raw.values());end=min(r['end'] for r in raw.values())
 if end<=begin:raise ValueError('Captures do not overlap')
 frames=list(csv.DictReader((a.folder/'frames.csv').open()))
 totals={k:sum(float(r[k]) for r in frames) for k in ('frame_ms','gpu_thread_cpu_ms','game_thread_cpu_ms','process_cpu_ms')}
 # Align coarse wall-time bins; retain mixed/unsymbolized classifications.
 # CPU deltas use actual GetThreadTimes, not stack-frequency conversion.
 bins=[]
 for index in range(int((end-begin)*10/frequency)+1):
  low=begin+index*frequency/10;high=min(end,low+frequency/10)
  if high<=low:continue
  row={'start_ms':(low-begin)*1000/frequency,'end_ms':(high-begin)*1000/frequency}
  for role in raw:
   selected=[v for v in raw[role]['samples'] if low<=v['ticks']<high]
   own=next(m for m in raw[role]['modules'] if Path(m['path']).resolve()==captured_exe.resolve())
   names=Counter()
   for v in selected:
    pc=next((pc for pc in v['pc'] if own['base']<=pc<own['base']+own['size']),None)
    symbol=results[role]['application_symbols'].get(hex(pc-own['base']),{}) if pc else {}
    names[symbol.get('FunctionName') or '(no project frame)']+=1
   row[role]={'samples':len(selected),'first_project':names.most_common(3),
     'cpu_delta_ms':(selected[-1]['cpu_100ns']-selected[0]['cpu_100ns'])/10000 if len(selected)>1 else None}
  bins.append(row)
 result={'aligned_100ms_bins':bins,'executable_sha256' :report['executable_sha256'],'common_window_ms':(end-begin)*1000/frequency,'frame_totals':totals,'threads':results,
 'limits':'Wall-time stack frequencies include waiting and on-CPU work. Thread CPU totals overlap each other and GPU execution. These captures do not distinguish scheduler-ready time from blocked time or measure GPU duration; do not add nested scopes or interpret stack counts as exclusive CPU milliseconds.'}
 with (a.output or a.folder/'dual_summary.json').open('x') as f:json.dump(result,f,indent=2)
 print(json.dumps({'frame_totals':totals,'threads':{k:{field:v[field] for field in ('samples','target_cpu_delta_ms','target_suspension_ms','first_application')} for k,v in results.items()}},indent=2))
if __name__=='__main__':main()

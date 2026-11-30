"""Bounded same-core ABBA actual producer + owning sink comparison."""
import argparse,ctypes,hashlib,json,re,statistics,subprocess,shutil,os
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('build',type=Path);p.add_argument('output',type=Path);p.add_argument('--same-executable',action='store_true');p.add_argument('--interleaved',action='store_true');a=p.parse_args()
a.output.mkdir(parents=True,exist_ok=False)
shutil.copytree(a.build/'generated',a.output/'generated')
k=ctypes.WinDLL('kernel32',use_last_error=True)
k.GetCurrentProcess.restype=ctypes.c_void_p
k.GetProcessAffinityMask.argtypes=[ctypes.c_void_p,ctypes.POINTER(ctypes.c_size_t),ctypes.POINTER(ctypes.c_size_t)]
k.SetProcessAffinityMask.argtypes=[ctypes.c_void_p,ctypes.c_size_t]
handle=k.GetCurrentProcess();allowed=ctypes.c_size_t();system=ctypes.c_size_t()
if not k.GetProcessAffinityMask(handle,ctypes.byref(allowed),ctypes.byref(system)):raise ctypes.WinError(ctypes.get_last_error())
core=allowed.value & -allowed.value
if not k.SetProcessAffinityMask(handle,core):raise ctypes.WinError(ctypes.get_last_error())
report={'affinity':core,'runs':[],'scope':'CPU producer, index generation and owning memcpy. No driver, GPU or game speed claim.'}
report['same_executable']=a.same_executable
def environment(mode):
    return {**os.environ,'PUNISHER_BATCH_DECODE':'1' if mode=='candidate' else '0'}
guard=subprocess.run([str(a.build/'Release/guards.exe')],capture_output=True,text=True,timeout=60)
(a.output/'guards.log').write_text(guard.stdout+guard.stderr)
if guard.returncode:raise RuntimeError('Guarded-memory checks failed')
for mode in ['reference','candidate']:
    exe=a.build/'Release'/f'{mode}.exe'
    r=subprocess.run([str(exe)],capture_output=True,text=True,timeout=60,env=environment(mode))
    (a.output/f'{mode}_checks.log').write_text(r.stdout+r.stderr)
    if r.returncode:raise RuntimeError(f'{mode} checks failed')
    report[mode+'_corpus']=re.search(r'corpus_sha256=(\w+)',r.stdout)[1]
assert report['reference_corpus']==report['candidate_corpus']
if a.interleaved:
    report['gate']='All nine eligible size/order pairs improve; each fallback workload median regression <=5%. Otherwise do not advance unchanged.'
    (a.output/'plan.json').write_text(json.dumps(report,indent=2))
    exe=a.build/'Release/candidate.exe'
    r=subprocess.run([str(exe),'--interleaved'],capture_output=True,text=True,timeout=90)
    (a.output/'interleaved.log').write_text(r.stdout+r.stderr)
    if r.returncode:raise RuntimeError('Interleaved benchmark failed')
    rows=[json.loads(line.split(' ',1)[1]) for line in r.stdout.splitlines() if line.startswith('[BATCH] ')]
    assert len(rows)==54
    pairs=[]
    for mask in [7,0xA5A5,0xFFFF]:
        for vertices in [4,16,512]:
            for pair in range(3):
                values={row['enabled']:row for row in rows if (row['mask'],row['vertices'],row['pair'])==(mask,vertices,pair)}
                assert values[0]['digest']==values[1]['digest']
                pairs.append({'mask':mask,'vertices':vertices,'pair':pair,'control_ms':values[0]['ms'],'candidate_ms':values[1]['ms'],'reduction_percent':100*(1-values[1]['ms']/values[0]['ms'])})
    controls=[statistics.median(row['reduction_percent'] for row in pairs if (row['mask'],row['vertices'])==(mask,vertices)) for mask in [0xA5A5,0xFFFF] for vertices in [4,16,512]]
    report.update(executable_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),rows=rows,pairs=pairs,fallback_median_reductions=controls,passes=all(row['reduction_percent']>0 for row in pairs if row['mask']==7) and min(controls)>=-5)
    (a.output/'report.json').write_text(json.dumps(report,indent=2));print(json.dumps({'passes':report['passes'],'pairs':pairs,'fallback_median_reductions':controls},indent=2));raise SystemExit(0)
for order,mode in enumerate(['reference','candidate','candidate','reference']):
    exe=a.build/'Release'/('candidate.exe' if a.same_executable else f'{mode}.exe')
    r=subprocess.run([str(exe),'--bench'],capture_output=True,text=True,timeout=60,env=environment(mode))
    (a.output/f'{order}_{mode}.log').write_text(r.stdout+r.stderr)
    if r.returncode:raise RuntimeError(f'{mode} bench failed')
    rows=[json.loads(line.split(' ',1)[1]) for line in r.stdout.splitlines() if line.startswith('[COMPACT] ')]
    assert len(rows)==54
    report['runs'].append({'mode':mode,'exe_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'rows':rows})
groups=[]
for mask in [7,0xA5A5,0xFFFF]:
    for vertices in [4,16,512]:
        for compact in [0,1]:
            values={};digests=set()
            for mode in ['reference','candidate']:
                rows=[r for run in report['runs'] if run['mode']==mode for r in run['rows'] if (r['mask'],r['vertices'],r['compact'])==(mask,vertices,compact)]
                digests.update((r['input_digest'],r['index_digest']) for r in rows)
                values[mode]=statistics.median(r['ms'] for r in rows)
            assert len(digests)==1
            groups.append({'mask':mask,'vertices':vertices,'compact':compact,**values,'reduction_percent':100*(1-values['candidate']/values['reference'])})
report['groups']=groups
(a.output/'report.json').write_text(json.dumps(report,indent=2))
print(json.dumps(groups,indent=2))

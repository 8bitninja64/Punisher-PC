"""Real worker lifecycle, attribution, read failures and collection overhead."""
import ctypes as c,json,os,subprocess,sys,threading,time
from pathlib import Path
from census import Census,k,summarize

def worker():
    ready=threading.Barrier(4);start=threading.Event();stop=threading.Event()
    k.GetCurrentThread.restype=c.c_void_p
    k.SetThreadDescription.argtypes=[c.c_void_p,c.c_wchar_p]
    def run(name,duration):
        k.SetThreadDescription(k.GetCurrentThread(),name);ready.wait();start.wait()
        if duration==0:stop.wait()
        else:
            end=time.perf_counter()+duration;x=1
            while time.perf_counter()<end:x=(x*1664525+1013904223)&0xFFFFFFFF
    threads=[threading.Thread(target=run,args=args) for args in [('census-busy',2.0),('census-transient',.7),('census-idle',0)]]
    for thread in threads:thread.start()
    ready.wait();print('ready',flush=True)
    assert input()=='start';start.set()
    assert input()=='exit';stop.set()
    for thread in threads:thread.join()

def test(output):
    output.mkdir(exist_ok=False,parents=True)
    child=subprocess.Popen([sys.executable,str(Path(__file__).resolve()),'--worker'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    census=None
    try:
        assert child.stdout.readline().strip()=='ready'
        census=Census(child.pid);census.sample()
        child.stdin.write('start\n');child.stdin.flush()
        for _ in range(24):time.sleep(.1);census.sample()
        child.stdin.write('exit\n');child.stdin.flush();child.wait(timeout=5);assert child.returncode==0
        census.sample(False)
        report=census.report();result=summarize(report)
        names={row['name']:row for row in result['threads']}
        assert names['census-busy']['cpu_ms']>500
        assert names['census-transient']['cpu_ms']>30 and names['census-transient']['terminated']
        assert names['census-idle']['cpu_ms']<60
        assert names['census-busy']['cpu_ms']>names['census-idle']['cpu_ms']+400
        assert not result['errors'] and not result['missing_endpoint_threads']
        assert abs(result['residual_cpu_ms'])<100
        assert result['max_collection_ms']<25 and result['helper_cpu_ms']<75
        # A missing endpoint remains explicitly incomplete, never silently zero.
        changed=json.loads(json.dumps(report));key=next(key for key,row in changed['identities'].items() if row['name']=='census-busy')
        del changed['samples'][-1]['threads'][key]
        assert key in summarize(changed)['missing_endpoint_threads']
        assert summarize(changed)['residual_cpu_ms']>400
        # A reused numeric ID with a different creation time is a distinct key.
        changed=json.loads(json.dumps(report));identity=changed['identities'][key].copy();identity['created_100ns']+=1
        key2=f'{identity["tid"]}:{identity["created_100ns"]}';changed['identities'][key2]=identity
        assert key2 in summarize(changed)['missing_endpoint_threads'] and key not in summarize(changed)['missing_endpoint_threads']
        (output/'capture.json').write_text(json.dumps(report,indent=2));(output/'summary.json').write_text(json.dumps(result,indent=2))
        print(json.dumps(result,indent=2))
    finally:
        if child.poll() is None:
            child.kill();child.wait()
        if census:census.shutdown()

if __name__=='__main__':
    if sys.argv[1]=='--worker':worker()
    else:test(Path(sys.argv[1]))

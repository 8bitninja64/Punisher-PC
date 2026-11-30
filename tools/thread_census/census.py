"""Read-only Windows thread CPU census. Never suspends or writes target memory."""
import ctypes as c
from ctypes import wintypes as w
import time

k=c.WinDLL('kernel32',use_last_error=True)
def api(name,result,args):
    f=getattr(k,name);f.restype=result;f.argtypes=args;return f
close=api('CloseHandle',w.BOOL,[w.HANDLE])
open_process=api('OpenProcess',w.HANDLE,[w.DWORD,w.BOOL,w.DWORD])
open_thread=api('OpenThread',w.HANDLE,[w.DWORD,w.BOOL,w.DWORD])
wait=api('WaitForSingleObject',w.DWORD,[w.HANDLE,w.DWORD])
snapshot=api('CreateToolhelp32Snapshot',w.HANDLE,[w.DWORD,w.DWORD])
times_args=[w.HANDLE]+[c.POINTER(w.FILETIME)]*4
thread_times=api('GetThreadTimes',w.BOOL,times_args)
process_times=api('GetProcessTimes',w.BOOL,times_args)
cycles=api('QueryThreadCycleTime',w.BOOL,[w.HANDLE,c.POINTER(c.c_ulonglong)])
description=api('GetThreadDescription',c.c_long,[w.HANDLE,c.POINTER(c.c_void_p)])
local_free=api('LocalFree',w.HANDLE,[w.HANDLE])
try:
    query=c.WinDLL('ntdll').NtQueryInformationThread
    query.restype=c.c_long;query.argtypes=[w.HANDLE,c.c_int,c.c_void_p,w.ULONG,c.POINTER(w.ULONG)]
except AttributeError:query=None

class ThreadEntry(c.Structure):
    _fields_=[('size',w.DWORD),('usage',w.DWORD),('tid',w.DWORD),('pid',w.DWORD),('base',w.LONG),('delta',w.LONG),('flags',w.DWORD)]
class ModuleEntry(c.Structure):
    _fields_=[('size',w.DWORD),('id',w.DWORD),('pid',w.DWORD),('global_usage',w.DWORD),('process_usage',w.DWORD),('base',c.c_void_p),('bytes',w.DWORD),('module',w.HMODULE),('name',w.WCHAR*256),('path',w.WCHAR*260)]
first_thread=api('Thread32First',w.BOOL,[w.HANDLE,c.POINTER(ThreadEntry)])
next_thread=api('Thread32Next',w.BOOL,[w.HANDLE,c.POINTER(ThreadEntry)])
first_module=api('Module32FirstW',w.BOOL,[w.HANDLE,c.POINTER(ModuleEntry)])
next_module=api('Module32NextW',w.BOOL,[w.HANDLE,c.POINTER(ModuleEntry)])

def stamp(ft):return ft.dwLowDateTime+(ft.dwHighDateTime<<32)
def timing(handle,process=False):
    created,exited,kernel,user=(w.FILETIME() for _ in range(4))
    if not (process_times if process else thread_times)(handle,c.byref(created),c.byref(exited),c.byref(kernel),c.byref(user)):raise c.WinError(c.get_last_error())
    return dict(created_100ns=stamp(created),kernel_100ns=stamp(kernel),user_100ns=stamp(user),cpu_100ns=stamp(kernel)+stamp(user),terminated=wait(handle,0)==0)

def entries(flags,pid,entry_type,first,next_entry):
    handle=snapshot(flags,pid)
    if handle==c.c_void_p(-1).value:raise c.WinError(c.get_last_error())
    result=[]
    try:
        entry=entry_type();entry.size=c.sizeof(entry)
        if not first(handle,c.byref(entry)):
            if c.get_last_error()!=18:raise c.WinError(c.get_last_error())
            return result
        while True:
            result.append(entry_type.from_buffer_copy(entry))
            if not next_entry(handle,c.byref(entry)):
                if c.get_last_error()!=18:raise c.WinError(c.get_last_error())
                break
        return result
    finally:close(handle)

class Census:
    def __init__(self,pid,limit=512):
        self.pid=pid;self.limit=limit;self.handles={};self.threads={};self.errors=[];self.samples=[]
        self.process=open_process(0x1000|0x100000,False,pid)
        if not self.process:raise c.WinError(c.get_last_error())
        self.modules=[]
        try:
            self.modules=[dict(base=e.base,size=e.bytes,path=e.path) for e in entries(0x18,pid,ModuleEntry,first_module,next_module)]
        except OSError as error:self.errors.append(dict(stage='modules',error=str(error)))
        self.helper_cpu_start=time.process_time_ns()
    def discover(self):
        for entry in entries(4,0,ThreadEntry,first_thread,next_thread):
            if entry.pid!=self.pid:continue
            handle=open_thread(0x40|0x100000,False,entry.tid)
            if not handle:handle=open_thread(0x800|0x100000,False,entry.tid)
            if not handle:
                self.errors.append(dict(stage='open_thread',tid=entry.tid,error=c.get_last_error()));continue
            try:
                t=timing(handle);key=f'{entry.tid}:{t["created_100ns"]}'
                if key in self.handles:continue
                if len(self.handles)>=self.limit:raise RuntimeError('Thread census capacity exceeded')
                name_ptr=c.c_void_p();status=description(handle,c.byref(name_ptr));name=None
                if status>=0 and name_ptr.value:
                    try:name=c.wstring_at(name_ptr)
                    finally:local_free(name_ptr)
                start=c.c_void_p();start_status=query(handle,9,c.byref(start),c.sizeof(start),None) if query else None
                self.threads[key]=dict(tid=entry.tid,created_100ns=t['created_100ns'],name=name,name_status=status,start_address=start.value if start_status is not None and start_status>=0 else None,start_status=start_status,first_sample=len(self.samples))
                self.handles[key]=handle;handle=None
            except OSError as error:self.errors.append(dict(stage='discover',tid=entry.tid,error=str(error)))
            finally:
                if handle:close(handle)
    def sample(self,discover=True):
        begin=time.perf_counter_ns();before=timing(self.process,True)
        if discover and not before['terminated']:
            try:self.discover()
            except OSError as error:self.errors.append(dict(stage='thread_snapshot',error=str(error)))
        rows={}
        for key,handle in self.handles.items():
            try:
                row=timing(handle);value=c.c_ulonglong()
                row['cycles']=value.value if cycles(handle,c.byref(value)) else None
                rows[key]=row
            except OSError as error:self.errors.append(dict(stage='thread_times',key=key,error=str(error)))
        after=timing(self.process,True);end=time.perf_counter_ns()
        result=dict(begin_ns=begin,end_ns=end,process_before=before,process_after=after,threads=rows)
        self.samples.append(result);return result
    def report(self):
        return dict(version=1,pid=self.pid,modules=self.modules,identities=self.threads,samples=self.samples,errors=self.errors,helper_cpu_ms=(time.process_time_ns()-self.helper_cpu_start)/1e6,limits=['No target suspension or memory writes. CPU time and cycles are not wall or GPU duration.','Thread identity includes creation time; opened handles retain final CPU time after exit.','Threads born and exited between snapshots can be missed. Report process-minus-thread residual; never assume full coverage.','Start address identifies thread entry, not its sampled execution location. Module inventory is observed at initialization.','Counters are sequential, not atomic. Sample begin/end and process CPU brackets bound collection skew.'])
    def shutdown(self):
        for handle in self.handles.values():close(handle)
        self.handles.clear()
        if self.process:close(self.process);self.process=None

def summarize(report):
    samples=report['samples']
    if len(samples)<2:raise ValueError('At least two snapshots required')
    first,last=samples[0],samples[-1];rows=[];missing=[]
    for key,identity in report['identities'].items():
        start=first['threads'].get(key);end=last['threads'].get(key)
        if start is None or end is None:
            missing.append(key);continue
        delta=end['cpu_100ns']-start['cpu_100ns']
        if delta<0:raise ValueError('CPU counter regressed')
        addr=identity['start_address'];module=next((m for m in report['modules'] if addr and m['base']<=addr<m['base']+m['size']),None)
        rows.append(dict(**identity,cpu_ms=delta/10000,cycles=end['cycles']-start['cycles'] if end['cycles'] is not None and start['cycles'] is not None else None,terminated=end['terminated'],module=module['path'] if module else None,rva=addr-module['base'] if module else None))
    process=(last['process_after']['cpu_100ns']-first['process_after']['cpu_100ns'])/10000
    return dict(wall_ms=(last['end_ns']-first['end_ns'])/1e6,process_cpu_ms=process,thread_cpu_ms=sum(row['cpu_ms'] for row in rows),residual_cpu_ms=process-sum(row['cpu_ms'] for row in rows),missing_endpoint_threads=missing,errors=report['errors'],helper_cpu_ms=report['helper_cpu_ms'],max_collection_ms=max((s['end_ns']-s['begin_ns'])/1e6 for s in samples),threads=sorted(rows,key=lambda row:row['cpu_ms'],reverse=True))

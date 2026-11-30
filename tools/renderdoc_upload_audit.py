"""Run via qrenderdoc --python on an existing capture; metadata only, no GPU counters."""
import json,os,sys,traceback
from pathlib import Path
import renderdoc as rd

def main(config):
 cap=rd.OpenCaptureFile();controller=None
 try:
  status=cap.OpenFile(config['capture'],'',None)
  if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
  status,controller=cap.OpenCapture(rd.ReplayOptions(),None)
  if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
  buffers={str(b.resourceId):{'bytes':b.length,'flags':str(b.creationFlags)} for b in controller.GetBuffers()}
  resources={};calls=[];flush=[]
  for index,chunk in enumerate(controller.GetStructuredFile().chunks):
   if chunk.name=='ID3D11DeviceContext::Flush':flush.append(chunk.metadata.durationMicro)
   if chunk.name not in ['ID3D11DeviceContext::Map','ID3D11DeviceContext::Unmap']:continue
   fields={chunk.GetChild(i).name:chunk.GetChild(i) for i in range(chunk.NumChildren())}
   resource=str(fields['pResource'].AsResourceId());kind=chunk.name.rsplit('::',1)[1];duration=chunk.metadata.durationMicro
   row=resources.setdefault(resource,dict(buffer=buffers.get(resource),Map=[],Unmap=[],map_types={},serialized_write_extent_bytes=0))
   row[kind].append(duration)
   if kind=='Map':
    mode=str(fields['MapType'].AsInt());row['map_types'][mode]=row['map_types'].get(mode,0)+1
    calls.append({'chunk':index,'resource':resource,'duration_us':duration,'map_type':mode})
   elif 'Byte offset to end of written data' in fields:
    row['serialized_write_extent_bytes']+=fields['Byte offset to end of written data'].AsInt()-fields['Byte offset to start of written data'].AsInt()
  def stats(values):
   valid=sorted(v for v in values if v>=0)
   return {'count':len(values),'timed_count':len(valid),'sum_us':sum(valid),'p95_us':valid[int((len(valid)-1)*.95)] if valid else None,'max_us':max(valid) if valid else None}
  for row in resources.values():
   row['Map']=stats(row['Map']);row['Unmap']=stats(row['Unmap'])
  return {'complete':True,'resources':resources,'slowest_maps':sorted(calls,key=lambda c:c['duration_us'],reverse=True)[:20],'Flush':stats(flush),'limitations':['CPU API durations serialized during capture; not GPU execution or current native timing.','Missing durations remain missing; zero is recorded microsecond resolution, not proof of zero work.','Serialized written extents may include whole DISCARD resources; not actual native memcpy byte counts.','Capture overhead and driver state differ from quiet execution.']}
 finally:
  if controller is not None:controller.Shutdown()
  cap.Shutdown()
config=json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:report=main(config)
except Exception:report={'complete':False,'error':traceback.format_exc()}
Path(config['output']).write_text(json.dumps(report,indent=2)+'\n')
sys.exit(0 if report['complete'] else 1)

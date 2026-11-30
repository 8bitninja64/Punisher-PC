"""Export bounded upload/draw shape metadata, never original vertices or shaders."""
import json,os,sys,time,struct,traceback
from pathlib import Path
import renderdoc as rd

def walk(actions):
 for a in actions:
  yield a
  yield from walk(a.children)
def main(config):
 cap=rd.OpenCaptureFile();controller=None;begin=time.monotonic()
 try:
  status=cap.OpenFile(config['capture'],'',None)
  if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
  status,controller=cap.OpenCapture(rd.ReplayOptions(),None)
  if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
  actions=[a for a in walk(controller.GetRootActions()) if a.flags & rd.ActionFlags.Drawcall]
  if len(actions)>400:raise RuntimeError('draw cap exceeded')
  draw_index=0;ops=[];queries={};bound_stride=0;pending_query=False
  for chunk in controller.GetStructuredFile().chunks:
   if time.monotonic()-begin>25:raise RuntimeError('export deadline')
   name=chunk.name;f={chunk.GetChild(i).name:chunk.GetChild(i) for i in range(chunk.NumChildren())}
   if name=='ID3D11Device::CreateQuery':queries[f['pQuery'].AsInt()]=f['Descriptor'].FindChild('Query').AsInt()
   elif name=='ID3D11DeviceContext::IASetVertexBuffers':
    if f['StartSlot'].AsInt()==0 and f['NumBuffers'].AsInt()==1:bound_stride=f['pStrides'].GetChild(0).AsInt()
   elif name in ['ID3D11DeviceContext::Draw','ID3D11DeviceContext::DrawIndexed']:
    a=actions[draw_index];draw_index+=1
    if name.endswith('::Draw'):
     count=f['VertexCount'].AsInt();assert f['StartVertexLocation'].AsInt()==0
     ops.append({'kind':'ordinary','count':count,'vertices':count,'stride':bound_stride,'event':a.eventId})
    else:
     count=f['IndexCount'].AsInt();assert f['BaseVertexLocation'].AsInt()==0
     ops.append({'kind':'resident','count':count,'vertices':None,'stride':bound_stride,'event':a.eventId})
   elif name=='ID3D11DeviceContext::Map':
    ops.append({'kind':'map','resource':f['pResource'].AsInt(),'mode':f['MapType'].AsInt(),'duration_us':chunk.metadata.durationMicro})
   elif name=='ID3D11DeviceContext::End':
    if queries.get(f['pAsync'].AsInt())!=0:raise RuntimeError('non-event query')
    if pending_query:raise RuntimeError('overlapping event queries')
    pending_query=True
   elif name=='ID3D11DeviceContext::Flush':
    ops.append({'kind':'completion' if pending_query else 'flush'});pending_query=False
  if draw_index!=len(actions) or pending_query:raise RuntimeError('incomplete sequence')
  return {'complete':True,'operations':ops,'elapsed_s':time.monotonic()-begin,'limitations':['Synthetic reproducer must not claim original geometry/shader work.','GetData is not serialized; completion after event-End/Flush is inferred from audited native sync code.','Resident input count is unknown: index arrays are not inferred from draw count. Synthetic workloads must label assumptions.']}
 finally:
  if controller is not None:controller.Shutdown()
  cap.Shutdown()
config=json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:report=main(config)
except Exception:report={'complete':False,'error':traceback.format_exc()}
Path(config['output']).write_text(json.dumps(report,indent=2)+'\n');sys.exit(0 if report['complete'] else 1)

"""Read-only resident-world projection/depth probe, run by qrenderdoc --python.
Config: capture, output, matrix_event, depth_event, points [{label, position}], optional control_pixels.
Uses reviewed renderer C58/C59 viewport and C96..99 world-view-projection layout.
Captured depth is a rejection aid, not actor visibility or guest collision proof.
"""
import renderdoc as rd
import json,os,sys,struct,traceback,math
from pathlib import Path
cfg=json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text());cap=rd.OpenCaptureFile();c=None
try:
 if not (0<int(cfg['matrix_event'])<=int(cfg['depth_event'])):raise ValueError('Invalid event interval')
 if not 1<=len(cfg['points'])<=256:raise ValueError('Expected 1-256 reference points')
 for p in cfg['points']:
  if len(p['position'])!=3 or not all(math.isfinite(x) for x in p['position']):raise ValueError('Invalid point')
 status=cap.OpenFile(cfg['capture'],'',None)
 if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
 status,c=cap.OpenCapture(rd.ReplayOptions(),None)
 if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
 c.SetFrameEvent(cfg['matrix_event'],False);b=c.GetPipelineState().GetConstantBlock(rd.ShaderStage.Vertex,0,0).descriptor
 raw=bytes(c.GetBufferData(b.resource,b.byteOffset,b.byteSize));v=[struct.unpack_from('<4f',raw,i) for i in range(0,len(raw),16)]
 if len(v)!=192:raise ValueError('Expected reviewed 192-vector resident constant layout')
 c.SetFrameEvent(cfg['depth_event'],False);depth=c.GetPipelineState().GetDepthTarget().resource;t=next(t for t in c.GetTextures() if t.resourceId==depth)
 rows=[]
 for p in cfg['points']:
  clip=[sum(a*b for a,b in zip(row,p['position']+[1])) for row in v[96:100]]
  if clip[3]<=0:continue
  screen=[clip[i]/clip[3]*v[58][i]+v[59][i] for i in range(2)];x,y=map(math.floor,screen)
  if not(0<=x<t.width and 0<=y<t.height):continue
  sample=c.PickPixel(depth,x,y,rd.Subresource(),rd.CompType.Typeless)
  rows.append(dict(label=p['label'],position=p['position'],pixel=[x,y],reference_depth=clip[2]/clip[3],depth=list(sample.floatValue)))
 checks=[]
 for x,y in cfg.get('control_pixels',[]):checks.append(dict(pixel=[x,y],depth=list(c.PickPixel(depth,x,y,rd.Subresource(),rd.CompType.Typeless).floatValue)))
 result=dict(complete=True,depth_resource=str(depth),format=t.format.Name(),width=t.width,height=t.height,checks=checks,rows=rows,scope='Captured depth only; does not prove actor geometry, hostility, or guest collision.')
except Exception:result=dict(complete=False,error=traceback.format_exc())
finally:
 if c:c.Shutdown()
 cap.Shutdown()
Path(cfg['output']).write_text(json.dumps(result,indent=2));sys.exit(0 if result['complete'] else 1)

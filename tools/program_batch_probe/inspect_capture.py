"""Run in qrenderdoc: inspect programmable-input batching boundaries.

Read-only inspection of an existing capture. No title run or speed claim.
"""
import collections
import hashlib
import json
import os
from pathlib import Path
import sys
import struct
import traceback
import renderdoc as rd

def plain(value,depth=0):
    if value is None or isinstance(value,(str,bool,int,float)):return value
    if type(value).__name__=='ResourceId':return str(value)
    if depth>6:return str(value)
    if hasattr(value,'__len__') and not isinstance(value,(bytes,bytearray)):
        try:return [plain(v,depth+1) for v in value]
        except TypeError:pass
    data={}
    for name in dir(value):
        if name.startswith('_') or name in ('this','thisown'):continue
        try:
            item=getattr(value,name)
            if not callable(item):data[name]=plain(item,depth+1)
        except Exception:pass
    return data or str(value)


def walk(actions):
    for action in actions:
        yield action
        yield from walk(action.children)

def main(config):
    cap = rd.OpenCaptureFile()
    controller = None
    try:
        status = cap.OpenFile(config['capture'], '', None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        status, controller = cap.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        actions = [a for a in walk(controller.GetRootActions()) if a.flags & rd.ActionFlags.Drawcall]
        assert len(actions) <= 2000
        index, stride = 0, None
        rows = []
        for chunk in controller.GetStructuredFile().chunks:
            fields = {chunk.GetChild(i).name: chunk.GetChild(i) for i in range(chunk.NumChildren())}
            if chunk.name == 'ID3D11DeviceContext::IASetVertexBuffers':
                assert fields['StartSlot'].AsInt() == 0 and fields['NumBuffers'].AsInt() == 1
                stride = fields['pStrides'].GetChild(0).AsInt()
            elif chunk.name in ['ID3D11DeviceContext::Draw', 'ID3D11DeviceContext::DrawIndexed']:
                action = actions[index]
                index += 1
                rows.append(dict(event=action.eventId, indices=action.numIndices, stride=stride))
        assert index == len(actions)
        fixed = [row for row in rows if row['stride'] == 48]
        assert fixed, 'No fixed-layout draws in capture'
        # Bindings and shader for three representative fixed-input draws.
        selected = sorted(config.get('events', [v['event'] for v in fixed[:6]+fixed[len(fixed)//2:len(fixed)//2+6]]))
        assert 0 < len(selected) <= 12 and set(selected) <= {row['event'] for row in fixed}
        details = []
        for event in selected:
            controller.SetFrameEvent(event, False)
            state = controller.GetPipelineState()
            snapshot=plain(controller.GetD3D11PipelineState())
            blocks={}
            for stage,label in [(rd.ShaderStage.Vertex,'vertex'),(rd.ShaderStage.Pixel,'pixel'),(rd.ShaderStage.Geometry,'geometry')]:
                reflection=state.GetShaderReflection(stage)
                blocks[label]=[]
                for slot,item in enumerate(reflection.constantBlocks):
                    descriptor=state.GetConstantBlock(stage,slot,0).descriptor
                    raw=bytes(controller.GetBufferData(descriptor.resource,descriptor.byteOffset,descriptor.byteSize))
                    blocks[label].append(dict(name=item.name,bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest(),rows=[hashlib.sha256(raw[i:i+16]).hexdigest() for i in range(0,len(raw),16)]))
                if label=='vertex':
                    assembly=controller.DisassembleShader(state.GetGraphicsPipelineObject(),reflection,'')
                    (Path(config['output']).parent/('shader_'+str(event)+'.asm')).write_text(assembly)
            details.append(dict(event=event,shader=str(state.GetShader(rd.ShaderStage.Vertex)),state=snapshot,constants=blocks,pixel_resources=plain(state.GetReadOnlyResources(rd.ShaderStage.Pixel)),pixel_samplers=plain(state.GetSamplers(rd.ShaderStage.Pixel))))
        return dict(complete=True, draws=len(rows), strides=dict(collections.Counter(row['stride'] for row in rows)),
                    programmable_draws=fixed, all_draws=rows, selected=details,
                    scope='Historical selected programmable draw boundaries; resource IDs do not prove unchanged contents or safe merging. Not a current-frame count or performance measurement.')
    finally:
        if controller is not None:
            controller.Shutdown()
        cap.Shutdown()

config = json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:
    report = main(config)
except Exception:
    report = dict(complete=False, error=traceback.format_exc())
Path(config['output']).write_text(json.dumps(report, indent=2))
sys.exit(0 if report['complete'] else 1)

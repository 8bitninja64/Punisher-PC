"""Read-only bounded inspection of selected draws in a private RenderDoc capture.
Run with qrenderdoc --python and PUNISHER_REPLAY_CONFIG. No resource replacement.
"""
import json,os,sys,traceback,hashlib
from pathlib import Path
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

def main(config):
    output=Path(config['output']);folder=output.parent
    cap=rd.OpenCaptureFile();controller=None
    try:
        status=cap.OpenFile(config['capture'],'',None)
        if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
        status,controller=cap.OpenCapture(rd.ReplayOptions(),None)
        if status!=rd.ResultCode.Succeeded:raise RuntimeError(str(status))
        textures={str(t.resourceId):t for t in controller.GetTextures()}
        report=dict(api=plain(controller.GetAPIProperties()),textures=[plain(t) for t in textures.values()],draws=[],shaders={},messages=plain(controller.GetDebugMessages()))
        exported=set();texture_previews=set()
        for event in config['events']:
            Path(str(output)+'.stage').write_text(str(event))
            controller.SetFrameEvent(event,False);state=controller.GetPipelineState()
            row=dict(event=event,state=plain(controller.GetD3D11PipelineState()),pixel_resources=plain(state.GetReadOnlyResources(rd.ShaderStage.Pixel)),vertex_resources=plain(state.GetReadOnlyResources(rd.ShaderStage.Vertex)))
            report['draws'].append(row)
            for stage in (rd.ShaderStage.Vertex,rd.ShaderStage.Geometry,rd.ShaderStage.Pixel):
                shader=state.GetShader(stage);key=str(shader)
                if shader==rd.ResourceId.Null() or key in report['shaders']:continue
                reflection=state.GetShaderReflection(stage)
                assembly=controller.DisassembleShader(state.GetGraphicsPipelineObject(),reflection,'')
                name='shader_'+str(len(report['shaders']))+'.asm';(folder/name).write_text(assembly)
                report['shaders'][key]=dict(stage=str(stage),assembly=name,sha256=hashlib.sha256(assembly.encode()).hexdigest(),input_signature=plain(reflection.inputSignature),output_signature=plain(reflection.outputSignature),constant_blocks=plain(reflection.constantBlocks))
            row['post_vertex']=plain(controller.GetPostVSData(0,0,rd.MeshDataStage.VSOut))
            row['post_geometry']=plain(controller.GetPostVSData(0,0,rd.MeshDataStage.GSOut))
            for binding in state.GetReadOnlyResources(rd.ShaderStage.Pixel):
                resource=binding.descriptor.resource;key=str(resource)
                if key in textures and key not in texture_previews and len(texture_previews)<4:
                    save=rd.TextureSave();save.resourceId=resource;save.destType=rd.FileType.PNG
                    name='texture_'+str(len(texture_previews))+'.png'
                    result=controller.SaveTexture(save,str(folder/name));texture_previews.add(key)
                    row.setdefault('texture_previews',[]).append(dict(resource=key,path=name,result=str(result)))
            # Export only bounded small previews; no replacement or draw changes.
            for target in state.GetOutputTargets():
                key=str(target.resource)
                if key in textures and key not in exported and len(exported)<4:
                    save=rd.TextureSave();save.resourceId=target.resource;save.destType=rd.FileType.PNG
                    name='target_event_'+str(event)+'.png'
                    result=controller.SaveTexture(save,str(folder/name));exported.add(key)
                    row.setdefault('target_previews',[]).append(dict(resource=key,path=name,result=str(result)))
        # Save the final selected draw's target, separately from intermediate previews.
        for target in state.GetOutputTargets()[:1]:
            save=rd.TextureSave();save.resourceId=target.resource;save.destType=rd.FileType.PNG
            report['final_preview_result']=str(controller.SaveTexture(save,str(folder/'final.png')))
        report['complete']=True;return report
    finally:
        if controller is not None:controller.Shutdown()
        cap.Shutdown()

config=json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:report=main(config)
except Exception:report=dict(complete=False,error=traceback.format_exc())
Path(config['output']).write_text(json.dumps(report,indent=2)+'\n')
sys.exit(0 if report.get('complete') else 1)

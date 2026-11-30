"""Run inside official qrenderdoc --python, using its bundled renderdoc module.

PUNISHER_REPLAY_CONFIG names a private JSON file with capture/output paths.
Exports action/counter evidence and the final draw target for offline comparison.
Replay counters are not host frame timings or guest simulation measurements.
"""
import json
import os
import sys
import struct
from pathlib import Path
import traceback
import renderdoc as rd


def walk(actions):
    for action in actions:
        yield action
        yield from walk(action.children)


def main(config):
    def stage(value):
        Path(config['output'] + '.stage').write_text(value + '\n')
    stage('opening capture file')
    capture = rd.OpenCaptureFile()
    controller = None
    try:
        status = capture.OpenFile(config['capture'], '', None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError('OpenFile: ' + str(status))
        stage('opening replay controller')
        status, controller = capture.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError('OpenCapture: ' + str(status))
        actions = list(walk(controller.GetRootActions()))
        structured = controller.GetStructuredFile()
        replacement = None
        if config.get('replace_pixel_shader'):
            stage('compiling replacement pixel shader')
            original = None
            # Capture fixture has one shared bridge shader. Resolve its ID from
            # the first draw, never from an assumed ResourceId integer.
            first = next(a for a in actions if a.flags & rd.ActionFlags.Drawcall)
            controller.SetFrameEvent(first.eventId, False)
            original = controller.GetPipelineState().GetShader(rd.ShaderStage.Pixel)
            replacement, errors = controller.BuildTargetShader('ps_main', rd.ShaderEncoding.HLSL,
                Path(config['replace_pixel_shader']).read_bytes(), rd.ShaderCompileFlags(), rd.ShaderStage.Pixel)
            if replacement == rd.ResourceId.Null():
                raise RuntimeError('Replacement shader compilation: ' + errors)
            controller.ReplaceResource(original, replacement)
        available = set(controller.EnumerateCounters())
        counters = [getattr(rd.GPUCounter, name) for name in
                    ('EventGPUDuration', 'VSInvocations', 'PSInvocations', 'InputVerticesRead', 'IAPrimitives')
                    if hasattr(rd.GPUCounter, name) and getattr(rd.GPUCounter, name) in available]
        descriptions = {int(c): controller.DescribeCounter(c) for c in counters}
        stage('fetching counters')
        measured = {}
        for value in controller.FetchCounters(counters):
            desc = descriptions[int(value.counter)]
            field = ('d' if desc.resultByteWidth == 8 else 'f') if desc.resultType == rd.CompType.Float else ('u64' if desc.resultByteWidth == 8 else 'u32')
            measured.setdefault(value.eventId, {})[desc.name] = getattr(value.value, field)
        output = dict(api=str(controller.GetAPIProperties().pipelineType),
                      counters=[dict(id=key, name=value.name, unit=str(value.unit), type=str(value.resultType))
                                for key, value in descriptions.items()], actions=[])
        if replacement is not None:
            output['shader_replacement'] = dict(original=str(original), replacement=str(replacement), diagnostics=errors)
        # RenderDoc metadata may omit API duration (-1); never turn missing
        # capture-side timing into zero-cost calls or confuse it with GPU time.
        chunks = {}
        for chunk in structured.chunks:
            value = chunks.setdefault(chunk.name, dict(count=0, timed_count=0, duration_us=0))
            value['count'] += 1
            if chunk.metadata.durationMicro >= 0:
                value['timed_count'] += 1
                value['duration_us'] += chunk.metadata.durationMicro
        output['serialized_calls'] = chunks
        records = {}
        for action in actions:
            record = dict(event=action.eventId, name=action.GetName(structured), flags=int(action.flags),
                          indices=action.numIndices, instances=action.numInstances,
                          counters=measured.get(action.eventId, {}))
            output['actions'].append(record)
            records[action.eventId] = record
        draws = [a for a in actions if a.flags & rd.ActionFlags.Drawcall]
        output['draws'] = len(draws)
        # State selection can replay a large prefix per call. Counter collection
        # covers every action; detailed bindings cover only the eight slowest
        # draws plus the last draw, avoiding an O(draws^2) diagnostic workload.
        selected = sorted(draws, key=lambda a: measured.get(a.eventId, {}).get('GPU Duration', 0), reverse=True)[:8]
        ids = sorted({a.eventId for a in selected} | ({draws[-1].eventId} if draws else set()))
        output['binding_detail_events'] = ids
        Path(config['output'] + '.counters.json').write_text(json.dumps(output, indent=2) + '\n')
        last_target = None
        for event in ids:
            stage('reading selected action ' + str(event))
            controller.SetFrameEvent(event, False)
            pipeline = controller.GetPipelineState()
            records[event].update(vertex_shader=str(pipeline.GetShader(rd.ShaderStage.Vertex)),
                                  pixel_shader=str(pipeline.GetShader(rd.ShaderStage.Pixel)),
                                  vertex_buffers=[dict(resource=str(b.resourceId), offset=b.byteOffset, stride=b.byteStride)
                                                  for b in pipeline.GetVBuffers()],
                                  targets=[str(t.resource) for t in pipeline.GetOutputTargets()])
            targets = pipeline.GetOutputTargets()
            block = pipeline.GetConstantBlock(rd.ShaderStage.Pixel, 0, 0).descriptor
            raw = bytes(controller.GetBufferData(block.resource, block.byteOffset, block.byteSize))
            words = [list(struct.unpack_from('<4I', raw, offset)) for offset in range(0, len(raw), 16)]
            records[event]['pixel_constants'] = dict(resource=str(block.resource), bytes=len(raw), uint4=words)
            # Current Constants appends four bump-matrix float4s to the
            # historical 592-byte layout; the inspected prefix is unchanged.
            if len(raw) in (592, 656):
                records[event]['bridge_state'] = dict(control=words[1], stages=words[2:10],
                    texture_flags=words[32], tests=words[34], misc=words[35])
                if len(raw) == 656:
                    records[event]['bridge_state']['bump_matrix'] = [
                        list(struct.unpack_from('<4f', raw, offset)) for offset in range(592, 656, 16)]
            if targets:
                last_target = targets[0].resource
        if actions and last_target:
            stage('reading final texture')
            controller.SetFrameEvent(actions[-1].eventId, True)
            pixels = bytes(controller.GetTextureData(last_target, rd.Subresource()))
            pixel_path = str(Path(config['output']).with_suffix('.pixels'))
            Path(pixel_path).write_bytes(pixels)
            texture = next(t for t in controller.GetTextures() if t.resourceId == last_target)
            output['final_draw_target'] = dict(resource=str(last_target), width=texture.width,
                                               height=texture.height, format=texture.format.Name(),
                                               bytes=len(pixels), path=pixel_path)
        return output
    finally:
        if controller is not None:
            controller.Shutdown()
        capture.Shutdown()


config = json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
code = 0
try:
    report = main(config)
except Exception:
    report = dict(error=traceback.format_exc())
    code = 1
Path(config['output']).write_text(json.dumps(report, indent=2) + '\n')
# qrenderdoc explicitly handles SystemExit from --python before opening its UI.
# The wrapper must inspect the report because qrenderdoc itself may return zero.
sys.exit(code)

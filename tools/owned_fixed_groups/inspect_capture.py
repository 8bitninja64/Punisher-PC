"""Run in qrenderdoc: identify fixed-input draws by recorded 144-byte layout.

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
        fixed = [row for row in rows if row['stride'] == 144]
        assert fixed, 'No fixed-layout draws in capture'
        # Bindings and shader for three representative fixed-input draws.
        selected = sorted(config.get('events', {fixed[0]['event'], fixed[len(fixed)//2]['event'], max(fixed, key=lambda r: r['indices'])['event']}))
        assert 0 < len(selected) <= 12 and set(selected) <= {row['event'] for row in fixed}
        details = []
        for event in selected:
            controller.SetFrameEvent(event, False)
            state = controller.GetPipelineState()
            reflection = state.GetShaderReflection(rd.ShaderStage.Vertex)
            assembly = controller.DisassembleShader(state.GetGraphicsPipelineObject(), reflection, '')
            path = Path(config['output']).parent / ('fixed_shader_' + str(event) + '.asm')
            path.write_text(assembly)
            slots = [i for i, item in enumerate(reflection.constantBlocks) if item.name == 'FixedState']
            assert len(slots) == 1
            block = state.GetConstantBlock(rd.ShaderStage.Vertex, slots[0], 0).descriptor
            constants = bytes(controller.GetBufferData(block.resource, block.byteOffset, block.byteSize))
            assert len(constants) >= 1088
            pixel = state.GetConstantBlock(rd.ShaderStage.Pixel, 0, 0).descriptor
            pixel_constants = bytes(controller.GetBufferData(pixel.resource, pixel.byteOffset, pixel.byteSize))
            details.append(dict(event=event, shader=str(state.GetShader(rd.ShaderStage.Vertex)),
                controls=list(struct.unpack_from('<4I', constants, 6*16)),
                fixed_rows_sha256=[hashlib.sha256(constants[i:i+16]).hexdigest() for i in range(0,1088,16)],
                pixel_constants_sha256=hashlib.sha256(pixel_constants).hexdigest(),
                assembly=path.name, constant_blocks=[dict(name=b.name, bytes=b.byteSize) for b in reflection.constantBlocks],
                textures=[str(b.descriptor.resource) for b in state.GetReadOnlyResources(rd.ShaderStage.Pixel)],
                vertex_buffers=[dict(resource=str(b.resourceId), stride=b.byteStride) for b in state.GetVBuffers() if b.resourceId != rd.ResourceId.Null()]))
        return dict(complete=True, draws=len(rows), strides=dict(collections.Counter(row['stride'] for row in rows)),
                    fixed_draws=fixed, selected=details,
                    scope='Recorded draw layout and selected pipeline states; not exact append-hit counts, timing, or full visual equivalence.')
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

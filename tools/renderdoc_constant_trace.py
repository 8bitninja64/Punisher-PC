"""Inspect the retained frame's vertex constants in official qrenderdoc Python.

PUNISHER_REPLAY_CONFIG supplies private capture/output paths. This is an upper
bound on merging opportunities: it does not prove all other draw state agrees.
No replay resource is changed, and no title process is started.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import time
import traceback
import renderdoc as rd


def walk(actions):
    for action in actions:
        yield action
        yield from walk(action.children)


def main(config):
    output = Path(config['output'])
    if output.exists():
        raise RuntimeError('Output already exists')
    capture = rd.OpenCaptureFile()
    controller = None
    raw_file = None
    started = time.monotonic()
    try:
        status = capture.OpenFile(config['capture'], '', None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError('OpenFile: ' + str(status))
        status, controller = capture.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError('OpenCapture: ' + str(status))
        draws = [a for a in walk(controller.GetRootActions()) if a.flags & rd.ActionFlags.Drawcall]
        shaders = {}
        records = []
        raw_file = Path(str(output)+'.buffers').open('xb')
        previous = None
        same_shader = full_changes = unused_changes = 0
        complete = True
        for action in draws:
            # Ordinary vertices have already been transformed on CPU and use a
            # different constant layout. They also break adjacent merge runs.
            if not action.flags & rd.ActionFlags.Indexed:
                previous = None
                continue
            if time.monotonic() - started > 150:
                complete = False
                break
            Path(str(output)+'.stage').write_text('event '+str(action.eventId)+'\n')
            controller.SetFrameEvent(action.eventId, False)
            state = controller.GetPipelineState()
            shader = str(state.GetShader(rd.ShaderStage.Vertex))
            reflection = state.GetShaderReflection(rd.ShaderStage.Vertex)
            if shader not in shaders:
                assembly = controller.DisassembleShader(state.GetGraphicsPipelineObject(), reflection, '')
                if 'vs_5_0' not in assembly:
                    raise RuntimeError('Unexpected shader disassembly')
                body = '\n'.join(line for line in assembly.splitlines() if 'dcl_constantbuffer' not in line)
                # RenderDoc names the array c[] when reflection is available;
                # native DXBC disassembly may retain its cb1[] binding instead.
                operands = re.findall(r'\b(?:cb1|c)\[([^\]]+)\]', body)
                direct = all(re.fullmatch(r'\d+', operand) for operand in operands)
                used = sorted({int(operand) for operand in operands}) if direct else []
                if any(index >= 192 for index in used):
                    direct = False
                slots = [i for i, block in enumerate(reflection.constantBlocks) if block.name == 'VC']
                shaders[shader] = dict(direct=direct, used=used, blocks=slots,
                    assembly_sha256=hashlib.sha256(assembly.encode()).hexdigest())
                (output.parent/('shader_'+str(len(shaders))+'.asm')).write_text(assembly)
            metadata = shaders[shader]
            record = dict(event=action.eventId, shader=shader, indices=action.numIndices)
            records.append(record)
            if not metadata['direct'] or len(metadata['blocks']) != 1:
                previous = None
                continue
            descriptor = state.GetConstantBlock(rd.ShaderStage.Vertex, metadata['blocks'][0], 0).descriptor
            raw = bytes(controller.GetBufferData(descriptor.resource, descriptor.byteOffset, descriptor.byteSize))
            if len(raw) != 3072:
                raise RuntimeError('Unexpected resident constant buffer size: '+str(len(raw)))
            record['constants_sha256'] = hashlib.sha256(raw).hexdigest()
            record['raw_offset'] = raw_file.tell()
            raw_file.write(raw)
            record['used_sha256'] = hashlib.sha256(b''.join(raw[i*16:i*16+16] for i in metadata['used'])).hexdigest()
            record['targets'] = [str(t.resource) for t in state.GetOutputTargets()]
            if previous is not None and previous['shader'] == shader:
                same_shader += 1
                if previous['constants_sha256'] != record['constants_sha256']:
                    full_changes += 1
                    if previous['used_sha256'] == record['used_sha256']:
                        unused_changes += 1
                        record['unused_only_change_from'] = previous['event']
            previous = record
            if len(records) % 16 == 0:
                raw_file.flush()
                Path(str(output)+'.partial.json').write_text(json.dumps(dict(shaders=shaders,records=records,complete=False),indent=2))
        return dict(complete=complete, stop_reason='complete' if complete else '150-second bound',
            draws=len(draws), shaders=shaders, records=records,
            adjacent_resident_same_shader=same_shader, full_constant_changes=full_changes,
            unused_only_changes=unused_changes, elapsed_seconds=time.monotonic()-started,
            scope='Offline upper bound; other draw state and geometry were not compared')
    finally:
        if raw_file is not None:
            raw_file.close()
        if controller is not None:
            controller.Shutdown()
        capture.Shutdown()


config = json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:
    report = main(config)
except Exception:
    report = dict(error=traceback.format_exc())
with Path(config['output']).open('x') as stream:
    json.dump(report, stream, indent=2)
sys.exit(1 if 'error' in report else 0)

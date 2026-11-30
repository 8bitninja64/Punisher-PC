"""Measure exact draw-local ordinary vertex duplication in a retained capture.

No resources are replaced. Optional vertex export is restricted to private/.
These counts are opportunity bounds, not timings or a safe cross-draw cache.
"""
import json
import hashlib
import os
from pathlib import Path
import sys
import time
import traceback
import renderdoc as rd


def walk(actions):
    for action in actions:
        yield action
        yield from walk(action.children)


def audit(config):
    cap = rd.OpenCaptureFile()
    controller = None
    start = time.monotonic()
    try:
        status = cap.OpenFile(config['capture'], '', None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        status, controller = cap.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        rows = []
        draws = [a for a in walk(controller.GetRootActions())
                 if a.flags & rd.ActionFlags.Drawcall]
        if len(draws) > 500:
            raise RuntimeError('Draw limit exceeded')
        ordinary = [a for a in draws if not a.flags & rd.ActionFlags.Indexed]
        # Replaying a prefix per event is expensive. Bound this opportunity
        # audit to the largest twelve draws and report coverage explicitly.
        selected = sorted(sorted(ordinary, key=lambda a: a.numIndices,
                                 reverse=True)[:12], key=lambda a: a.eventId)
        export = None
        if config.get('vertex_export'):
            export = Path(config['vertex_export']).resolve()
            # qrenderdoc --python does not define __file__; launch from root.
            private = Path.cwd() / 'private'
            if not (Path.cwd() / 'CLAUDE.md').is_file():
                raise RuntimeError('Run the exporter from the project root')
            try:
                export.relative_to(private.resolve())
            except ValueError:
                raise RuntimeError('Vertex export must remain private')
            export.mkdir(exist_ok=False)
        for action in selected:
            if time.monotonic() - start > 50:
                raise RuntimeError('Replay deadline exceeded')
            if action.flags & rd.ActionFlags.Indexed:
                continue
            controller.SetFrameEvent(action.eventId, False)
            buffers = controller.GetPipelineState().GetVBuffers()
            if not buffers or buffers[0].byteStride != 128:
                raise RuntimeError('Unexpected ordinary vertex layout')
            vb = buffers[0]
            count = action.numIndices
            if not count or count % 3 or count > 65536:
                raise RuntimeError('Unexpected triangle-list size')
            data = bytes(controller.GetBufferData(
                vb.resourceId, vb.byteOffset + action.vertexOffset * 128, count * 128))
            if len(data) != count * 128:
                raise RuntimeError('Incomplete vertex read')
            unique = len({data[i:i+128] for i in range(0, len(data), 128)})
            rows.append(dict(event=action.eventId, vertices=count, unique=unique,
                             original_bytes=len(data), indexed_bytes=unique*128+count*4))
            if export is not None:
                name = 'event_%d.bin' % action.eventId
                (export / name).write_bytes(data)
                rows[-1].update(file=name, sha256=hashlib.sha256(data).hexdigest())
        return dict(complete=True, draws=rows,
                    ordinary_draws=len(ordinary), selected_draws=len(selected),
                    all_ordinary_vertices=sum(a.numIndices for a in ordinary),
                    totals={key: sum(row[key] for row in rows) for key in
                            ('vertices', 'unique', 'original_bytes', 'indexed_bytes')},
                    elapsed_seconds=time.monotonic()-start,
                    limitations=['Historical captured frame, not current-build timing.',
                                 'Exact 128-byte equality within each draw only.',
                                 'Indexed estimate excludes deduplication CPU cost and extra Map/draw binding.',
                                 'No ordering, state, alias or completion boundaries removed.'])
    finally:
        if controller is not None:
            controller.Shutdown()
        cap.Shutdown()


config = json.loads(Path(os.environ['PUNISHER_REPLAY_CONFIG']).read_text())
try:
    report = audit(config)
except Exception:
    report = dict(complete=False, error=traceback.format_exc())
Path(config['output']).write_text(json.dumps(report, indent=2)+'\n')
sys.exit(0 if report['complete'] else 1)

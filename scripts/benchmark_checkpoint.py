"""Bounded, isolated checkpoint rendering benchmark (not a gameplay acceptance test)."""
from pathlib import Path
import argparse
import csv
import hashlib
import importlib.util
import json
import math
import os
import re
import shutil
import subprocess
import struct
import time

ROOT = Path(__file__).resolve().parents[1]
PRIVATE = ROOT / 'private'
FIXTURE = PRIVATE / 'benchmarks' / 'section2_fixture'
EXPECTED_XBE = '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3'


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024*1024), b''):
            h.update(block)
    return h.hexdigest()


def inventory(folder):
    return {p.relative_to(folder).as_posix(): digest(p)
            for p in sorted(folder.rglob('*')) if p.is_file()}


def percentile(values, fraction):
    ordered = sorted(values)
    at = (len(ordered)-1)*fraction
    lo, hi = math.floor(at), math.ceil(at)
    return ordered[lo]+(ordered[hi]-ordered[lo])*(at-lo)


def register_span_capability(receipt, root):
    patches=list((root/'patches/xboxrecomp').glob('*-register-spans.patch'))
    return bool(receipt and len(patches)==1 and
        receipt.get('framework_patch_hashes',{}).get(patches[0].name)==digest(patches[0]))


def active_workload_commands(repeats=1):
    # Ordinary inputs, serialized by the existing live-pad queue. Four cycles
    # take about16 seconds including its200ms release between commands.
    if not 1 <= repeats <= 7:
        raise ValueError('Active workload repeats must be in 1..7')
    # Version2: 25% was below the original game's 30% deadzone.
    return ['rright:900:40','rt:150','lup:350:40',
            'rleft:900:40','rt:150','ldown:350:40'] * (4*repeats)


def active_workload_delivery(text, first_step, count):
    fired={int(m.group(1)) for m in re.finditer(r'PAD: t=\d+ ms step (\d+)\b',text)}
    return all(step in fired for step in range(first_step,first_step+count))


def register_span_volume(text, enabled):
    rows=[]
    for line in text.splitlines():
        if not line.startswith('[REGISTER SPANS]'): continue
        match=re.fullmatch(r'\[REGISTER SPANS\] enabled=(\d+) declared_packets=(\d+) declared_words=(\d+)',line)
        if not match: raise ValueError('Malformed register-span audit')
        mode,packets,words=map(int,match.groups())
        if mode!=int(enabled) or not 2*packets<=words<=128*packets:
            raise ValueError('Inconsistent register-span mode or volume')
        if rows and (packets<rows[-1]['declared_packets'] or words<rows[-1]['declared_words']):
            raise ValueError('Register-span counters moved backwards')
        rows.append(dict(enabled=mode,declared_packets=packets,declared_words=words))
    if not rows: raise ValueError('Missing register-span audit')
    return rows


def capture_ready(elapsed, unpaused, final_input_seen):
    # The controller's script clock starts at its first USB poll, not process
    # launch. Wait for delivery and settling, even when that clock starts late.
    return final_input_seen is not None and elapsed >= max(105 if unpaused else 90, final_input_seen + 2)


def complete_capture(path, earliest_ns):
    """Reject startup images and files still being written by the renderer."""
    try:
        stat = path.stat()
        with path.open('rb') as f:
            header = f.read(14)
        return (stat.st_mtime_ns >= earliest_ns and len(header) == 14
                and header[:2] == b'BM'
                and struct.unpack_from('<I', header, 2)[0] == stat.st_size)
    except OSError:
        return False


def valid_vertex_record(path):
    data=path.read_bytes()
    if len(data)!=5648:
        return False
    magic,start,context,count=struct.unpack_from('<4I',data)
    if magic!=0x56534332 or context or start>=136 or not 1<=count<=136-start:
        return False
    return all(bool(struct.unpack_from('<I',data,16+(start+i)*16+12)[0]&1)==(i==count-1)
               for i in range(count))


def summarize(path):
    with path.open() as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError('No completed frame intervals')
    times = [float(r['frame_ms']) for r in rows]
    if any(not math.isfinite(v) or v <= 0 for v in times):
        raise ValueError('Invalid frame intervals')
    return dict(frames=len(rows), median_ms=percentile(times,.5), p95_ms=percentile(times,.95),
                mean_ms=sum(times)/len(times), fps=1000*len(times)/sum(times),
                totals={k:sum(float(r[k]) for r in rows) for k in rows[0] if k!='frame_ms'})


def summarize_measurement(out, report, text, frames, minimum_ms=0):
    report['fault_lines']=[l for l in text.splitlines() if any(s in l for s in ('[STOP]','[UNRESOLVED]','[D3D11 STOP]','[BENCH ERROR]','[VERTEX CAPTURE ERROR]','[CPU CAPTURE ERROR]','[CRASH]','[WATCHDOG]','[BENCH PARTIAL]'))]
    report['measurement_partial']='[BENCH PARTIAL]' in text
    if (out/'frames.csv').exists():
        report['partial_metrics' if report['measurement_partial'] else 'metrics']=summarize(out/'frames.csv')
    actual=report.get('metrics',{}).get('frames',0)
    measured_ms=report.get('metrics',{}).get('mean_ms',0)*actual
    count_ok=actual>=frames if minimum_ms else actual==frames
    duration_ok=(not minimum_ms or (measured_ms>=minimum_ms and
        f'[BENCH] minimum measurement ms={minimum_ms}\n' in text))
    report['measurement_complete']=(report['exit_code']==0 and not report['measurement_partial'] and not report['fault_lines']
        and report['fixture_unchanged'] and f'[BENCH] completed {actual} flip intervals; controlled exit' in text
        and count_ok and duration_ok)


def select_normal_engine(args):
    """Select the accepted engine paths; existing receipt gates remain mandatory."""
    conflicts = ('packed_inputs', 'geometry_cache', 'hrtf_optimized',
                 'disable_identity_tail', 'ack_poll_reference', 'gp_dsp',
                 'resource_batching', 'range_copy')
    if any(getattr(args, name, False) for name in conflicts) or args.image_policy != 2:
        raise ValueError('--normal-engine excludes experimental/reference engine overrides')
    for name in ('compact_inputs', 'protection_leases', 'register_spans',
                 'indexed_fixed', 'fixed_index_epochs', 'indexed_programs', 'pfb_service', 'raw_program'):
        setattr(args, name, True)
    # Default in the launcher since the 2026-11-27 AB/BA (async_semaphore_01).
    args.async_semaphore = not getattr(args, 'sync_semaphore', False)
    # Deferred fence signal, default since the 2026-11-27 AB/BA (async_fence_01).
    args.async_fence = args.async_semaphore and not getattr(args, 'sync_fence', False)
    # D3D11 submit thread, default since the 2026-11-27 AB/BA (submit_thread_01).
    args.submit_thread = args.async_semaphore and not getattr(args, 'single_submit', False)
    # Exact decode hot paths, default since decode_hot_paths_02.
    if not getattr(args, 'decode_reference', False):
        args.decode_fast = True
        # Second set, default since decode_hot_paths_03.
        if not getattr(args, 'decode_level1', False):
            args.decode_fast2 = True
    # Persistent shader bytecode cache, as the launcher (shader_cache_01).
    if getattr(args, 'shader_cache', None) is None and not getattr(args, 'no_shader_cache', False):
        args.shader_cache = ROOT / 'private/test_evidence/bench_shader_cache'
    if args.gp_jit is None:
        from gp_backend import default_gp_backend
        args.gp_jit = default_gp_backend(ROOT)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--init-fixture', action='store_true')
    ap.add_argument('--normal-engine', action='store_true', help='Select all accepted launcher engine paths and verified GP backend; fail on missing receipts')
    ap.add_argument('--name', default='checkpoint_baseline')
    ap.add_argument('--frames', type=int, default=180)
    ap.add_argument('--thread-cycles', action='store_true', help='Diagnostic per-frame graphics/game cycle deltas; not CPU milliseconds or scheduler attribution')
    ap.add_argument('--register-spans', action='store_true', help='Opt-in isolated register-packet experiment; requires an explicit matching experimental executable')
    ap.add_argument('--register-span-audit', action='store_true', help='Diagnostic cumulative eligible-packet volume, not measured-window CPU timing')
    ap.add_argument('--min-measure-ms', type=int, choices=range(1,150001), metavar='1..150000', help='Require both frame count and duration; needs matching benchmark source receipt')
    ap.add_argument('--max-measure-ms', type=int, choices=range(1,30001), metavar='1..30000', help='Diagnostic worker deadline; partial output exits nonzero and is not benchmark acceptance')
    ap.add_argument('--executable', type=Path, help='Explicit preserved reference or candidate executable')
    ap.add_argument('--profile', action='store_true', help='Separate diagnostic run; not comparable to quiet timing')
    ap.add_argument('--sample-fast', action='store_true', help='Sample the busiest CPU thread every 200 ms; implies --profile')
    ap.add_argument('--pfb-latency', action='store_true', help='Bounded request/ack and graphics phase timestamps; diagnostic only')
    ap.add_argument('--gpu-timestamps', action='store_true', help='One frame of bounded GPU draw timestamps; diagnostic only, not quiet FPS')
    ap.add_argument('--sample-both', action='store_true', help='Bounded buffered stacks of graphics and game threads; diagnostic only')
    ap.add_argument('--sample-buffered', action='store_true', help='Diagnostic bounded stacks from the actual GPU worker, buffered during measurement')
    ap.add_argument('--audio-host', action='store_true', help='Diagnostic XAudio2 queue/starvation accounting; not a quiet timing run')
    ap.add_argument('--hrtf-reference', action='store_true', help='Use the unchanged scalar HRTF filter for a same-executable control')
    ap.add_argument('--ack-poll-reference', action='store_true', help='All-register control for the archived vblank-poll experimental build; normal builds already use this behavior')
    ap.add_argument('--hrtf-optimized', action='store_true', help='Opt in to the offline-verified exact HRTF filter; in-game acceptance remains open')
    ap.add_argument('--gp-dsp', action='store_true', help='Opt in to actual GP DSP execution for this bounded run')
    ap.add_argument('--gp-jit', type=Path, help='Use a verified locally built GP JIT DLL')
    ap.add_argument('--image-policy', type=int, choices=(0,1,2), default=2,
                    help='Contiguous image exclusion: 0 overlap control, 1 preference, 2 strict')
    ap.add_argument('--capture-vertices', action='store_true', help='Diagnostic corpus collection; not a timing baseline')
    ap.add_argument('--capture-input-footprint', action='store_true', help='Diagnostic-only bounded resident input observations')
    ap.add_argument('--capture-geometry', action='store_true', help='Diagnostic 4096-submission hash trace; implies --resident, not a timing baseline')
    ap.add_argument('--renderdoc', type=Path, help='Diagnostic renderdoc.dll path; captures one guest-flip interval, not a timing baseline')
    ap.add_argument('--resident-fixed', action='store_true', help='Opt-in GPU fixed-function lighting for qualified large batches')
    ap.add_argument('--indexed-fixed', action='store_true', help='Receipt-qualified indexed GPU fixed-state batches')
    ap.add_argument('--fixed-index-epochs', action='store_true', help='Receipt-qualified fixed index generations; requires --indexed-fixed')
    ap.add_argument('--indexed-programs', action='store_true', help='Receipt-qualified programmable constant batching')
    ap.add_argument('--pfb-service', action='store_true', help='Receipt-qualified event-driven PFB service')
    ap.add_argument('--resident', action='store_true', help='Opt-in experimental GPU-resident programmable draws')
    ap.add_argument('--disable-identity-tail', action='store_true', help='Reference control for exact combiner-tail shortcut')
    ap.add_argument('--unpaused', action='store_true', help='Resume the isolated checkpoint before capture and timing; no navigation/combat')
    ap.add_argument('--active-workload', action='store_true', help='Bounded look/move/fire during measurement, with one verification capture; not quiet A/B or combat acceptance')
    ap.add_argument('--sustained-workload', action='store_true', help='Seven active sequences (112s); requires >=4800 frames and >=120s measured wall, bounded by a 300s watchdog')
    ap.add_argument('--smoke-inputs', action='store_true', help='Short movement/look/fire sequence before capture; implies --unpaused, not a timing comparison')
    ap.add_argument('--packed-inputs', action='store_true', help='Opt-in packed resident attributes; implies --resident')
    ap.add_argument('--compact-inputs', action='store_true', help='Opt-in compact executor-to-renderer attributes; implies --resident')
    ap.add_argument('--geometry-cache', action='store_true', help='Opt-in exact immutable geometry reuse; implies --resident')
    ap.add_argument("--resource-batching", action="store_true", help="Opt-in same-draw stage reuse and batched readback copies")
    ap.add_argument("--range-copy", action="store_true", help="Opt-in alias-aware image-copy readback ranges")
    ap.add_argument("--deferred-readback", action="store_true", help="Opt-in protected target CPU visibility")
    ap.add_argument("--texture-write-tracking", action="store_true", help="Opt-in alias-complete texture write tracking")
    ap.add_argument("--protection-leases", action="store_true", help="Opt-in synchronous protection windows; implies texture tracking")
    ap.add_argument("--raw-program", action="store_true", help="Raw programmable vertex inputs (patch 52z); part of --normal-engine like the play launcher")
    ap.add_argument("--async-semaphore", action="store_true", help="Opt-in asynchronous guest semaphore releases (patch 53z): publish after real GPU completion tickets")
    ap.add_argument("--swmethod-stats", action="store_true", help="Diagnostic: cumulative software-method counts every 5 s")
    ap.add_argument("--display-aspect", help="Diagnostic: display aspect W:H only")
    ap.add_argument("--target-audit", action="store_true", help="Diagnostic: colour-target CPU-visibility states every 5 s")
    ap.add_argument("--d3d-present", action="store_true", help="The launcher's D3D11 presenter (vsync, present-on-change) instead of GDI")
    ap.add_argument("--gpu-present", action="store_true", help="Opt-in: GPU-owned front buffers go to the window as shared textures (implies --d3d-present)")
    ap.add_argument("--render-scale", type=int, choices=(1,2,3,4), help="Internal render scale (PUNISHER_RENDER_SCALE)")
    ap.add_argument("--frame-dump", type=int, metavar="N", help="Diagnostic: write hand-off frame N (0: first measured frame) at its rendered size (needs --gpu-present)")
    ap.add_argument("--cheats", help="Developer cheats at start (PUNISHER_CHEATS: all or invulnerable,slaughter,env_actions,ammo)")
    ap.add_argument("--single-submit", action="store_true", help="Reference: D3D11 submission on the decode thread under --normal-engine (launcher --single-submit)")
    ap.add_argument("--submit-thread", action="store_true", help="Opt-in: D3D11 submission on its own thread (PUNISHER_SUBMIT_THREAD)")
    ap.add_argument("--no-packet-pool", action="store_true", help="Reference: allocate every draw packet (PUNISHER_PACKET_POOL=0)")
    ap.add_argument("--io-epoch-reference", action="store_true", help="Reference: every host I/O revalidates all guarded textures (PUNISHER_IO_EPOCH_PRECISE=0)")
    ap.add_argument("--guard-reference", action="store_true", help="Reference: walk texture guard pages on every use (PUNISHER_GUARD_CACHE=0)")
    ap.add_argument("--shader-cache", type=Path, help="Persistent HLSL bytecode cache folder (PUNISHER_SHADER_CACHE)")
    ap.add_argument("--no-shader-cache", action="store_true", help="Reference: compile every shader at start under --normal-engine")
    ap.add_argument("--shader-cache-verify", action="store_true", help="Diagnostic: compile anyway and stop on any difference from the cache")
    ap.add_argument("--lock-audit", action="store_true", help="Diagnostic: log renderer-lock holds of 50 ms or more (PUNISHER_LOCK_AUDIT=1)")
    ap.add_argument("--decode-reference", action="store_true", help="Reference: original per-draw decode forms under --normal-engine")
    ap.add_argument("--decode-level1", action="store_true", help="Reference: only the first set of decode forms under --normal-engine")
    ap.add_argument("--no-runpb-guard", action="store_true", help="Reference: no RunPushBuffer return guard or fixup throttle")
    ap.add_argument("--gpu-fog", action="store_true", help="Fogged batches on the GPU paths (PUNISHER_GPU_FOG=1)")
    ap.add_argument("--split-stats", action="store_true", help="Diagnostic: ring vs static pushbuffer consume time (RECOMP_PB_SPLIT_STATS=1)")
    ap.add_argument("--draw-merge", action="store_true", help="Consecutive draws with no state change drawn as one batch (RECOMP_DRAW_MERGE=1)")
    ap.add_argument("--native-matmul", type=int, choices=(1,2), help="Title 4x4 matrix multiply as exact host code (PUNISHER_NATIVE_MATMUL=1; 2 = verify against the generated code)")
    ap.add_argument("--apu-env-reference", action="store_true", help="Reference: APU MMIO handler looks up RECOMP_APU_TRACE on every access (RECOMP_APU_ENV_CACHE=0)")
    ap.add_argument("--draw-merge-verify", action="store_true", help="Diagnostic: draw merge plus a state check at every merged flush (RECOMP_DRAW_MERGE_VERIFY=1)")
    ap.add_argument("--early-release", action="store_true", help="Releases publish once the renderer consumed earlier work (PUNISHER_EARLY_RELEASE=1)")
    ap.add_argument("--render-worker", action="store_true", help="Renderer calls on their own thread (PUNISHER_RENDER_WORKER=1)")
    ap.add_argument("--decode-fast2", action="store_true", help="Second set of exact decode forms too: lazy depth clear, per-batch attribute readers (PUNISHER_DECODE_FAST=2)")
    ap.add_argument("--decode-fast", action="store_true", help="Exact cheaper executor/renderer per-draw forms (PUNISHER_DECODE_FAST=1)")
    ap.add_argument("--decode-verify", action="store_true", help="Diagnostic: fast forms plus the reference forms, stop on any difference (PUNISHER_DECODE_VERIFY=1)")
    ap.add_argument("--guest-vsync-off", action="store_true", help="The game's own vsync switch off: no per-frame GPU wait (PUNISHER_GUEST_VSYNC=0), with the RunPushBuffer return guard (RECOMP_PB_RUNPB_RETURN)")
    ap.add_argument("--widescreen", action="store_true", help="The game's own widescreen projection (PUNISHER_WIDESCREEN) and a 16:9 display")
    ap.add_argument("--async-fence", action="store_true", help="Opt-in: defer the method-5 fence signal behind its GPU completion ticket (needs async semaphores)")
    ap.add_argument("--sync-fence", action="store_true", help="Reference: async releases without the deferred fence signal under --normal-engine (launcher --sync-fence)")
    ap.add_argument("--sync-semaphore", action="store_true", help="Reference: synchronous guest semaphore releases under --normal-engine (launcher --sync-semaphore)")
    args = ap.parse_args()
    if args.normal_engine:
        select_normal_engine(args)
    if args.fixed_index_epochs and not args.indexed_fixed:
        raise ValueError('Fixed index epochs require --indexed-fixed')
    args.active_workload = args.active_workload or args.sustained_workload
    if args.sustained_workload and args.frames < 4800:
        raise ValueError('Sustained workload requires at least4800 frames')
    workload_repeats = 7 if args.sustained_workload else 1
    watchdog_seconds = 300 if args.sustained_workload else 160
    args.sample_buffered = args.sample_buffered or args.sample_both
    args.profile = args.profile or args.sample_fast
    args.unpaused = args.unpaused or args.smoke_inputs or args.active_workload
    if args.active_workload and (args.smoke_inputs or args.frames < 900):
        raise ValueError("Active workload requires at least900 frames and excludes smoke-inputs")
    if not args.name.replace('_','').isalnum() or not 1 <= args.frames <= 10000:
        raise ValueError('Invalid run name/frame count')
    if digest(PRIVATE/'extracted/default.xbe') != EXPECTED_XBE:
        raise ValueError('Unsupported executable')
    manifest_path = FIXTURE.parent/'section2_fixture.json'
    if args.init_fixture:
        if FIXTURE.exists() or manifest_path.exists():
            raise ValueError('Fixture already exists; refusing to replace the baseline')
        FIXTURE.mkdir(parents=True)
        # Partition images are runtime-created volume scaffolding, not the host
        # UDATA save files. Cache files are retained to hold cache warmth constant.
        for p in (PRIVATE/'saves').iterdir():
            if p.is_file() and p.name.startswith('Partition') and p.suffix=='.img':
                continue
            dest=FIXTURE/p.name
            if p.is_dir(): shutil.copytree(p,dest)
            else: shutil.copy2(p,dest)
        manifest_path.write_text(json.dumps(inventory(FIXTURE),indent=2)+'\n')
        print(f'Created immutable-by-verification fixture: {manifest_path}')
        return
    expected = json.loads(manifest_path.read_text())
    if inventory(FIXTURE)!=expected:
        raise ValueError('Fixture hashes changed')
    exe=(args.executable or ROOT/'build/native/RelWithDebInfo/punisher_probe.exe').resolve()
    receipt_path=exe.with_suffix(exe.suffix+'.build.json')
    receipt=json.loads(receipt_path.read_text()) if receipt_path.exists() else None
    if receipt and receipt.get('sha256')!=digest(exe):
        raise ValueError('Executable build receipt hash mismatch')
    if args.indexed_fixed:
        from fixed_batches import indexed_fixed_capability
        if not indexed_fixed_capability(receipt,ROOT):
            raise ValueError('Indexed fixed states require matching renderer, shader and framework patch receipts')
        args.resident_fixed=True
    if args.fixed_index_epochs:
        from fixed_batches import fixed_index_capability
        if not fixed_index_capability(receipt,ROOT):
            raise ValueError('Fixed index epochs require a matching framework patch receipt')
    if args.pfb_service and args.pfb_latency:
        raise ValueError("PFB latency recorder does not yet observe independent service acknowledgments")
    if args.pfb_service:
        from pfb_service import pfb_service_capability
        if not pfb_service_capability(receipt,ROOT):
            raise ValueError("PFB service requires matching runtime and source receipts")
    if args.indexed_programs:
        from fixed_batches import indexed_program_capability
        if not indexed_program_capability(receipt,ROOT):
            raise ValueError('Indexed programs require matching renderer and shader source receipts')
    if args.min_measure_ms:
        hashes={k.replace('\\','/'):v for k,v in (receipt or {}).get('source_sha256',{}).items()}
        header='src/renderer/frame_benchmark.h'
        if hashes.get(header)!=digest(ROOT/header):
            raise ValueError('Minimum duration requires a build receipt matching the current frame benchmark')
        if args.max_measure_ms and args.max_measure_ms<args.min_measure_ms:
            raise ValueError('Maximum measurement duration is below the minimum')
    if args.register_spans or args.register_span_audit:
        if not receipt or not ((args.executable and receipt.get('register_span_experiment') is True) or register_span_capability(receipt,ROOT)):
            raise ValueError('Register spans require a receipt-verified integrated or explicit experimental build')
    if args.capture_input_footprint:
        header='tools/input_footprint_probe/capture.h'
        if not receipt or receipt.get('diagnostic_source_sha256',{}).get(header)!=digest(ROOT/header):
            raise ValueError('Input footprint capture requires a matching diagnostic build receipt')
    out=PRIVATE/'test_evidence'/args.name
    out.mkdir(exist_ok=False)
    shutil.copytree(FIXTURE,out/'saves')
    env={k:v for k,v in os.environ.items() if not k.startswith(('RECOMP_','PUNISHER_'))}
    settings={
      'PUNISHER_RENDERER':'d3d11','PUNISHER_SAVE_DIR':str(out/'saves'),
      'PUNISHER_BENCH_CSV':str(out/'frames.csv'),'PUNISHER_BENCH_TRIGGER':str(out/'measure.trigger'),
      'PUNISHER_BENCH_FRAMES':str(args.frames),'RECOMP_UNIMPL_TRAP':'1','RECOMP_WATCHDOG_SECS':str(watchdog_seconds),
      'PUNISHER_CRASH_DUMP':str(out/'crash.dmp'),'PUNISHER_CRASH_FULL':'1',
      'RECOMP_FB_WINDOW':'1','RECOMP_FB_WINDOW_SCALE':'1','RECOMP_FB_DUMP':str(out/'scene'),
      'RECOMP_FB_DUMP_FLIPS':str(out/'capture.trigger'),
      'RECOMP_PAD_SCRIPT':'10000:start:500,15000:a:500,22000:a:500,30000:a:500,38000:a:500,46000:a:500,53000:a:500,60000:a:500,70000:a:500,80000:start:500',
    }
    if args.active_workload:
        settings['RECOMP_PAD_LIVE']=str(out/'input.txt');(out/'input.txt').touch()
    if args.min_measure_ms: settings['PUNISHER_BENCH_MIN_MS']=str(args.min_measure_ms)
    if args.max_measure_ms: settings['PUNISHER_BENCH_MAX_MS']=str(args.max_measure_ms)
    if args.thread_cycles: settings['PUNISHER_BENCH_CYCLES']='1'
    if args.register_spans: settings['PUNISHER_REGISTER_SPANS']='1'
    if args.raw_program: settings['PUNISHER_RAW_PROGRAM']='1'
    if args.async_semaphore: settings['PUNISHER_ASYNC_SEMAPHORE']='1'
    if args.async_fence: settings['PUNISHER_ASYNC_FENCE']='1'
    if args.widescreen: settings['PUNISHER_WIDESCREEN']='1'
    # The RunPushBuffer return guard and fixup throttle, in every mode as play_native.py.
    if not args.no_runpb_guard:
        settings.update(RECOMP_PB_RING_DEVICE='0x32E928',RECOMP_PB_RING_ANCHOR='0',RECOMP_PB_RUNPB_RETURN='1',PUNISHER_FIXUP_THROTTLE='40')
    if args.guest_vsync_off:
        settings.update(PUNISHER_GUEST_VSYNC='0')
    if args.decode_fast: settings['PUNISHER_DECODE_FAST']='1'
    if args.decode_fast2: settings['PUNISHER_DECODE_FAST']='2'
    if args.render_worker: settings['PUNISHER_RENDER_WORKER']='1'
    if args.early_release: settings['PUNISHER_EARLY_RELEASE']='1'
    if args.gpu_fog: settings['PUNISHER_GPU_FOG']='1'
    if args.split_stats: settings['RECOMP_PB_SPLIT_STATS']='1'
    if args.draw_merge or args.draw_merge_verify: settings['RECOMP_DRAW_MERGE']='1'
    if args.draw_merge_verify: settings['RECOMP_DRAW_MERGE_VERIFY']='1'
    if args.native_matmul: settings['PUNISHER_NATIVE_MATMUL']=str(args.native_matmul)
    if args.apu_env_reference: settings['RECOMP_APU_ENV_CACHE']='0'
    if args.lock_audit: settings['PUNISHER_LOCK_AUDIT']='1'
    if args.shader_cache: settings['PUNISHER_SHADER_CACHE']=str(args.shader_cache.resolve())
    if args.shader_cache_verify: settings['PUNISHER_SHADER_CACHE_VERIFY']='1'
    if args.decode_verify: settings['PUNISHER_DECODE_VERIFY']='1'
    if args.guard_reference: settings['PUNISHER_GUARD_CACHE']='0'
    if args.io_epoch_reference: settings['PUNISHER_IO_EPOCH_PRECISE']='0'
    if args.no_packet_pool: settings['PUNISHER_PACKET_POOL']='0'
    if args.submit_thread: settings['PUNISHER_SUBMIT_THREAD']='1'
    if args.cheats: settings['PUNISHER_CHEATS']=args.cheats
    if args.render_scale: settings['PUNISHER_RENDER_SCALE']=str(args.render_scale)
    if args.frame_dump is not None: settings.update(PUNISHER_FRAME_DUMP=str(out/'frame_dump.bmp'),PUNISHER_FRAME_DUMP_AT=str(args.frame_dump),**({'PUNISHER_FRAME_DUMP_TRIGGER':str(out/'measure.trigger')} if args.frame_dump==0 else {}))
    if args.gpu_present or args.d3d_present: settings.update(RECOMP_D3D_PRESENT='1',RECOMP_PRESENT_VSYNC='1',RECOMP_PRESENT_ON_CHANGE='1')
    if args.gpu_present: settings.update(PUNISHER_GPU_PRESENT='1',RECOMP_PRESENT_ADAPTER='performance')
    if args.target_audit: settings['PUNISHER_TARGET_AUDIT']='1'
    if args.widescreen or args.display_aspect: settings['RECOMP_DISPLAY_ASPECT']=args.display_aspect or '16:9'
    if args.swmethod_stats: settings['PUNISHER_SWMETHOD_STATS']='1'
    if args.register_span_audit: settings['PUNISHER_REGISTER_SPAN_AUDIT']='1'
    if args.capture_input_footprint:
        settings.update(PUNISHER_INPUT_TRACE=str(out/'inputs.bin'),PUNISHER_INPUT_TRACE_TRIGGER=str(out/'measure.trigger'))
    if args.gpu_timestamps:
        settings.update(PUNISHER_GPU_TIMESTAMPS=str(out/'gpu_timestamps.csv'),PUNISHER_GPU_TIMESTAMP_TRIGGER=str(out/'measure.trigger'))
    if args.profile: settings.update(PUNISHER_SAMPLE='1',RECOMP_GPU_PROFILE='1',RECOMP_PB_REPORT_MS='5000')
    if args.sample_fast: settings['PUNISHER_SAMPLE_FAST']='1'
    if args.audio_host: settings['RECOMP_AUDIO_HOST']='1'
    if args.hrtf_reference: settings['PUNISHER_HRTF_REFERENCE']='1'
    if args.ack_poll_reference: settings['PUNISHER_ACK_POLL_REFERENCE']='1'
    if args.hrtf_optimized: settings['PUNISHER_HRTF_OPTIMIZED']='1'
    settings['RECOMP_CONTIG_AVOID_IMAGE']=str(args.image_policy)
    if args.gp_dsp: settings['PUNISHER_GP_DSP']='1'
    if args.gp_jit:
        from gp_backend import gp_backend_settings
        settings.update(gp_backend_settings(args.gp_jit))
    if args.unpaused: settings['RECOMP_PAD_SCRIPT']+=',92000:b:500'
    if args.smoke_inputs:
        settings['RECOMP_PAD_SCRIPT']+=',94000:lup:750:35,96000:ldown:500:35,98000:rright:400:20,99000:rt:200,101000:rt:200'
    if args.capture_vertices:
        settings.update(PUNISHER_VERTEX_CAPTURE=str(out/'vertex'),PUNISHER_VERTEX_TRIGGER=str(out/'capture.trigger'))
    if args.capture_geometry:
        settings.update(PUNISHER_GEOMETRY_TRACE=str(out/'geometry.csv'),PUNISHER_GEOMETRY_TRIGGER=str(out/'capture.trigger'),PUNISHER_RESIDENT_PROGRAMS='1')
    if args.renderdoc:
        settings.update(PUNISHER_RENDERDOC_DLL=str(args.renderdoc.resolve(strict=True)),
                        PUNISHER_RENDERDOC_OUTPUT=str(out/'frame'),PUNISHER_RENDERDOC_TRIGGER=str(out/'renderdoc.trigger'))
    if args.resident:settings['PUNISHER_RESIDENT_PROGRAMS']='1'
    if args.resident_fixed:settings['PUNISHER_RESIDENT_FIXED']='1'
    if args.indexed_fixed:settings['PUNISHER_FIXED_STATE_BATCHES']='1'
    if args.fixed_index_epochs:settings['PUNISHER_FIXED_INDEX_EPOCH']='1'
    if args.indexed_programs:settings['PUNISHER_PROGRAM_BATCH']='1'
    if args.pfb_service:settings['PUNISHER_PFB_SERVICE']='1'
    if args.sample_buffered:settings['PUNISHER_CPU_CAPTURE']=str(out/'cpu_capture.json')
    if args.pfb_latency:settings['PUNISHER_PFB_CAPTURE']=str(out/'pfb.csv')
    if args.sample_both:settings['PUNISHER_GAME_CPU_CAPTURE']=str(out/'game_cpu_capture.json')
    if args.disable_identity_tail:settings['PUNISHER_DISABLE_IDENTITY_TAIL']='1'
    if args.packed_inputs:settings.update(PUNISHER_PACKED_INPUTS='1',PUNISHER_RESIDENT_PROGRAMS='1')
    if args.compact_inputs:settings.update(PUNISHER_COMPACT_INPUTS='1',PUNISHER_RESIDENT_PROGRAMS='1')
    if args.geometry_cache:settings.update(PUNISHER_GEOMETRY_CACHE='1',PUNISHER_RESIDENT_PROGRAMS='1')
    if args.resource_batching:settings.update(PUNISHER_BATCH_READBACK="1",PUNISHER_TEXTURE_STAGE_REUSE="1")
    if args.range_copy:settings['PUNISHER_RANGE_COPY']='1'
    if args.deferred_readback:settings['PUNISHER_DEFERRED_READBACK']='1'
    if args.texture_write_tracking:settings.update(PUNISHER_DEFERRED_READBACK='1',PUNISHER_TEXTURE_WRITE_TRACKING='1')
    if args.protection_leases:settings.update(PUNISHER_DEFERRED_READBACK='1',PUNISHER_TEXTURE_WRITE_TRACKING='1',PUNISHER_PROTECTION_LEASES='1')
    env.update(settings)
    scenario='section2_movement_fire_smoke' if args.smoke_inputs else ('section2_unpaused_idle' if args.unpaused else 'section2_paused_fixed_view')
    if args.active_workload:scenario='section2_active_engine_workload'
    if args.sustained_workload:scenario='section2_sustained_engine_workload'
    report=dict(thread_cycles=args.thread_cycles,active_workload=args.active_workload,scenario=scenario,scene_verified=False,profile=bool(args.thread_cycles or args.profile or args.sample_buffered or args.pfb_latency or args.max_measure_ms or args.gpu_timestamps or args.capture_input_footprint),gpu_timestamps=args.gpu_timestamps,pfb_latency=args.pfb_latency,buffered_cpu_capture=args.sample_buffered,audio_host=args.audio_host,gp_dsp=args.gp_dsp or bool(args.gp_jit),
                gp_jit_sha256=digest(args.gp_jit) if args.gp_jit else None,
                renderdoc_capture=bool(args.renderdoc),
                vertex_capture=args.capture_vertices,
                geometry_capture=args.capture_geometry,
                resident=args.resident or args.packed_inputs or args.compact_inputs or args.geometry_cache or args.capture_geometry,packed_inputs=args.packed_inputs,compact_inputs=args.compact_inputs,resident_fixed=args.resident_fixed,
                geometry_cache=args.geometry_cache,
                executable_path=str(exe),build_receipt=receipt,executable_sha256=digest(exe),xbe_sha256=EXPECTED_XBE,fixture=expected,
                git_head=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
                git_diff_sha256=hashlib.sha256(subprocess.check_output(['git','diff','HEAD'],cwd=ROOT)).hexdigest(),
                environment=settings,measurement='completed guest flip intervals; not display scanout or proof of simulation speed')
    source_names=subprocess.check_output(['git','ls-files','--cached','--others','--exclude-standard','--',
                                         'src','scripts','tools','patches','third_party','dependencies.json','CMakeLists.txt'],cwd=ROOT,text=True).splitlines()
    report['source_hashes']={name:digest(ROOT/name) for name in sorted(set(source_names)) if (ROOT/name).is_file()}
    report['register_spans']=args.register_spans
    report['normal_engine']=args.normal_engine
    report['async_semaphore']=args.async_semaphore
    report['async_fence']=args.async_fence
    report['widescreen']=args.widescreen
    report['guest_vsync_off']=args.guest_vsync_off
    report['decode_fast']=args.decode_fast
    report['decode_fast2']=args.decode_fast2
    report['shader_cache']=str(args.shader_cache) if args.shader_cache else None
    report['decode_verify']=args.decode_verify
    report['submit_thread']=args.submit_thread
    report['render_scale']=args.render_scale or 1
    report['gpu_present']=args.gpu_present
    report['d3d_present']=args.d3d_present or args.gpu_present
    report['indexed_fixed']=args.indexed_fixed
    report['fixed_index_epochs']=args.fixed_index_epochs
    report['indexed_programs']=args.indexed_programs
    report['pfb_service']=args.pfb_service
    report['register_span_audit']=args.register_span_audit
    if args.register_span_audit: report['profile']=True
    (out/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
    started=time.monotonic()
    with (out/'run.log').open('w') as log:
        process=subprocess.Popen([str(exe)],cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
        captured=False
        capture_started_ns=None
        measurement_requested=False
        final_input_seen=None
        capture_completed_at=None
        final_step=len(settings['RECOMP_PAD_SCRIPT'].split(','))-1
        input_tail=''
        active_started=None;active_capture_ns=None;active_capture_done=False
        progress=(out/'run.log').open('r',errors='replace')
        try:
            while process.poll() is None and time.monotonic()-started<watchdog_seconds+5:
                elapsed=time.monotonic()-started
                chunk=input_tail+progress.read() if final_input_seen is None or args.active_workload else input_tail
                if final_input_seen is None:
                    match=re.search(r'PAD: t=(\d+) ms step '+str(final_step)+r'\b',chunk)
                    if match:
                        final_input_seen=elapsed
                        report['final_input_event']=dict(step=final_step,script_ms=int(match.group(1)),observed_process_seconds=elapsed)
                if args.active_workload and active_started is None and '[BENCH] measurement started' in chunk:
                    commands=active_workload_commands(workload_repeats)
                    with (out/'input.txt').open('a') as f:f.write('\n'.join(commands)+'\n')
                    active_started=elapsed
                    report['active_input_request']=dict(workload_version=2,stick_percent=40,process_seconds=elapsed,first_step=final_step+1,commands=commands)
                input_tail=chunk[-1024:]
                if active_started is not None and elapsed-active_started>=16*workload_repeats+2 and not active_capture_done:
                    if active_capture_ns is None:
                        active_capture_ns=time.time_ns();(out/'capture.trigger').touch()
                        report['active_verification_capture_requested_seconds']=elapsed
                    fresh=[p for p in out.glob('scene*.bmp') if complete_capture(p,active_capture_ns)]
                    if fresh:
                        (out/'capture.trigger').unlink(missing_ok=True);active_capture_done=True
                        report['active_verification_capture']=max(fresh,key=lambda p:p.stat().st_mtime_ns).name
                if capture_ready(elapsed,args.unpaused,final_input_seen) and not captured:
                    if capture_started_ns is None:
                        capture_started_ns=time.time_ns()
                        (out/'capture.trigger').touch()
                        if args.renderdoc:(out/'renderdoc.trigger').touch()
                    fresh=[p for p in out.glob('scene*.bmp') if complete_capture(p,capture_started_ns)]
                    if fresh:
                        (out/'capture.trigger').unlink(missing_ok=True)
                        captured=True
                        capture_completed_at=elapsed
                        report['measurement_scene_capture']=max(fresh,key=lambda p:p.stat().st_mtime_ns).name
                if captured and elapsed>=max(110 if args.unpaused else 95,capture_completed_at+5) and not measurement_requested:
                    (out/'measure.trigger').touch(exist_ok=True)
                    measurement_requested=True
                time.sleep(.2)
            if process.poll() is None:
                process.kill(); report['timed_out']=True
            report['exit_code']=process.wait()
        finally:
            progress.close()
            if process.poll() is None: process.kill();process.wait()
    report['elapsed_seconds']=time.monotonic()-started
    if report['exit_code']:
        from play_native import preserve_failed_build
        report['failed_build']=preserve_failed_build(exe,report['executable_sha256'],
            receipt.get('pdb_sha256') if receipt else None,out/'failed_build')
    report['fixture_unchanged']=inventory(FIXTURE)==expected
    text=(out/'run.log').read_text(errors='replace')
    summarize_measurement(out, report, text, args.frames, args.min_measure_ms or 0)
    if args.pfb_service:
        from pfb_service import service_report
        try: report["pfb_service_counts"]=service_report(text)
        except ValueError as error:
            report["pfb_service_error"]=str(error);report["measurement_complete"]=False
    if args.register_span_audit:
        report['register_span_audit_complete']=False
        try:
            report['register_span_volume']=register_span_volume(text,args.register_spans)
            report['register_span_audit_complete']=True
        except ValueError as error: report['register_span_audit_error']=str(error)
        report['measurement_complete'] &= report['register_span_audit_complete']
    if args.thread_cycles:
        report['profile']=True
        report['thread_cycles_complete']=False
        try:
            with (out/'frames.csv').open() as stream: cycle_rows=list(csv.DictReader(stream))
            if len(cycle_rows)!=report.get('metrics',{}).get('frames'): raise ValueError('Incomplete cycle frame count')
            for key in ('graphics_thread_cycles','game_thread_cycles'):
                values=[int(row[key]) for row in cycle_rows]
                if any(value<0 for value in values) or sum(values)<=0: raise ValueError('Invalid cycle counters')
            report['thread_cycles_complete']=True
        except (OSError,ValueError,KeyError) as error:
            report['thread_cycles_error']=str(error)
        report['measurement_complete'] &= report['thread_cycles_complete']
    if args.active_workload:
        request=report.get('active_input_request',{})
        report['active_input_delivery_complete']=bool(request) and active_workload_delivery(text,request['first_step'],len(request['commands']))
        report['active_workload_complete']=report['measurement_complete'] and report['active_input_delivery_complete'] and active_capture_done
        report['active_workload_limit']='Ordinary input delivery and one verification capture; includes capture overhead, not quiet A/B or sustained-combat acceptance'
        report['sustained_workload']=args.sustained_workload
        if args.sustained_workload:
            metrics=report.get('metrics',{})
            report['measured_wall_seconds']=metrics.get('mean_ms',0)*metrics.get('frames',0)/1000
            report['active_workload_complete'] &= report['measured_wall_seconds']>=120
    if args.capture_input_footprint:
        report['input_footprint_complete']=False
        try:
            spec=importlib.util.spec_from_file_location('input_footprint_analysis',ROOT/'tools/input_footprint_probe/analyze.py')
            module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
            capture=out/'inputs.bin';analysis=module.analyze(capture.read_bytes())
            report['input_footprint_sha256']=digest(capture)
            report['input_footprint_complete']=analysis['records']>0
            (out/'input_analysis.json').write_text(json.dumps(analysis,indent=2)+'\n')
        except (OSError,ValueError,struct.error) as error:
            report['input_footprint_error']=str(error)
    if args.gpu_timestamps:
        from summarize_gpu_timestamps import summarize as summarize_gpu
        report['gpu_timestamps_complete']=False
        try:
            report['gpu_timing']=summarize_gpu(out/'gpu_timestamps.csv')
            report['gpu_timestamps_complete']=True
            report['gpu_timestamps_sha256']=digest(out/'gpu_timestamps.csv')
        except (OSError,ValueError,KeyError,TypeError) as error:
            report['gpu_timestamps_error']=str(error)
    if args.pfb_latency:
        pfb=out/'pfb.csv'
        report['pfb_complete']=pfb.exists() and 'complete=1' in pfb.open().readline()
        if pfb.exists():report['pfb_sha256']=digest(pfb)
    report['captures']={p.name:digest(p) for p in out.glob('scene*.bmp')}
    report['vertex_records']={p.name:digest(p) for p in out.glob('vertex*.bin')}
    if args.capture_vertices:
        report['vertex_capture_complete']=bool(report['vertex_records']) and all(valid_vertex_record(out/name) for name in report['vertex_records'])
    if args.capture_geometry:
        trace=out/'geometry.csv'
        report['geometry_capture_complete']=trace.exists() and '[GEOMETRY TRACE] rows=4096 complete=1' in text
        if trace.exists():report['geometry_trace_sha256']=digest(trace)
    if args.sample_buffered:
        capture=out/'cpu_capture.json'
        report['cpu_capture_complete']=False
        if capture.exists():
            report['cpu_capture_sha256']=digest(capture)
            try:
                captured=json.loads(capture.read_text(encoding='utf-8'))
                if not isinstance(captured,dict):raise ValueError('CPU capture is not an object')
                report['cpu_capture_complete']=captured.get('version')==1 and bool(captured.get('complete')) and bool(captured.get('samples'))
                report['cpu_capture_samples']=len(captured.get('samples',[]))
                report['cpu_capture_thread']=captured.get('thread_id')
            except (ValueError,TypeError) as error:
                report['cpu_capture_complete']=False
                report['cpu_capture_error']=str(error)
    if args.sample_both:
        game_capture=out/'game_cpu_capture.json'
        report['game_cpu_capture_complete']=False
        if game_capture.exists():
            report['game_cpu_capture_sha256']=digest(game_capture)
            try:
                captured=json.loads(game_capture.read_text(encoding='utf-8'))
                if not isinstance(captured,dict):raise ValueError('Game CPU capture is not an object')
                thread=captured.get('thread_id')
                report['game_cpu_capture_complete']=(captured.get('version')==1 and bool(captured.get('complete'))
                    and bool(captured.get('samples')) and type(thread) is int and thread>0
                    and thread!=report.get('cpu_capture_thread'))
            except (ValueError,TypeError) as error:
                report['game_cpu_capture_error']=str(error)
        report['cpu_capture_complete']=report.get('cpu_capture_complete',False) and report['game_cpu_capture_complete']
    if args.renderdoc:
        report['renderdoc_captures']={p.name:digest(p) for p in out.glob('frame*.rdc')}
        report['renderdoc_dll_sha256']=digest(args.renderdoc.resolve(strict=True))
        report['renderdoc_capture_complete']=(len(report['renderdoc_captures'])==1 and '[RENDERDOC] complete=1 captures=1' in text)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:report[k] for k in ('exit_code','elapsed_seconds','measurement_complete','scene_verified','fixture_unchanged','fault_lines')},indent=2))
    if 'metrics' in report: print(json.dumps(report['metrics'],indent=2))
    print(out/'report.json')
    return 0 if report.get('active_workload_complete',True) and report.get('input_footprint_complete',True) and report.get('gpu_timestamps_complete',True) and report.get('pfb_complete',True) and report['measurement_complete'] and report.get('vertex_capture_complete',True) and report.get('geometry_capture_complete',True) and report.get('renderdoc_capture_complete',True) and report.get('cpu_capture_complete',True) else 1

if __name__=='__main__':
    raise SystemExit(main())

"""Capture one bounded native audio initialization without navigating or playing."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import time
import wave
from array import array
import sys

from play_native import ROOT, EXPECTED_XBE, digest, play_environment
from gp_backend import gp_backend_settings


def records(folder):
    result = []
    for path in sorted(folder.glob('*_record.bin')):
        data = path.read_bytes()
        if len(data) != 52:
            continue
        words = struct.unpack('<13I', data)
        if words[:2] != (0x50414341, 1) or words[6] > 6:
            raise ValueError('Invalid capture record: ' + str(path))
        result.append(dict(id=path.name[:3], kind=words[2], thread=words[3],
                           guest_stack=words[4], result=words[5], args=list(words[7:7+words[6]])))
    return result


def complete_listener(folder, events):
    if not any(e['kind'] == 1 and e['result'] < 0x80000000 for e in events):
        return False
    for event in events:
        if event['kind'] != 3 or event['result'] >= 0x80000000:
            continue
        prefix = event['id'] + '_'
        desc = folder/(prefix+'descriptor.bin')
        listener = folder/(prefix+'listener.bin')
        if not desc.exists() or not listener.exists() or listener.stat().st_size != 48:
            continue
        data = desc.read_bytes()
        if len(data) < 8:
            continue
        count = struct.unpack_from('<I', data)[0]
        if count == 0 or count > 64 or len(data) != 8 + count * 32:
            continue
        # The converted reverb block is observed at the actual transfer entry.
        transfers = [e for e in events if e['kind'] == 4 and len(e['args']) == 5
                     and e['args'][1] == 0x118 and e['args'][3] == 0x108]
        if any((folder/(e['id']+'_transfer.bin')).exists() and
               (folder/(e['id']+'_transfer.bin')).stat().st_size == 0x108 for e in transfers):
            return True
    return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    parser.add_argument('--seconds', type=int, default=45)
    parser.add_argument('--gp-dsp', action='store_true', help='Opt in to actual GP execution for this capture')
    parser.add_argument('--gp-jit', type=Path, help='Use a verified locally built GP JIT DLL')
    parser.add_argument('--output-seconds', type=int, default=0, help='Also record 5-60 seconds of host PCM and device accounting')
    parser.add_argument('--gp-trace', action='store_true', help='Record the first 3000 active GP frames for offline bus replay')
    parser.add_argument('--voice-source', action='store_true', help='Record pre-filter voice samples during this bounded capture')
    image_policy = parser.add_mutually_exclusive_group()
    image_policy.add_argument('--image-policy', type=int, choices=(0,1,2), default=2,
                              help='Contiguous image exclusion: 0 overlap control, 1 preference, 2 strict')
    image_policy.add_argument('--avoid-image', dest='image_policy', action='store_const', const=1,
                              help='Compatibility alias for --image-policy 1')
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+', args.name) or not 10 <= args.seconds <= 120:
        raise ValueError('Use a simple name and a 10-120 second limit')
    if args.output_seconds and not 5 <= args.output_seconds <= min(60,args.seconds-10):
        raise ValueError('Audio output needs a 5-60 second cap and at least 10 seconds of startup allowance')
    if args.gp_trace and (not (args.gp_dsp or args.gp_jit) or args.output_seconds<5):
        raise ValueError('GP tracing requires actual GP and at least five output seconds')
    if args.voice_source and args.output_seconds<5:raise ValueError('Voice capture needs at least five output seconds')
    if digest(ROOT/'private/extracted/default.xbe') != EXPECTED_XBE:
        raise ValueError('Unexpected XBE')
    exe = ROOT/'build/native/RelWithDebInfo/punisher_probe.exe'
    receipt = json.loads(exe.with_suffix('.exe.build.json').read_text())
    identity = digest(exe)
    if receipt.get('sha256') != identity:
        raise ValueError('Build receipt does not match executable')
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    capture = out/'capture'
    capture.mkdir()
    saves = out/'saves'
    saves.mkdir()
    env = play_environment(os.environ, saves, 1)
    env.update(PUNISHER_AUDIO_CAPTURE=str(capture), PUNISHER_CRASH_DUMP=str(out/'crash.dmp'))
    env['RECOMP_CONTIG_AVOID_IMAGE'] = str(args.image_policy)
    if args.gp_dsp:
        env['PUNISHER_GP_DSP'] = '1'
    if args.gp_jit:
        env.update(gp_backend_settings(args.gp_jit))
    if args.output_seconds:
        env.update(RECOMP_AUDIO_HOST='1',RECOMP_AUDIO_WAV=str(out/'output.wav'),
                   RECOMP_AUDIO_WAV_SECS=str(args.output_seconds))
    if args.gp_trace:env['PUNISHER_GP_TRACE']=str(out/'gp_trace.bin')
    if args.voice_source:env.update(RECOMP_APU_TRACE='1',RECOMP_APU_VOICE_DUMP='all',RECOMP_APU_VOICE_DUMP_FILE=str(out/'voice'))
    start = time.monotonic()
    reason = 'process_exit'
    with (out/'native.log').open('w') as log:
        process = subprocess.Popen([str(exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            while process.poll() is None:
                events = records(capture)
                output_complete=not args.output_seconds or '[AUDIO-WAV] closed:' in (out/'native.log').read_text(errors='replace')
                if complete_listener(capture, events) and output_complete:
                    reason = 'capture_complete'
                    break
                if time.monotonic() - start >= args.seconds:
                    reason = 'capture_deadline'
                    break
                time.sleep(0.2)
        finally:
            stopped_by_harness = process.poll() is None
            if stopped_by_harness:
                process.kill()
            exit_code = process.wait(timeout=10)
    events = records(capture)
    report = dict(executable_sha256=identity, gp_dsp=args.gp_dsp or bool(args.gp_jit),
                  image_policy=args.image_policy,
                  settings={k:v for k,v in env.items() if k.startswith(('RECOMP_', 'PUNISHER_'))},
                  gp_jit_sha256=digest(args.gp_jit) if args.gp_jit else None,
                  reason=reason, stopped_by_harness=stopped_by_harness,
                  exit_code=exit_code, elapsed_seconds=time.monotonic()-start, events=events,
                  complete_listener=complete_listener(capture, events),
                  files={p.name:digest(p) for p in sorted(capture.glob('*.bin'))})
    if args.gp_trace:
        path=out/'gp_trace.bin'
        report['gp_trace']=dict(sha256=digest(path),bytes=path.stat().st_size)if path.exists()else None
    if args.voice_source:report['voice_files']={p.name:dict(sha256=digest(p),bytes=p.stat().st_size)for p in out.glob('voice.*.raw')}
    if args.output_seconds:
        path=out/'output.wav';log=(out/'native.log').read_text(errors='replace')
        report['host_audio_lines']=[line for line in log.splitlines()if line.startswith(('[AUDIO-HOST]','[XA2]','[AUDIO-WAV]'))]
        if path.exists():
            with wave.open(str(path),'rb')as wav:
                pcm=array('h');pcm.frombytes(wav.readframes(wav.getnframes()))
                if sys.byteorder!='little':pcm.byteswap()
                report['audio_output']=dict(sha256=digest(path),sample_frames=wav.getnframes(),
                    channels=wav.getnchannels(),rate=wav.getframerate(),sample_width=wav.getsampwidth(),
                    nonzero_samples=sum(v!=0 for v in pcm),peak=max(map(abs,pcm),default=0),
                    rail_samples=sum(v in (-32768,32767)for v in pcm),
                    complete='[AUDIO-WAV] closed:'in log,speaker_fidelity_verified=False)
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({k:report[k] for k in ('reason','elapsed_seconds','complete_listener','stopped_by_harness','exit_code')}, indent=2))
    print('Captured events:', len(events))
    return 0 if reason == 'capture_complete' and report['complete_listener'] else 1


if __name__ == '__main__':
    raise SystemExit(main())

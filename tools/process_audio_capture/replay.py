"""Replay one saved native output through the actual host backend and capture it."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import time
import wave


def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()


def ready(process,path):
    deadline=time.monotonic()+12
    while not path.read_text().startswith('READY '):
        if process.poll() is not None: raise RuntimeError(f'Child failed: {process.returncode}')
        if time.monotonic()>deadline: raise TimeoutError('Child READY deadline')
        time.sleep(.05)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path); ap.add_argument('output',type=Path)
    ap.add_argument('--recorder',type=Path,default=Path('build/process_audio_capture/Release/process_audio_capture.exe'))
    ap.add_argument('--player',type=Path,default=Path('build/process_audio_capture/Release/replay_native_output.exe'))
    args=ap.parse_args(); args.output.mkdir(parents=True,exist_ok=False)
    with wave.open(str(args.input),'rb') as wav:
        if (wav.getnchannels(),wav.getsampwidth(),wav.getframerate())!=(2,2,48000): raise ValueError('Unexpected WAV format')
        frames=wav.getnframes(); pcm=wav.readframes(frames)
    if not 0<frames<=30*48000: raise ValueError('Use 0-30 seconds of retained audio')
    source=args.output/'input.raw'; source.write_bytes(pcm)
    children=[]; report=dict(input=str(args.input),input_sha256=sha(args.input),input_frames=frames,
        player_sha256=sha(args.player),recorder_sha256=sha(args.recorder),complete=False)
    try:
        with (args.output/'player.log').open('wb') as pl,(args.output/'player_error.log').open('wb') as pe,\
             (args.output/'recorder.log').open('wb') as rl,(args.output/'recorder_error.log').open('wb') as re:
            player=subprocess.Popen([str(args.player.resolve()),str(source.resolve())],stdin=subprocess.PIPE,stdout=pl,stderr=pe,creationflags=subprocess.CREATE_NO_WINDOW)
            children.append(player); ready(player,args.output/'player.log')
            recorder=subprocess.Popen([str(args.recorder.resolve()),str(player.pid),str(math.ceil(frames/48000)+3),str((args.output/'output.wav').resolve())],stdout=rl,stderr=re,creationflags=subprocess.CREATE_NO_WINDOW)
            children.append(recorder); ready(recorder,args.output/'recorder.log')
            player.stdin.write(b'\n'); player.stdin.flush()
            report['player_exit']=player.wait(timeout=35)
            report['recorder_exit']=recorder.wait(timeout=10)
        report['player']=json.loads((args.output/'player.log').read_text().strip().splitlines()[-1])
        report['recorder']=json.loads((args.output/'recorder.log').read_text().strip().splitlines()[-1])
        report['output_sha256']=sha(args.output/'output.wav')
        report['complete']=not report['player_exit'] and not report['recorder_exit'] and report['player']['complete']
    except Exception as error: report['error']=repr(error)
    finally:
        for child in children:
            if child.poll() is None: child.kill(); child.wait(timeout=10)
        (args.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2)); return 0 if report['complete'] else 1


if __name__=='__main__': raise SystemExit(main())

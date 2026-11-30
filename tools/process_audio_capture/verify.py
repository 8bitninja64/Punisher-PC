"""Hardware integration check: target tone passes, unrelated tone is excluded.

Plays two quiet three-second synthetic tones through the normal output device.
Only the target Python child is recorded; evidence stays in the requested folder.
"""
import argparse
import array
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import wave


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('recorder',type=Path)
    ap.add_argument('output',type=Path)
    args=ap.parse_args()
    args.output.mkdir(exist_ok=False,parents=True)
    children=[]
    child="import sys,winsound; sys.stdin.readline(); winsound.PlaySound(sys.argv[1],winsound.SND_FILENAME)"
    try:
        for frequency in (997,1511):
            path=args.output/f'tone_{frequency}.wav'
            pcm=array.array('h',(int(1024*math.sin(2*math.pi*frequency*n/48000)) for n in range(144000)))
            with wave.open(str(path),'wb') as wav:
                wav.setparams((1,2,48000,0,'NONE','not compressed')); wav.writeframes(pcm.tobytes())
            children.append(subprocess.Popen([sys.executable,'-c',child,str(path.resolve())],stdin=subprocess.PIPE,
                                            creationflags=subprocess.CREATE_NO_WINDOW))
        with (args.output/'stderr.log').open('w') as stderr:
            recorder=subprocess.Popen([str(args.recorder.resolve()),str(children[0].pid),'5',str((args.output/'captured.wav').resolve())],
                                      stdout=subprocess.PIPE,stderr=stderr,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                ready=recorder.stdout.readline()
                if not ready.startswith('READY '): raise RuntimeError('Recorder failed before READY')
                for child_process in children: child_process.stdin.write(b'\n'); child_process.stdin.flush()
                rest,_=recorder.communicate(timeout=15)
                (args.output/'stdout.log').write_text(ready+rest)
                if recorder.returncode: raise RuntimeError(f'Recorder exit {recorder.returncode}')
            finally:
                if recorder.poll() is None: recorder.kill(); recorder.wait()
        for child_process in children:
            if child_process.wait(timeout=5): raise RuntimeError('Tone child failed')
        with wave.open(str(args.output/'captured.wav'),'rb') as wav:
            assert (wav.getnchannels(),wav.getsampwidth(),wav.getframerate())==(2,2,48000)
            data=array.array('h',wav.readframes(wav.getnframes()))
        # Fixed middle second avoids stream start/stop. Integer frequencies are
        # orthogonal over this interval, independent of stream start phase.
        samples=data[48000*2:96000*2:2]
        amplitude={}
        for frequency in (997,1511):
            real=sum(v*math.cos(2*math.pi*frequency*n/48000) for n,v in enumerate(samples))
            imag=sum(v*math.sin(2*math.pi*frequency*n/48000) for n,v in enumerate(samples))
            amplitude[frequency]=2*math.hypot(real,imag)/len(samples)
        packet=json.loads(rest.strip().splitlines()[-1])
        accepted=(len(data)>48000*4*2 and amplitude[997]>50 and amplitude[1511]<amplitude[997]*0.01
                  and not packet['timestamp_errors'] and packet['discontinuities']<=1)
        report=dict(accepted=accepted,target_amplitude=amplitude[997],unrelated_amplitude=amplitude[1511],
                    capture=packet,recorder_sha256=hashlib.sha256(args.recorder.read_bytes()).hexdigest())
        (args.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2)); return 0 if accepted else 1
    finally:
        for child_process in children:
            if child_process.poll() is None: child_process.kill(); child_process.wait()


if __name__=='__main__': raise SystemExit(main())

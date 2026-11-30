"""Bounded original-title output capture through Windows process loopback.

Uses the user's verified xemu and private firmware/HDD reference. No controller
input, guest writes or patches; disk snapshot and a copied EEPROM/config only.
The process-specific recorder is qualified separately with synthetic tones.
Windows processing/gain means this is not a bit-exact internal DSP capture.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import time
import tomllib
import wave

ROOT=Path(__file__).resolve().parents[1]


def digest(path):
    with path.open('rb') as stream: return hashlib.file_digest(stream,'sha256').hexdigest()


class QMP:
    def __init__(self, connection):
        self.stream=connection.makefile('rwb')
        if 'QMP' not in json.loads(self.stream.readline()): raise ValueError('Missing QMP greeting')
        self.command('qmp_capabilities')

    def command(self, name, arguments=None):
        request=dict(execute=name)
        if arguments is not None: request['arguments']=arguments
        self.stream.write((json.dumps(request)+'\n').encode()); self.stream.flush()
        while True:
            response=json.loads(self.stream.readline())
            if 'error' in response: raise RuntimeError(str(response))
            if 'return' in response: return response['return']


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xemu',type=Path,required=True)
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--recorder',type=Path,default=ROOT/'build/process_audio_capture/Release/process_audio_capture.exe')
    parser.add_argument('--verification',type=Path,required=True,help='Passing recorder synthetic report.json')
    parser.add_argument('--name',required=True)
    parser.add_argument('--seconds',type=int,default=55)
    args=parser.parse_args()
    if not re.fullmatch('[A-Za-z0-9_]+',args.name) or not 10<=args.seconds<=75:
        raise ValueError('Use a simple evidence name and a 10-75 second bound')
    reference=args.reference.resolve(strict=True)
    if not reference.is_relative_to(ROOT/'private'): raise ValueError('Use the private reference')
    executable=args.xemu.resolve(strict=True)
    recorder=args.recorder.resolve(strict=True)
    verification=json.loads(args.verification.read_text())
    if not verification.get('accepted') or verification.get('recorder_sha256')!=digest(recorder):
        raise ValueError('Recorder has no matching passing synthetic verification')
    if digest(executable)!='2965080a70f9d1a96791f8acbb062f104af92a117c6a8ce9549539a293ce86c6':
        raise ValueError('Unverified xemu executable')
    config=(reference/'xemu.toml').read_text(encoding='utf-8')
    paths={k:Path(v) for k,v in tomllib.loads(config)['sys']['files'].items()}
    if any(not p.resolve().is_relative_to(ROOT/'private') for p in paths.values()):
        raise ValueError('Firmware and disk must use the isolated private copies')
    before={k:digest(p) for k,p in paths.items()}
    disc=reference/'punisher.xiso.iso'
    disc_hash=digest(disc)
    if disc_hash!='7955310c6987b2745d1b7e9fb45f730357247b8fee0d88251997f92a1c1ce792':
        raise ValueError('Reference title disc hash differs')
    out=ROOT/'private/test_evidence'/args.name; out.mkdir(exist_ok=False)
    shutil.copy2(paths['eeprom_path'],out/'eeprom.bin')
    config=config.replace(str(paths['eeprom_path']),str(out/'eeprom.bin'))
    if '[audio]' in config: raise ValueError('Review existing audio overrides first')
    config+='\n[audio]\nvolume_limit = 1.0\n'
    (out/'xemu.toml').write_text(config,encoding='utf-8')
    output=out/'output.wav'
    env={k:v for k,v in os.environ.items() if not k.startswith('SDL_')}
    port=12342
    with socket.socket() as test: test.bind(('127.0.0.1',port))
    command=[str(executable),'-config_path',str(out/'xemu.toml'),'-dvd_path',str(disc),
             '-snapshot','-S','-qmp',f'tcp:127.0.0.1:{port},server=on,wait=off']
    report=dict(command=command,executable_sha256=digest(executable),disc_sha256=disc_hash,
                recorder_sha256=digest(recorder),recorder_verification=verification,
                reference_file_hashes=before,seconds=args.seconds,complete=False,guest_memory_written=False,
                capture_kind='Windows target-process output; includes host processing')
    started=time.monotonic()
    try:
        with (out/'stdout.log').open('wb') as stdout,(out/'stderr.log').open('wb') as stderr,\
             (out/'recorder.log').open('wb') as audio_log,(out/'recorder_error.log').open('wb') as audio_error:
            process=subprocess.Popen(command,cwd=out,env=env,stdout=stdout,stderr=stderr,
                                     creationflags=subprocess.CREATE_NO_WINDOW)
            report['pid']=process.pid
            capture=None
            (out/'launch.json').write_text(json.dumps(report,indent=2)+'\n')
            try:
                connection=None
                while time.monotonic()-started<20:
                    if process.poll() is not None: raise RuntimeError(f'xemu exited {process.returncode}')
                    try: connection=socket.create_connection(('127.0.0.1',port),timeout=2); break
                    except OSError: time.sleep(.2)
                if connection is None: raise TimeoutError('QMP startup deadline')
                with connection:
                    connection.settimeout(10); qmp=QMP(connection)
                    report['reset_status']=qmp.command('query-status')
                    capture=subprocess.Popen([str(recorder),str(process.pid),str(args.seconds+2),str(output)],
                        stdout=audio_log,stderr=audio_error,creationflags=subprocess.CREATE_NO_WINDOW)
                    deadline=time.monotonic()+12
                    while not (out/'recorder.log').read_text().startswith('READY '):
                        if capture.poll() is not None: raise RuntimeError(f'Recorder exited {capture.returncode}')
                        if time.monotonic()>deadline: raise TimeoutError('Recorder ready deadline')
                        time.sleep(.1)
                    qmp.command('cont'); running=time.monotonic()
                    while process.poll() is None and time.monotonic()-running<args.seconds: time.sleep(.2)
                    if process.poll() is not None: raise RuntimeError(f'xemu exited {process.returncode}')
                    qmp.command('stop')
                    report['end_status']=qmp.command('query-status')
                    report['recorder_exit']=capture.wait(timeout=10)
                    qmp.command('quit'); report['exit_code']=process.wait(timeout=10)
                    qmp.stream.close()
            finally:
                if capture is not None and capture.poll() is None: capture.kill(); capture.wait(timeout=10)
                if process.poll() is None: process.kill(); process.wait(timeout=10)
        report['packets']=json.loads((out/'recorder.log').read_text().strip().splitlines()[-1])
        with wave.open(str(output),'rb') as wav:
            report.update(channels=wav.getnchannels(),rate=wav.getframerate(),sample_width=wav.getsampwidth(),
                          sample_frames=wav.getnframes(),output_sha256=digest(output))
            if (wav.getnchannels(),wav.getframerate(),wav.getsampwidth())!=(2,48000,2):
                raise ValueError('Unexpected recorder format')
        report['complete']=(report['exit_code']==0 and report['recorder_exit']==0
                            and report['sample_frames']>=args.seconds*48000
                            and report['sample_frames']==report['packets']['frames'])
    except Exception as error:
        report['error']=repr(error)
    finally:
        report['reference_files_unchanged']=before=={k:digest(p) for k,p in paths.items()}
        report['complete']=report['complete'] and report['reference_files_unchanged']
        report['elapsed_seconds']=time.monotonic()-started
        (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('command','environment','reference_file_hashes')},indent=2))
    return 0 if report['complete'] else 1


if __name__=='__main__': raise SystemExit(main())

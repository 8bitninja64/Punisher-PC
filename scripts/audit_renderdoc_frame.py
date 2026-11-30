"""Bounded read-only pipeline audit of a captured frame; no game launch."""
import argparse,hashlib,json,os,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def digest(path):
 with Path(path).open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--qrenderdoc',type=Path,required=True);ap.add_argument('--capture',type=Path,required=True);ap.add_argument('--replay',type=Path,required=True);ap.add_argument('--name',required=True);args=ap.parse_args()
 if not re.fullmatch('[a-zA-Z0-9_]+',args.name):raise ValueError('Invalid name')
 capture=args.capture.resolve(strict=True)
 if not capture.is_relative_to(ROOT/'private'):raise ValueError('Capture must remain private')
 replay=json.loads(args.replay.read_text())
 if replay['capture_sha256']!=digest(capture):raise ValueError('Replay/capture identity mismatch')
 events=sorted(set(replay['binding_detail_events']))
 if not events or len(events)>12:raise ValueError('Expected 1-12 selected draw events')
 folder=ROOT/'private/test_evidence'/args.name;folder.mkdir(exist_ok=False)
 config=folder/'config.json';output=folder/'audit.json';script=ROOT/'tools/renderdoc_visual_audit.py'
 config.write_text(json.dumps(dict(capture=str(capture),output=str(output),events=events)))
 startup=subprocess.STARTUPINFO();startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
 with (folder/'audit.log').open('w') as log:
  run=subprocess.run([str(args.qrenderdoc.resolve(strict=True)),'--python',str(script)],env={**os.environ,'PUNISHER_REPLAY_CONFIG':str(config)},stdout=log,stderr=subprocess.STDOUT,startupinfo=startup,creationflags=subprocess.CREATE_NO_WINDOW,timeout=60)
 report=json.loads(output.read_text())
 if run.returncode or not report.get('complete'):raise RuntimeError(report.get('error','Incomplete audit'))
 report.update(capture_sha256=digest(capture),script_sha256=digest(script),qrenderdoc_sha256=digest(args.qrenderdoc),scope='Selected draw pipeline state only; no visual equivalence or host timing claim.')
 output.write_text(json.dumps(report,indent=2)+'\n');print(output)
if __name__=='__main__':main()

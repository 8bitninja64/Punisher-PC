"""Read captured CPU Map metadata from an existing private RenderDoc frame."""
import argparse,hashlib,json,os,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def digest(path):
 with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--qrenderdoc',type=Path,required=True);ap.add_argument('--capture',type=Path,required=True);ap.add_argument('--name',required=True);args=ap.parse_args()
 if not re.fullmatch('[a-zA-Z0-9_]+',args.name):raise ValueError('Invalid evidence name')
 capture=args.capture.resolve(strict=True)
 if not capture.is_relative_to(ROOT/'private'):raise ValueError('Capture must remain private')
 folder=ROOT/'private/test_evidence'/args.name;folder.mkdir(exist_ok=False)
 config=folder/'config.json';out=folder/'audit.json';script=ROOT/'tools/renderdoc_upload_audit.py';exe=args.qrenderdoc.resolve(strict=True)
 config.write_text(json.dumps({'capture':str(capture),'output':str(out)}))
 startup=subprocess.STARTUPINFO();startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
 with (folder/'audit.log').open('w') as log:
  run=subprocess.run([str(exe),'--python',str(script)],env={**os.environ,'PUNISHER_REPLAY_CONFIG':str(config)},stdout=log,stderr=subprocess.STDOUT,startupinfo=startup,creationflags=subprocess.CREATE_NO_WINDOW,timeout=30)
 result=json.loads(out.read_text())
 if run.returncode or not result.get('complete'):raise RuntimeError(result.get('error','Incomplete audit'))
 result.update(capture_sha256=digest(capture),script_sha256=digest(script),qrenderdoc_sha256=digest(exe))
 out.write_text(json.dumps(result,indent=2)+'\n');print(out)
if __name__=='__main__':main()

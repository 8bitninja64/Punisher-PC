"""Build explicit generated diagnostic, restoring normal sources/binaries finally."""
from pathlib import Path
import hashlib,json,os,shutil,subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();manifest=json.loads((out/'manifest.json').read_text())
manifest['sources']={k.replace('\\','/'):v for k,v in manifest['sources'].items()}
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
assert out.is_relative_to(root/'private/test_evidence')
normal=root/'build/native/RelWithDebInfo';backup=Path(manifest.get('normal_backup',str(out/'normal'))).resolve()
assert backup.is_relative_to(root/'private/test_evidence')
backup.mkdir(exist_ok=True)
names=['punisher_probe.exe','punisher_probe.pdb','punisher_probe.exe.build.json']
for name in names:
 if (backup/name).exists():assert sha(normal/name)==sha(backup/name)
 else:shutil.copy2(normal/name,backup/name)
assert sha(normal/names[0])==manifest['normal_sha256']
sources=[(root/'src/renderer/d3d11_renderer.cpp','renderer'),(root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c','executor')]
scanner=root/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c'
if scanner.relative_to(root).as_posix() in manifest['sources']:sources.append((scanner,'scanner'))
backend_header=root/'external/xboxrecomp/src/kernel/nv2a_backend.h'
if backend_header.relative_to(root).as_posix() in manifest['sources']:sources.append((backend_header,'backend_header'))
presenter=root/'external/xboxrecomp/src/video/fb_present.c'
if presenter.relative_to(root).as_posix() in manifest['sources']:sources.append((presenter,'presenter'))
bridge=root/'external/xboxrecomp/src/kernel/kernel_bridge.c'
if bridge.relative_to(root).as_posix() in manifest['sources']:sources.append((bridge,'bridge'))
for p,name in sources:assert sha(p)==manifest['sources'][p.relative_to(root).as_posix()]==sha(out/(name+'.original'))
try:
 for p,name in sources:shutil.copyfile(out/(name+'.candidate'),p)
 with (out/'build.log').open('w') as log:
  subprocess.run(['cmake','--build','build/native','--config','RelWithDebInfo','--target','punisher_probe','--parallel','1'],cwd=root,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
 with (out/'receipt.log').open('w') as log:
  subprocess.run([sys.executable,'scripts/record_native_build.py','--build-log',str(out/'build.log'),'--runtime-change',manifest['scope']],cwd=root,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
 receipt=json.loads((normal/names[2]).read_text());receipt['diagnostic_source_sha256']=manifest['diagnostic_source_sha256'];receipt[manifest.get('experiment','input_observation')]=True
 receipt['experiment_source_sha256']={p.relative_to(root).as_posix():sha(out/(name+'.candidate')) for p,name in sources}
 (normal/names[2]).write_text(json.dumps(receipt,indent=2))
 candidate=out/'native';candidate.mkdir(exist_ok=False)
 for name in names:shutil.copy2(normal/name,candidate/name)
 print('candidate',sha(candidate/names[0]),flush=True)
finally:
 for p,name in sources:shutil.copyfile(out/(name+'.original'),p);os.utime(p,None);assert sha(p)==manifest['sources'][p.relative_to(root).as_posix()]
 for name in names:shutil.copy2(backup/name,normal/name);assert sha(backup/name)==sha(normal/name)
 (out/'restored.json').write_text(json.dumps({'sources':manifest['sources'],'native':{n:sha(normal/n) for n in names}},indent=2))
 print('normal sources and executable restored',flush=True)

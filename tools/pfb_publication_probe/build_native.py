"""Restoring builder for the PFB candidate. No generated title edits."""
from pathlib import Path
import hashlib,json,os,shutil,subprocess,sys
r=Path(__file__).resolve().parents[2];o=Path(sys.argv[1]).resolve();assert o.is_relative_to(r/'private/test_evidence')
m=json.loads((o/'manifest.json').read_text());assert m['experiment']=='pfb_service'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
normal=r/'build/native/RelWithDebInfo';backup=Path(m['normal_backup']);assert backup.is_relative_to(r/'private/test_evidence')
names=['punisher_probe.exe','punisher_probe.pdb','punisher_probe.exe.build.json']
for n in names:assert sha(normal/n)==sha(backup/n)
assert sha(normal/names[0])==m['normal_sha256']
for name,path in m['files'].items():assert sha(r/path)==m['sources'][path]==sha(o/(name+'.original'))
for path,h in m['diagnostic_source_sha256'].items():assert sha(r/path)==h
try:
    for name,path in m['files'].items():shutil.copyfile(o/(name+'.candidate'),r/path)
    with (o/'build.log').open('w') as log:
        subprocess.run(['cmake','--build','build/native','--config','RelWithDebInfo','--target','punisher_probe','--parallel','1'],cwd=r,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
    with (o/'receipt.log').open('w') as log:
        subprocess.run([sys.executable,'scripts/record_native_build.py','--build-log',str(o/'build.log'),'--runtime-change',m['scope']],cwd=r,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
    receipt=json.loads((normal/names[2]).read_text());receipt['pfb_service']=True
    receipt['diagnostic_source_sha256']=m['diagnostic_source_sha256'];receipt['experiment_source_sha256']={path:sha(o/(name+'.candidate')) for name,path in m['files'].items()}
    (normal/names[2]).write_text(json.dumps(receipt,indent=2))
    candidate=o/'native';candidate.mkdir(exist_ok=False)
    for n in names:shutil.copy2(normal/n,candidate/n)
    print('candidate',sha(candidate/names[0]),flush=True)
finally:
    for name,path in m['files'].items():
        shutil.copyfile(o/(name+'.original'),r/path);os.utime(r/path,None);assert sha(r/path)==m['sources'][path]
    for n in names:shutil.copy2(backup/n,normal/n);assert sha(normal/n)==sha(backup/n)
    (o/'restored.json').write_text(json.dumps({'sources':m['sources'],'native':{n:sha(normal/n) for n in names}},indent=2))
    print('normal sources/exe/PDB/receipt restored',flush=True)

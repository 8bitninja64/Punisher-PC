"""Offline, bounded CPU/GPU vertex comparison with hashed provenance; no game launch."""
import argparse
import csv
import json
import os
from pathlib import Path
import subprocess
from benchmark_checkpoint import ROOT, digest, valid_vertex_record


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--corpus',default='vertex_corpus_01',help='Existing private/test_evidence directory name')
    parser.add_argument('--name',required=True,help='New private/test_evidence output directory name')
    parser.add_argument('--warp',action='store_true')
    parser.add_argument('--batch',action='store_true')
    parser.add_argument('--packed',action='store_true',help='Pack only program-read attributes before GPU upload')
    parser.add_argument('--fields',action='store_true',help='Use the independent field-decoding CPU reference')
    args=parser.parse_args()
    if any(not name.replace('_','').isalnum() for name in (args.name,args.corpus)):
        raise ValueError('Invalid evidence directory name')
    evidence=ROOT/'private/test_evidence'
    corpus=evidence/args.corpus
    records=sorted(corpus.glob('vertex*.bin'))
    if not records or len(records)>256 or not all(valid_vertex_record(p) for p in records):
        raise ValueError('Empty, oversized or invalid corpus')
    out=evidence/args.name
    if out.exists(): raise ValueError('Refusing to overwrite existing evidence')
    exe=ROOT/'build/xbe_shader_probe/Release/vertex_compare.exe'
    before={p.name:digest(p) for p in records}
    command=[str(exe),str(corpus),str(out)]
    if args.warp:command.append('--warp')
    if args.batch:command.append('--batch')
    if args.packed:command.append('--packed')
    env={k:v for k,v in os.environ.items() if not k.startswith(('RECOMP_','PUNISHER_'))}
    if args.fields:env['RECOMP_VSH_DECODED']='0'
    result=subprocess.run(command,cwd=ROOT,env=env,capture_output=True,text=True,timeout=120)
    out.mkdir(exist_ok=True)
    (out/'run.log').write_text(result.stdout+result.stderr)
    rows=[]
    if (out/'comparison.csv').exists():
        with (out/'comparison.csv').open() as f:rows=list(csv.DictReader(f))
    unchanged=before=={p.name:digest(p) for p in records}
    passed=(result.returncode==0 and unchanged and len(rows)==len(records)
            and all(r['cpu_exact']=='1' and r['mismatched_components']=='0' for r in rows))
    sources=['tools/xbe_shader_probe/compare.cpp','tools/xbe_shader_probe/CMakeLists.txt',
             'src/renderer/resident_program.h',
             'patches/xboxrecomp/zzzzzzzzzzzzz-vertex-corpus.patch']
    report=dict(passed=passed,return_code=result.returncode,corpus_unchanged=unchanged,
                corpus=args.corpus,records=before,options=vars(args),executable_sha256=digest(exe),
                source_hashes={s:digest(ROOT/s) for s in sources},
                git_head=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
                shader_sdk_commit=subprocess.check_output(['git','-C',str(ROOT/'external/XboxXBERecomp'),'rev-parse','HEAD'],text=True).strip(),
                shader_sdk_source_sha256=digest(ROOT/'external/XboxXBERecomp/runtime/gpu/shaders.cpp'),
                tolerance=dict(absolute=1e-4,relative=2e-5),
                scope='Raw programmable vertex outputs only; not fixed-function, complete draw/frame replay or game performance')
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(result.stdout.strip())
    if result.stderr:print(result.stderr.strip())
    print(out/'report.json')
    return 0 if passed else 1


if __name__=='__main__':raise SystemExit(main())

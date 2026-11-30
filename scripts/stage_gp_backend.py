"""Stage an already-built, receipt-verified GP DLL for local interactive play."""
import argparse
import shutil
from pathlib import Path
from benchmark_checkpoint import ROOT,digest
from gp_backend import gp_backend_settings


def stage_backend(source, root):
    source=source.resolve(strict=True)
    gp_backend_settings(source)
    destination=root/'build/native/audio/punisher_gp_jit.dll'
    pairs=[(source,destination),(source.with_suffix('.dll.build.json'),destination.with_suffix('.dll.build.json'))]
    # Refuse mixed/unknown existing installations before writing either file.
    for src,dst in pairs:
        if dst.exists() and digest(src)!=digest(dst):
            raise ValueError('Existing staged GP backend differs: '+str(dst))
    destination.parent.mkdir(parents=True,exist_ok=True)
    for src,dst in pairs:
        if not dst.exists():
            with src.open('rb') as input_file,dst.open('xb') as output_file:
                shutil.copyfileobj(input_file,output_file)
        if digest(src)!=digest(dst):raise ValueError('Staged GP backend copy mismatch')
    gp_backend_settings(destination)
    return destination


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    args=parser.parse_args()
    print(stage_backend(args.source,ROOT))

if __name__=='__main__':main()

"""Compare every extracted byte against the read-only ISO and record hashes."""
from pathlib import Path
import hashlib
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
from tools.xiso.xdvdfs import Xiso, SECTOR

def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument('--iso', type=Path, default=ROOT / 'Punisher, The (USA).iso')
    source = ap.parse_args().iso
    destination = (ROOT / 'private/extracted').resolve()
    entries = []
    with Xiso(source) as iso, source.open('rb') as image:
        for directory, entry in iso.walk():
            relative = Path(directory) / entry.name
            output = (destination / relative).resolve()
            if not output.is_relative_to(destination):
                raise ValueError('entry escapes extraction directory')
            if output.stat().st_size != entry.size:
                raise ValueError(f'size mismatch: {relative}')
            image.seek(iso.base + entry.sector * SECTOR)
            digest = hashlib.sha256()
            remaining = entry.size
            with output.open('rb') as extracted:
                while remaining:
                    chunk = image.read(min(1024 * 1024, remaining))
                    if not chunk or chunk != extracted.read(len(chunk)):
                        raise ValueError(f'byte mismatch: {relative}')
                    digest.update(chunk)
                    remaining -= len(chunk)
            entries.append(dict(path=relative.as_posix(), size=entry.size, sha256=digest.hexdigest()))
        result = dict(partition_base=hex(iso.base), files=len(entries),
                      total_bytes=sum(e['size'] for e in entries), entries=entries)
    evidence = ROOT / 'private/test_evidence/extraction_manifest.json'
    evidence.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(f"Verified {result['files']} files, {result['total_bytes']} bytes against ISO")

if __name__ == '__main__':
    main()

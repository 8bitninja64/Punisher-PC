"""Read-only comparison of independent symbol/loader/extraction evidence.

Outputs stay private. Matching signatures are candidates, never automatic HLE
replacements. This tool does not edit generated code or reviewed bindings.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def parse_symbols(text):
    rows = []
    for line in text.splitlines():
        match = re.fullmatch(r'(.+) = (0x[0-9a-fA-F]{8})', line)
        if not match:
            raise ValueError(f'Malformed scanner record: {line[:100]}')
        full, address = match.groups()
        parts = full.split('__', 3)
        row = dict(label=full, library=parts[0], address=int(address, 16))
        if len(parts) == 4 and parts[1] == 'FUN':
            function = re.fullmatch(r'(.+)\((.*)\)', parts[3])
            if not function:
                raise ValueError(f'Malformed function record: {full}')
            row['name'], arguments = function.groups()
            locations = [p.strip().split()[0] for p in arguments.split(',')] if arguments else []
            row['arguments'] = ['stack' if p == 'psh' else p for p in locations]
            row['calling_convention'] = parts[2]
        rows.append(row)
    return rows


def compare_abi(rows, mappings):
    result = []
    for mapping in mappings:
        address = int(mapping['address'], 0)
        candidates = [r for r in rows if r['address'] == address and 'arguments' in r]
        # Compare surviving locations; the database omits eliminated arguments.
        reviewed = [v for v in mapping['arguments'] if v != 'unused']
        distinct = {tuple(c['arguments']) for c in candidates}
        status = ('absent' if not candidates else 'ambiguous' if len(distinct) != 1 else
                  'agree' if tuple(reviewed) in distinct else 'conflict')
        result.append(dict(name=mapping['name'], address=hex(address), reviewed=reviewed,
                           status=status, candidates=candidates))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scanner', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--ghidra-import', type=Path)
    parser.add_argument('--extracted', type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r'[a-zA-Z0-9_]+', args.name):
        raise ValueError('Invalid evidence name')
    output = ROOT / 'private/test_evidence' / args.name
    output.mkdir(exist_ok=False)
    review = json.loads((ROOT / 'config/xbe_sdk_abi_review.json').read_text())
    xbe = ROOT / 'private/extracted/default.xbe'
    before = digest(xbe)
    if before != review['xbe_sha256']:
        raise ValueError('Unsupported XBE')
    scanner = args.scanner.resolve()
    with (output / 'symbols.txt').open('wb') as out, (output / 'scanner.log').open('wb') as err:
        subprocess.run([str(scanner), str(xbe), '-v', '-e'], stdout=out, stderr=err,
                       check=True, timeout=60)
    rows = parse_symbols((output / 'symbols.txt').read_text())
    abi = compare_abi(rows, review['mappings'])
    config = tomllib.loads((ROOT / 'private/analysis/xbe_sdk/reviewed.toml').read_text())
    known_addresses = {v for table in ('symbols', 'data') for v in config[table].values() if v}
    addresses = {r['address'] for r in rows}
    result = dict(xbe_sha256=before, xbe_unchanged=digest(xbe) == before,
                  scanner_sha256=digest(scanner), records=len(rows), unique_addresses=len(addresses),
                  library_records=dict(Counter(r['library'] for r in rows)),
                  additional_candidate_addresses=len(addresses - known_addresses),
                  abi_status=dict(Counter(r['status'] for r in abi)), abi=abi,
                  scope='Candidate cross-check only; no automatic symbol or ABI adoption.')
    result['existing_address_coverage'] = {
        table: dict(nonzero=sum(bool(v) for v in config[table].values()),
                    matched=sum(v in addresses for v in config[table].values() if v))
        for table in ('symbols', 'data')}
    if args.ghidra_import:
        imported = json.loads(args.ghidra_import.read_text())
        if imported['xbe_sha256'] != before:
            raise ValueError('Ghidra receipt belongs to a different XBE')
        result['ghidra'] = {key: imported[key] for key in
                            ('format', 'image_base', 'entry_function', 'section_bytes_and_layout_match')}
        result['ghidra']['sections'] = len(imported['sections'])
        result['ghidra']['evidence_sha256'] = digest(args.ghidra_import)
        symbols = {(s['name'], int(s['address'], 16)) for s in imported['symbols']
                   if re.fullmatch('[0-9a-fA-F]+', s['address'])}
        expected_thunks = []
        # Use the independently generated parser receipt, not guessed names.
        import sys
        sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
        from tools.xbe_parser.xbe_parser import XBEParser
        parsed = XBEParser(str(xbe)).parse()
        for imp in parsed.kernel_imports:
            expected_thunks.append((imp.name, imp.thunk_addr))
        result['ghidra']['kernel_imports'] = len(expected_thunks)
        result['ghidra']['missing_kernel_labels'] = [name for name, address in expected_thunks
                                                    if (name, address) not in symbols]
    if args.extracted:
        destination = args.extracted.resolve()
        if not destination.is_relative_to(ROOT / 'private'):
            raise ValueError('Extraction evidence must be private')
        manifest = json.loads((ROOT / 'private/test_evidence/extraction_manifest.json').read_text())
        expected = {r['path']: r for r in manifest['entries']}
        actual = {p.relative_to(destination).as_posix(): p for p in destination.rglob('*') if p.is_file()}
        bad = [name for name in expected.keys() & actual.keys()
               if actual[name].stat().st_size != expected[name]['size'] or
               digest(actual[name]) != expected[name]['sha256']]
        result['extraction'] = dict(files=len(actual), missing=sorted(expected.keys() - actual.keys()),
                                     extra=sorted(actual.keys() - expected.keys()), mismatches=sorted(bad))
    (output / 'report.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({k: v for k, v in result.items() if k != 'abi'}, indent=2))
    if not result['xbe_unchanged'] or any(r['status'] in ('conflict', 'ambiguous') for r in abi):
        raise RuntimeError('Reference mismatch requires review')
    if 'ghidra' in result and (not result['ghidra']['section_bytes_and_layout_match'] or
                              result['ghidra']['missing_kernel_labels']):
        raise RuntimeError('Ghidra import mismatch')
    if 'extraction' in result and any(result['extraction'][k] for k in ('missing', 'extra', 'mismatches')):
        raise RuntimeError('Extraction mismatch')


if __name__ == '__main__':
    main()

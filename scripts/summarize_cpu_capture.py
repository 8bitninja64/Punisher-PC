"""Resolve a bounded worker-thread stack capture after collection has ended."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import statistics
import subprocess

DEFAULT_SYMBOLIZER = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/bin/llvm-symbolizer.exe')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def analyze(path, executable, expected_exe, expected_pdb, symbolizer=DEFAULT_SYMBOLIZER, captured_executable=None):
    executable = executable.resolve()
    captured_executable = (captured_executable or executable).resolve()
    pdb = executable.with_suffix('.pdb')
    if digest(executable) != expected_exe or digest(pdb) != expected_pdb:
        raise ValueError('Executable/PDB differ from the capture manifest')
    raw = json.loads(path.read_text(encoding='utf-8'))
    if raw.get('version') != 1 or not raw.get('complete') or not raw.get('samples'):
        raise ValueError('Incomplete or unsupported CPU capture')
    if raw['frequency'] <= 0 or raw['end'] <= raw['begin'] or raw['thread_id'] <= 0:
        raise ValueError('Invalid clock/thread metadata')
    if raw['attempts'] != len(raw['samples'])+raw['failed_samples'] or not 0 < raw['attempts'] <= raw['limit'] <= 16384:
        raise ValueError('Invalid sample bounds')
    modules = sorted(raw['modules'], key=lambda m: m['base'])
    for i, module in enumerate(modules):
        if module['base'] <= 0 or module['size'] <= 0 or (i and modules[i-1]['base']+modules[i-1]['size'] > module['base']):
            raise ValueError('Invalid module range')
    own = [m for m in modules if Path(m['path']).resolve() == captured_executable]
    if len(own) != 1:
        raise ValueError('Captured executable identity missing or ambiguous')
    own = own[0]

    def module_at(pc):
        return next((m for m in modules if m['base'] <= pc < m['base']+m['size']), None)

    previous = raw['begin']
    addresses = set()
    for sample in raw['samples']:
        if not previous <= sample['ticks'] <= raw['end'] or not 0 <= sample['held_ticks'] <= raw['end']-raw['begin']:
            raise ValueError('Invalid sample clock')
        if not 1 <= len(sample['pc']) <= 32 or any(type(pc) is not int or pc <= 0 for pc in sample['pc']):
            raise ValueError('Invalid stack addresses')
        previous = sample['ticks']
        addresses.update(pc-own['base'] for pc in sample['pc'] if own['base'] <= pc < own['base']+own['size'])
    if not addresses:
        raise ValueError('No application frames captured')
    resolved = subprocess.run([str(symbolizer), '--obj='+str(executable), '--relative-address',
                               '--no-inlines', '--output-style=JSON'],
                              input='\n'.join(hex(pc) for pc in sorted(addresses))+'\n',
                              text=True, capture_output=True, timeout=90,
                              creationflags=subprocess.CREATE_NO_WINDOW)
    if resolved.returncode:
        raise ValueError('Symbolizer failed: '+resolved.stderr)
    symbols = {int(row['Address'], 16): row['Symbol'][0] for row in
               (json.loads(line) for line in resolved.stdout.splitlines() if line.strip())}
    if set(symbols) != addresses or not any(s['FunctionName'] not in ('', '??') for s in symbols.values()):
        raise ValueError('Application symbols missing or incomplete')
    if digest(executable) != expected_exe or digest(pdb) != expected_pdb:
        raise ValueError('Executable/PDB changed while resolving')

    def label(pc):
        module = module_at(pc)
        if module is None:
            return 'unknown!'+hex(pc)
        relative = pc-module['base']
        if module is own:
            symbol = symbols[relative]
            if symbol['FunctionName'] not in ('', '??'):
                return symbol['FunctionName']
        return Path(module['path']).name+'!'+hex(relative)

    exclusive, inclusive, first_application, top_modules = (Counter() for _ in range(4))
    for sample in raw['samples']:
        stack = [label(pc) for pc in sample['pc']]
        exclusive[stack[0]] += 1
        inclusive.update(set(stack))
        first = next((label(pc) for pc in sample['pc'] if own['base'] <= pc < own['base']+own['size']), None)
        if first:
            first_application[first] += 1
        module = module_at(sample['pc'][0])
        top_modules[Path(module['path']).name if module else 'unknown'] += 1
    frequency = raw['frequency']
    intervals = [(b['ticks']-a['ticks'])*1000/frequency for a, b in zip(raw['samples'], raw['samples'][1:])]
    def ranked(counter, limit=None):
        return sorted(counter.items(), key=lambda item: (-item[1], item[0]))[:limit]
    return dict(scope='Wall-time stacks of the selected worker, including waits; diagnostic, not quiet FPS',
                executable_sha256=expected_exe, pdb_sha256=expected_pdb, capture_sha256=digest(path),
                thread_id=raw['thread_id'], samples=len(raw['samples']), attempts=raw['attempts'],
                failed_samples=raw['failed_samples'], truncated_unwinds=sum(s['unwind_failed'] for s in raw['samples']),
                depth_limited_stacks=sum(len(s['pc']) == 32 for s in raw['samples']),
                limit_reached=bool(raw['limit_reached']), duration_ms=(raw['end']-raw['begin'])*1000/frequency,
                target_suspension_ms=sum(s['held_ticks'] for s in raw['samples'])*1000/frequency,
                helper_cpu_ms=raw['helper_cpu_100ns']/10000,
                median_sample_interval_ms=statistics.median(intervals) if intervals else None,
                target_cpu_delta_ms=(raw['samples'][-1]['cpu_100ns']-raw['samples'][0]['cpu_100ns'])/10000,
                top_modules=ranked(top_modules), exclusive=ranked(exclusive, 60),
                inclusive=ranked(inclusive, 60), first_application=ranked(first_application, 60),
                application_symbols={hex(address): value for address, value in symbols.items()},
                limitation='Static PE unwind tables only; unknown JIT frames stop unwinding. External modules remain module+offset without downloaded symbols.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture', type=Path, required=True)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--symbolizer', type=Path, default=DEFAULT_SYMBOLIZER)
    parser.add_argument('--executable', type=Path, help='Archived copy of the exact executable, with matching PDB beside it')
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text())
    captured_executable = Path(manifest['executable_path'])
    result = analyze(args.capture, args.executable or captured_executable, manifest['executable_sha256'],
                     manifest['build_receipt']['pdb_sha256'], args.symbolizer, captured_executable)
    with args.output.open('x', encoding='utf-8') as stream:
        json.dump(result, stream, indent=2)
        stream.write('\n')
    print(json.dumps({k: result[k] for k in ('samples', 'duration_ms', 'target_suspension_ms', 'helper_cpu_ms', 'first_application')}, indent=2))


if __name__ == '__main__':
    main()

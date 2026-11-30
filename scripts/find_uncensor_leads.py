"""Record string references as private leads, never as verified patches."""
from pathlib import Path
import bisect
import json
import re

ROOT = Path(__file__).resolve().parents[1]
ANALYSIS = ROOT / 'private/analysis/xboxrecomp/disasm'

def main():
    strings = json.loads((ANALYSIS / 'strings.json').read_text())
    functions = json.loads((ANALYSIS / 'functions.json').read_text())
    functions.sort(key=lambda f: int(f['start'], 16))
    starts = [int(f['start'], 16) for f in functions]
    xrefs = json.loads((ANALYSIS / 'xrefs.json').read_text())
    pattern = re.compile(r'censor|gore|dismember|black.?white|bw_morph|slaughter|env_kills|\.tbx|\.tbl', re.I)
    leads = {s['address']: dict(s, references=[]) for s in strings if pattern.search(s['string'])}
    for ref in xrefs:
        if ref['to'] not in leads:
            continue
        source = int(ref['from'], 16)
        i = bisect.bisect_right(starts, source) - 1
        function = functions[i] if i >= 0 and source < int(functions[i]['end'], 16) else None
        leads[ref['to']]['references'].append(dict(ref, function=function['start'] if function else None))
    output = ROOT / 'private/analysis/uncensor_leads.json'
    output.write_text(json.dumps(list(leads.values()), indent=2))
    print(f'{len(leads)} matching strings; {sum(len(s["references"]) for s in leads.values())} static references; behavior unverified')

if __name__ == '__main__':
    main()

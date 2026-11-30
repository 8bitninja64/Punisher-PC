"""Check the synthetic fixture's eligibility against its exact historical source."""
from pathlib import Path
import hashlib,json,re
root=Path(__file__).resolve().parents[2];source=root/'private/test_evidence/fixed_strip_groups_01/opportunity.json'
opportunity=json.loads(source.read_text());trace=root/opportunity['source'];data=trace.read_bytes()
assert hashlib.sha256(data).hexdigest()==opportunity['sha256'];lines=data.decode(errors='replace').splitlines()
pattern=re.compile(r'\[FTRACE\] FIX prim (\d+) n (\d+).*?\| tex (on|off)\b')
method=re.compile(r'\[FTRACE\]\s+m (\d+):([0-9A-Fa-f]+) =')
def geometry(m):
    return m in (0x17fc,0x1800,0x1808,0x1810,0x1818) or 0x1720<=m<0x17a0 or 0x1500<=m<0x150c or 0x1518<=m<0x1528 or 0x1880<=m<0x1b00
groups=[]
for old in opportunity['qualified']:
    draws=[];boundaries=[];started=False
    for number in range(old['line']-1,len(lines)):
        line=lines[number];match=pattern.search(line)
        if match:
            started=True;draws.append(dict(line=number+1,primitive=int(match[1]),indices=int(match[2]),textured=match[3]=='on'))
            if len(draws)==old['batches']:break
        elif started:
            match=method.search(line)
            if match and (int(match[1])!=0 or not geometry(int(match[2],16))):boundaries.append(dict(line=number+1,subchannel=int(match[1]),method=match[2]))
    assert [[d['primitive'],d['indices']] for d in draws]==old['draws']
    groups.append(dict(start_line=old['line'],draws=len(draws),indices=sum(d['indices'] for d in draws),textured=sum(d['textured'] for d in draws),
                       untextured_admissible=sum(not d['textured'] for d in draws),nongeometry_boundaries=boundaries))
report=dict(trace_sha256=opportunity['sha256'],scope='Historical source of fixture strip lengths; not current-game coverage or timing.',groups=groups,
    total_draws=sum(g['draws'] for g in groups),admissible_to_untextured_prototype=sum(g['untextured_admissible'] for g in groups),
    conclusion='The untextured external-queue prototype excludes every historical draw represented by this fixture. Do not launch or lower production thresholds based on its synthetic win. A useful implementation must retain texture validation and target/alias admission in the renderer.')
out=root/'private/test_evidence/owned_fixed_boundaries_01';out.mkdir(exist_ok=True)
(out/'applicability.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))

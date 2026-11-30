from pathlib import Path
import sys,hashlib,json,shutil
root=Path(__file__).resolve().parents[2]
source=root/'external/xboxrecomp/src/kernel/kernel_bridge.c'
s=source.read_text(encoding='utf-8')
a=s.index('static long long kernel_clock_ms(void)');b=s.index('\n}\n',a)+3
original=s[a:b]
fast='    if (freq.QuadPart == 10000000) return now.QuadPart / 10000;\n'
if original.count(fast)>1:raise ValueError('Unexpected clock implementation')
original=original.replace(fast,'')
anchor='    QueryPerformanceCounter(&now);\n'
assert original.count(anchor)==1
candidate=original.replace(anchor,anchor+'    if (freq.QuadPart == 10000000) return now.QuadPart / 10000;\n')
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
(out/'functions.h').write_text(original.replace('kernel_clock_ms','reference_clock')+'\n'+candidate.replace('kernel_clock_ms','candidate_clock'))
(out/'candidate.txt').write_text(candidate)
(out/'receipt.json').write_text(json.dumps({'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'original_sha256':hashlib.sha256(original.encode()).hexdigest()},indent=2))

shutil.copy2(root/'external/xboxrecomp/LICENSE',out/'LICENSE.xboxrecomp')

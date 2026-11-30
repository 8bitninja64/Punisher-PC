"""Extract the actual accepted decoder; no runtime edits or proprietary inputs."""
from pathlib import Path
import sys,re,json,hashlib
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools/attribute_fetch_probe'))
from prepare import function
sdk=root/'external/xboxrecomp'
s=(sdk/'src/kernel/nv2a_pb_exec.c').read_text()
typedef=re.search(r'typedef struct \{[^{}]+\} VertexAttr;',s).group()
constants='\n'.join(re.findall(r'^#define XBOX_CONTIG_(?:BASE|SIZE)\s+[^\r\n]+',(sdk/'src/kernel/kernel.h').read_text(),re.M))
result='/* Extracted from XboxRecomp (MIT); see adjacent license. */\n'+constants+'\n'+typedef+'\n'
for name in ('static int guest_span_ok(', 'static uint32_t attr_elem_bytes(', 'static int fetch_attr('):result+=function(s,name)
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
(out/'reference.h').write_text(result)
(out/'LICENSE.xboxrecomp').write_bytes((sdk/'LICENSE').read_bytes())
(out/'receipt.json').write_text(json.dumps({'source_sha256':hashlib.sha256(s.encode()).hexdigest(),'extract_sha256':hashlib.sha256(result.encode()).hexdigest()},indent=2))

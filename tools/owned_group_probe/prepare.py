"""Generate copies of the unfinished probe; never edit or stage its sources."""
from pathlib import Path
import sys,json,hashlib,subprocess
root=Path(__file__).resolve().parents[2];src=root/'tools/fixed_function_probe';out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(src/'prepare.py'),str(out)],check=True)
manifest={}
for name in ['submission.cpp','submission_bridge.c','strip_benchmark.h']:
 p=src/name;s=p.read_text();manifest[name]=hashlib.sha256(p.read_bytes()).hexdigest()
 if name=='submission_bridge.c':
  s=s.replace('static int (*renderer_fixed)', 'extern int owned_group_draw(int (*)(const Nv2aSurface *,const Nv2aBatch *,const Nv2aFixedBatch *),const Nv2aSurface *,const Nv2aBatch *,const Nv2aFixedBatch *);\nstatic int (*renderer_fixed)')
  s=s.replace('int result=renderer_fixed(s,b,&changed);','int result=owned_group_draw(renderer_fixed,s,b,&changed);')
 if name=='strip_benchmark.h':
  s='extern "C" int owned_group_check(unsigned,unsigned);\nextern "C" void owned_group_enable(int);\nextern "C" void owned_group_flush();\nextern "C" void owned_group_report();\n'+s
  s=s.replace('fixed_submission_drain();','owned_group_flush();fixed_submission_drain();')
  s=s.replace('variant<4','variant<5').replace('order<4','order<5').replace('(order+round)%4','(order+round)%5')
  s=s.replace('fixed_submission_select(variant>=2,0);','owned_group_enable(variant==4);fixed_submission_select(variant>=2,0);')
  s=s.replace('variant==3?0:256','variant>=3?0:256').replace('variant==3?strips','variant>=3?strips')
  s=s.replace(' constexpr unsigned repeats=100;', ' if(std::getenv("PUNISHER_GROUP_QUALIFY_ONLY"))return 0;\n constexpr unsigned repeats=100;')
  s=s.replace('  if(!visible||different||', '  if(variant==4){owned_group_report();if(!owned_group_check(strips,unsigned(groups.size())))return 1;}\n  if(!visible||different||')
  s=s.replace(' std::puts("Immutable synthetic inputs with historical run lengths; excludes deferred ownership cost, no game FPS claim.");',' owned_group_report();std::puts("Variant4 owns untextured fixed callback inputs and state; includes executor preparation and renderer ownership. Not a general guest-memory coherence solution or game FPS claim.");')
 (out/name).write_text(s)
 manifest[name+'_generated']=hashlib.sha256((out/name).read_bytes()).hexdigest()
(out/'owned_receipt.json').write_text(json.dumps(manifest,indent=2)+'\n')

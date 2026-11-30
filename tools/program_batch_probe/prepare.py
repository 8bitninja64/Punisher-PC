from pathlib import Path
import sys,subprocess
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/raw_fetch_probe/prepare.py'),str(out)],check=True)
s=(root/'tools/owned_input_gpu/main.cpp').read_text().split('int main(int argc,char **argv)try{')[0]
s=s.replace('#include "../owned_input_probe/main.cpp"','#include "'+(root/'tools/owned_input_probe/main.cpp').as_posix()+'"')
(out/'gpu_base.h').write_text(s)

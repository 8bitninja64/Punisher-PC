"""Run existing flag regressions and execute a generated synthetic sign loop."""
from pathlib import Path
import importlib
import inspect
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))

def main():
    count = 0
    for name in ['test_flag_join', 'test_flag_join_backedge', 'test_carry_flag']:
        module = importlib.import_module('tools.recomp.' + name)
        for name, test in vars(module).items():
            if name.startswith('test_') and callable(test) and not inspect.signature(test).parameters:
                test()
                count += 1
    from tools.recomp.test_flag_join_backedge import _translate
    code = _translate(bytes.fromhex('83c200790401daebfac3'))
    folder = ROOT / 'private/test_evidence'
    folder.mkdir(parents=True, exist_ok=True)
    source = folder / 'sign_join_fixture.c'
    source.write_text('#include <stdint.h>\nstatic uint32_t edx,ebx,esp;\n' + code + '''
int main(void) {
    edx=(uint32_t)-5; ebx=3; sub_00010000(); if(edx!=1)return 1;
    edx=7; sub_00010000(); if(edx!=7)return 2;
    edx=0; sub_00010000(); return edx!=0;
}
''')
    compiler = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe')
    target = ROOT / 'build/sign_join_fixture.exe'
    target.parent.mkdir(exist_ok=True)
    subprocess.run([str(compiler), str(source), '-o', str(target)], check=True)
    subprocess.run([str(target)], check=True, timeout=3)
    print(f'{count} upstream flag tests and native synthetic sign-loop cases passed')

if __name__ == '__main__':
    main()

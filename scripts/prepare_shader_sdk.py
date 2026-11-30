"""Apply the reviewed MSVC portability patch to the pinned MIT shader SDK."""
import json
from apply_framework_patches import ROOT, apply_stack

if __name__=='__main__':
    pin=json.loads((ROOT/'dependencies.json').read_text())['XboxXBERecomp']['commit']
    apply_stack(ROOT/'external/XboxXBERecomp',ROOT/'patches/XboxXBERecomp',pin)

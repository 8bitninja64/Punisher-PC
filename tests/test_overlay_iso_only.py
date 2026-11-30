"""Prove the uncensor overlay is built from the Xbox ISO and nothing else.

Runs tools/uncensor_candidate/make_overlay.py in-process with a Python audit
hook that records every file opened, then requires that the only non-code
input is the ISO (code = .py/.pyc files in this repository or the Python
installation). Needs the user's ISO at the project root; skips otherwise.
"""
from pathlib import Path
import os
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ISO = ROOT / 'Punisher, The (USA).iso'
if not ISO.exists():
    print('SKIP: no ISO')
    sys.exit(0)

opened = []
sys.addaudithook(lambda ev, args: opened.append(args[0]) if ev == 'open' and isinstance(args[0], (str, bytes, os.PathLike)) else None)

sys.path.insert(0, str(ROOT / 'tools/uncensor_candidate'))
import make_overlay  # noqa: E402

with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp) / 'overlay'
    sys.argv = ['make_overlay.py', '--iso', str(ISO), '--out', str(out)]
    start = len(opened)
    make_overlay.main()
    used = {Path(os.fsdecode(p)).resolve() for p in opened[start:]}
    inputs = {p for p in used
              if not p.is_relative_to(Path(tmp).resolve())
              and p.suffix.lower() not in ('.py', '.pyc', '.pyd', '.dll')}
    ok = inputs == {ISO.resolve()} and (out / 'tables.vpp').exists()
    print('inputs:', sorted(map(str, inputs)))
    print('PASS' if ok else 'FAIL')
    sys.exit(0 if ok else 1)

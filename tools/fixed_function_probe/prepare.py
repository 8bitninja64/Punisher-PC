"""Reuse the existing reviewed synthetic lighting fixtures, without title data."""
import hashlib
import json
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[2]
source = (root/'tests/test_ffp_lighting.c').read_text()
start = source.index('static void setup(unsigned mode,unsigned sample)')
setup = source[start:source.index('\n}\n', start)+3]
output = Path(sys.argv[1]); output.mkdir(parents=True, exist_ok=True)
(output/'fixture_setup.h').write_text(setup)
(output/'receipt.json').write_text(json.dumps(dict(source='tests/test_ffp_lighting.c',
    source_sha256=hashlib.sha256(source.encode()).hexdigest(), setup_sha256=hashlib.sha256(setup.encode()).hexdigest()), indent=2)+'\n')

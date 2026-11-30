"""Synthetic checks for tools/uncensor_candidate/vpp_pack.py (no game data).

Builds small VPP v3 archives with non-zero header/name filler like the retail
discs, then checks identity repack, member replacement with growth and
shrinkage, untouched neighbours and refusals.
"""
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/uncensor_candidate'))
sys.path.insert(0, str(ROOT / 'tools'))
import vpp_inspect  # noqa: E402
import vpp_pack  # noqa: E402


def build(members, alignment=2048, compress=()):
    head = bytearray(b'\xAB' * 2048)
    struct.pack_into('<5I', head, 0, 0x51890ACE, 3, len(members), 0, alignment)
    directory = bytearray()
    bodies = bytearray()
    for name, body in members:
        stored = zlib.compress(body) if name in compress else body
        rec = bytearray(b'\xCD' * 32)
        rec[:len(name) + 1] = name.encode() + b'\0'
        struct.pack_into('<II', rec, 24, len(body), len(stored))
        directory += rec
        bodies += stored + bytes(vpp_inspect.align(len(stored), alignment) - len(stored))
    dsec = directory + b'\xEF' * (vpp_inspect.align(2048 + len(directory)) - 2048 - len(directory))
    out = head + dsec + bodies + bytes(2048)
    struct.pack_into('<I', out, 12, len(out))
    return bytes(out)


checks = failures = 0


def check(ok, what):
    global checks, failures
    checks += 1
    if not ok:
        failures += 1
        print('FAIL', what)


def raises(fn, what):
    try:
        fn()
    except (ValueError, KeyError):
        check(True, what)
    else:
        check(False, what)


members = [('a.tbl', b'alpha' * 100), ('b.tbl', b'bravo' * 1000), ('c.tbl', b'charlie')]
for alignment in (64, 2048, 4096):
    arc = build(members, alignment, compress={'c.tbl'})
    check(vpp_pack.repack(arc, {}) == arc, f'identity at alignment {alignment}')
    for new in (b'x' * 10, b'y' * 9000, b'bravo' * 1000):
        out = vpp_pack.repack(arc, {'b.tbl': new})
        check(vpp_pack.verify(arc, out, {'b.tbl': new}), f'verify growth/shrink {len(new)} @{alignment}')
        meta = vpp_inspect.index(out)
        check(vpp_inspect.read_entry(out, meta['entries'][1]) == new, 'replaced body')
        check(vpp_inspect.read_entry(out, meta['entries'][2]) == b'charlie', 'compressed neighbour intact')
        check(out[16:2048] == arc[16:2048], 'header filler kept')
    raises(lambda: vpp_pack.repack(arc, {'c.tbl': b'z'}), 'compressed replacement refused')
    raises(lambda: vpp_pack.repack(arc, {'nope.tbl': b'z'}), 'unknown member refused')
bad = bytearray(build(members))
meta = vpp_inspect.index(bytes(bad))
e = meta['entries'][0]
bad[e['offset'] + e['stored_size']] = 1
raises(lambda: vpp_pack.repack(bytes(bad), {}), 'non-zero member padding refused')
arc = build(members)
out = vpp_pack.repack(arc, {'a.tbl': b'q'})
raises(lambda: vpp_pack.verify(arc, out, {}), 'verify catches an unexpected change')
print(f'{checks - failures}/{checks} checks passed')
sys.exit(1 if failures else 0)

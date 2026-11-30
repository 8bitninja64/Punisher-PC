"""Rewrite members of a Punisher Xbox VPP v3 archive, keeping everything else.

The retail header sector and directory records carry non-zero filler bytes
(after the five header words and after each member name's NUL), so an archive
cannot be rebuilt from names and sizes alone. This writer keeps the original
header, directory and trailer bytes and changes only:

* the size/stored-size words of replaced members,
* the declared archive size,
* member placement (each member starts at the previous one's aligned end,
  which is how tools/vpp_inspect.py indexes the retail archive),
* zero padding between members (the retail archive's padding is all zero;
  `repack` refuses an input where that is not true).

`repack(data, {})` must return the input unchanged; `selftest` checks that
for an archive before any patched copy is trusted. Only stored (uncompressed)
replacements are written. Original archives are only read.
"""
from pathlib import Path
import argparse
import hashlib
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import vpp_inspect  # noqa: E402


def _check_padding(data, meta):
    # Directory-sector filler is kept verbatim, so it is not checked here.
    for e in meta['entries']:
        stop = e['offset'] + e['stored_size']
        if any(data[stop:vpp_inspect.align(stop, meta['alignment'])]):
            raise ValueError(f"non-zero padding after {e['name']}")
    tail = len(data) - meta['trailing_bytes']
    if any(data[tail:]):
        raise ValueError('non-zero trailer')


def repack(data, replacements):
    """Return a new archive with members named in `replacements` replaced."""
    meta = vpp_inspect.index(data)
    _check_padding(data, meta)
    by_name = {e['name'].lower(): e for e in meta['entries']}
    for name in replacements:
        e = by_name.get(name.lower())
        if e is None:
            raise KeyError(name)
        if e['compressed']:
            raise ValueError(f'{name} is compressed; only stored members are replaced')
    first = vpp_inspect.align(2048 + meta['count'] * 32)
    out = bytearray(data[:first])
    for e in meta['entries']:
        body = replacements.get(e['name'], None)
        if body is None:
            body = replacements.get(e['name'].lower(), None)
        if body is None:
            body = data[e['offset']:e['offset'] + e['stored_size']]
        else:
            if len(body) > vpp_inspect.MAX_MEMBER_BYTES:
                raise ValueError('replacement too large')
            struct.pack_into('<II', out, 2048 + e['index'] * 32 + 24, len(body), len(body))
        assert len(out) == vpp_inspect.align(len(out), meta['alignment'])
        out += body
        out += bytes(vpp_inspect.align(len(out), meta['alignment']) - len(out))
    out += bytes(meta['trailing_bytes'])
    struct.pack_into('<I', out, 12, len(out))
    return bytes(out)


def selftest(data):
    """Prove the layout model on this archive: an empty repack is identical."""
    if repack(data, {}) != data:
        raise ValueError('identity repack differs from the original archive')


def verify(original, patched, replacements):
    """Every member equals the original except the replaced ones."""
    a, b = vpp_inspect.index(original), vpp_inspect.index(patched)
    if [e['name'] for e in a['entries']] != [e['name'] for e in b['entries']]:
        raise ValueError('member list changed')
    if original[:12] != patched[:12] or original[16:2048] != patched[16:2048]:
        raise ValueError('header changed beyond the declared size')
    want = {k.lower(): v for k, v in replacements.items()}
    for ea, eb in zip(a['entries'], b['entries']):
        ra, rb = original[2048 + ea['index'] * 32:][:24], patched[2048 + eb['index'] * 32:][:24]
        if ra != rb:
            raise ValueError('directory name bytes changed')
        got = vpp_inspect.read_entry(patched, eb)
        expected = want.get(ea['name'].lower(), vpp_inspect.read_entry(original, ea))
        if got != expected:
            raise ValueError(f"member {ea['name']} differs")
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive', type=Path)
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--replace', nargs=2, action='append', metavar=('MEMBER', 'FILE'), default=[])
    ap.add_argument('--out', type=Path)
    a = ap.parse_args()
    data = a.archive.read_bytes()
    selftest(data)
    print('identity repack ok', hashlib.sha256(data).hexdigest())
    if a.replace:
        if a.out is None or a.out.resolve() == a.archive.resolve() or a.out.exists():
            raise SystemExit('--out must be a new file')
        rep = {m: Path(f).read_bytes() for m, f in a.replace}
        patched = repack(data, rep)
        verify(data, patched, rep)
        a.out.write_bytes(patched)
        print('wrote', a.out, hashlib.sha256(patched).hexdigest())


if __name__ == '__main__':
    main()

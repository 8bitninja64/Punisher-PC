"""Read verified Punisher Xbox VPP v3 archives without modifying them.

Header/directory sectors are 2048 bytes. Member alignment is the header's fifth
word (64, 2048 or 4096 in this disc). Entry lengths are decoded/stored bytes;
unequal lengths select a complete zlib stream. See docs/RESOURCE_COVERAGE.md.
"""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import zlib

MAX_MEMBER_BYTES = 64 * 1024 * 1024

def align(value, boundary=2048):
    return (value + boundary - 1) // boundary * boundary

def index(data, *, allow_duplicates=False):
    """Validate metadata and bounds without decompressing or writing members."""
    if len(data) < 2048:
        raise ValueError('truncated header')
    magic, version, count, declared, alignment = struct.unpack_from('<5I', data)
    if magic != 0x51890ACE or version != 3:
        raise ValueError('unsupported VPP signature/version')
    if declared != len(data):
        raise ValueError('declared archive size mismatch')
    if alignment not in (64, 2048, 4096):
        raise ValueError('unsupported member alignment')
    if count > (len(data) - 2048) // 32:
        raise ValueError('directory exceeds archive')
    offset = align(2048 + count * 32)
    entries = []
    names = set()
    for i in range(count):
        record = data[2048 + i * 32:2048 + (i + 1) * 32]
        if b'\0' not in record[:24]:
            raise ValueError('unterminated member name')
        raw = record[:24].split(b'\0', 1)[0]
        name = raw.decode('ascii')
        if (not name or name in ('.', '..') or any(c in name for c in '/\\:')
                or any(ord(c) < 32 for c in name) or name.endswith(('.', ' '))
                or name.split('.')[0].upper() in
                {'CON', 'PRN', 'AUX', 'NUL', *('COM'+str(i) for i in range(1,10)),
                 *('LPT'+str(i) for i in range(1,10))}):
            raise ValueError('unsafe member name')
        if name.lower() in names and not allow_duplicates:
            raise ValueError('duplicate member name')
        names.add(name.lower())
        size, stored_size = struct.unpack_from('<II', record, 24)
        if size > MAX_MEMBER_BYTES or stored_size > MAX_MEMBER_BYTES:
            raise ValueError('member exceeds analysis size bound')
        if offset + stored_size > len(data):
            raise ValueError('entry exceeds archive')
        entries.append(dict(index=i, name=name, offset=offset, size=size, stored_size=stored_size,
                            compressed=size != stored_size))
        offset += align(stored_size, alignment)
    if offset > len(data):
        raise ValueError('member padding exceeds archive')
    return dict(version=version, count=count, size=declared, alignment=alignment,
                trailing_bytes=len(data)-offset, entries=entries)

def read_entry(data, entry):
    """Decode one indexed member with exact length, checksum and stream checks."""
    start, stored, expected = entry['offset'], entry['stored_size'], entry['size']
    if min(start, stored, expected) < 0 or max(stored, expected) > MAX_MEMBER_BYTES:
        raise ValueError('invalid member bounds')
    payload = data[start:start+stored]
    if len(payload) != stored:
        raise ValueError('truncated stored member')
    if stored == expected:
        return bytes(payload)
    stream = zlib.decompressobj()
    try:
        decoded = stream.decompress(payload, expected + 1)
    except zlib.error as error:
        raise ValueError('invalid member zlib stream') from error
    if len(decoded) != expected or not stream.eof or stream.unused_data or stream.unconsumed_tail:
        raise ValueError('member zlib length/end mismatch')
    return decoded

def parse(data):
    result = index(data)
    for entry in result['entries']:
        entry['sha256'] = hashlib.sha256(read_entry(data, entry)).hexdigest()
    return result

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive', type=Path)
    ap.add_argument('--out', type=Path, required=True)
    args = ap.parse_args()
    data = args.archive.read_bytes()
    result = parse(data)
    args.out.mkdir(parents=True, exist_ok=False)
    for entry in result['entries']:
        (args.out / entry['name']).write_bytes(read_entry(data, entry))
    (args.out / 'manifest.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(f"Extracted {result['count']} entries; {result['trailing_bytes']} trailing bytes (uninterpreted)")

if __name__ == '__main__':
    main()

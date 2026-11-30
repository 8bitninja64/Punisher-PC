"""Read-only VPP/resource census; output is a new private metadata JSON.

Every member is decompressed and hashed, including unused assets. Ordered
duplicate names are retained by directory index, never extracted over one another.
Resource classification is static coverage, not proof that every asset is used.
"""
import argparse
from collections import Counter
import hashlib
import json
import mmap
from pathlib import Path
import struct
import time

from vpp_inspect import index, read_entry

# Original texture-format switch at 0x179980 and its dispatch/return bytes;
# reviewed against the pinned original XBE, not inferred from PC format names.
XEG_GPU_FORMAT = {6: 0x12, 10: 0x06, 11: 0x02, 12: 0x0B, 20: 0x0B}
SUPPORTED_STAGE_MODES = {0, 1, 2, 3, 4, 5, 6, 15, 16}


def texture_metadata(data):
    if len(data) < 32:
        raise ValueError('truncated XEG header')
    magic, version, directory_bytes, pixel_bytes, count, _, _, alignment = struct.unpack_from('<8I', data)
    if magic != 0x564B4547 or version != 8:
        raise ValueError(f'unclassified XEG magic/version {magic:08x}/{version}')
    if directory_bytes != count * 48 or 32 + directory_bytes > len(data):
        raise ValueError('invalid XEG directory bounds')
    records = []
    for i in range(count):
        record = data[32+i*48:32+(i+1)*48]
        offset, width, height = struct.unpack_from('<IHH', record)
        if not (32 + directory_bytes <= offset < len(data)):
            raise ValueError('XEG pixel offset outside payload')
        if not width or not height or b'\0' not in record[16:]:
            raise ValueError('invalid XEG dimensions/name')
        code = record[8]
        records.append(dict(index=i, name=record[16:].split(b'\0',1)[0].decode('ascii'),
                            offset=offset, width=width, height=height, format_code=code,
                            gpu_format=XEG_GPU_FORMAT.get(code), frames=record[11],
                            mip_levels=record[13]))
    if records and records[0]['offset'] + pixel_bytes != len(data):
        raise ValueError('XEG declared pixel range mismatch')
    return dict(version=version, alignment=alignment, textures=records)


def pixel_metadata(data):
    if len(data) != 244 or data[:4] != b'PSB0':
        raise ValueError('unclassified pixel shader header/length')
    words = struct.unpack_from('<60I', data, 4)
    modes = [(words[54] >> (i*5)) & 31 for i in range(4)]
    return dict(combiner_stages=words[53] & 15, texture_modes=modes,
                other_stage_input=words[56], dot_mapping=words[55],
                unsupported_texture_modes=sorted(set(modes) - SUPPORTED_STAGE_MODES))


def inventory(root):
    start = time.monotonic()
    result = dict(root=str(root.resolve()), archives=[], errors=[], unclassified_resources=[])
    extensions, formats, modes = Counter(), Counter(), Counter()
    for path in sorted(root.rglob('*.vpp')):
        archive = dict(path=path.relative_to(root).as_posix())
        archive_extensions, archive_formats, archive_modes = Counter(), Counter(), Counter()
        try:
            with path.open('rb') as source, mmap.mmap(source.fileno(),0,access=mmap.ACCESS_READ) as data:
                before = path.stat()
                archive.update(index(data, allow_duplicates=True))
                archive['sha256'] = hashlib.sha256(data).hexdigest()
                names = Counter(e['name'].lower() for e in archive['entries'])
                archive['duplicate_names'] = {k:v for k,v in names.items() if v>1}
                for entry in archive['entries']:
                    payload = read_entry(data, entry)
                    entry['sha256'] = hashlib.sha256(payload).hexdigest()
                    ext = Path(entry['name']).suffix.lower()
                    archive_extensions[ext] += 1
                    try:
                        if ext == '.xeg':
                            entry['resource'] = texture_metadata(payload)
                            archive_formats.update(t['gpu_format'] for t in entry['resource']['textures'])
                        elif ext == '.xpu':
                            entry['resource'] = pixel_metadata(payload)
                            archive_modes.update(entry['resource']['texture_modes'])
                    except ValueError as error:
                        result['unclassified_resources'].append(dict(archive=archive['path'],
                            index=entry['index'], name=entry['name'], reason=str(error)))
                after = path.stat()
                if (before.st_size,before.st_mtime_ns) != (after.st_size,after.st_mtime_ns):
                    raise ValueError('source changed during inventory')
            result['archives'].append(archive)
            extensions.update(archive_extensions)
            formats.update(archive_formats)
            modes.update(archive_modes)
        except (OSError,ValueError) as error:
            result['errors'].append(dict(archive=archive['path'],reason=str(error)))
    if not result['archives'] and not result['errors']:
        result['errors'].append(dict(archive=None,reason='no VPP archives found'))
    result['summary'] = dict(archives=len(result['archives']),
        entries=sum(a['count'] for a in result['archives']),
        compressed_entries=sum(e['compressed'] for a in result['archives'] for e in a['entries']),
        extensions=dict(extensions), gpu_texture_formats=dict(formats), texture_stage_modes=dict(modes),
        seconds=time.monotonic()-start)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args()
    if not args.root.is_dir(): parser.error('root must be an extracted asset directory')
    # Claim output before expensive analysis, preserving all existing evidence.
    with args.out.open('x',encoding='utf-8') as output:
        result=inventory(args.root)
        json.dump(result,output,indent=2); output.write('\n')
    print(json.dumps(dict(summary=result['summary'],errors=result['errors'],
                         unclassified_resources=result['unclassified_resources']),indent=2))
    return 1 if result['errors'] else 0


if __name__=='__main__':
    raise SystemExit(main())

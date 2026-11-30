"""Analyze bounded decoded-input observations; never infer guest-write safety."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct


def records(data):
    if not 20 <= len(data) <= 16*1024*1024:
        raise ValueError("Invalid file extent")
    magic, version, count, length, reason = struct.unpack_from("<5I", data)
    if magic != 0x31545049 or version != 1 or length != len(data) or reason not in (1, 2):
        raise ValueError("Incomplete or invalid header")
    if count > 512 or (reason == 1 and count != 512):
        raise ValueError("Invalid record limit")
    offset = 20
    result = []
    for _ in range(count):
        if offset+40 > len(data):
            raise ValueError("Truncated record")
        size, primitive, mask, compact, inline, n, vertices, lanes, instructions, size_inputs = struct.unpack_from("<10I", data, offset)
        if not (0 < n <= 21844 and 0 < vertices <= n and 0 < lanes <= 16 and 0 < instructions <= 136):
            raise ValueError("Invalid dimensions")
        if compact not in (0, 1) or inline not in (0, 1) or mask > 65535:
            raise ValueError("Invalid layout flags")
        expected_lanes = (mask.bit_count() or 1) if compact else 16
        if lanes != expected_lanes or size_inputs != vertices*lanes*16:
            raise ValueError("Invalid input layout")
        if size != 40+256+n*8+size_inputs+instructions*16+3072 or offset+size > len(data):
            raise ValueError("Invalid record extent")
        cursor = offset+40
        attrs = [struct.unpack_from("<4I", data, cursor+i*16) for i in range(16)]
        cursor += 256
        indices = struct.unpack_from(f"<{n}I", data, cursor)
        cursor += n*4
        stream = struct.unpack_from(f"<{n}I", data, cursor)
        cursor += n*4
        vertex_indices = [None]*vertices
        for index, slot in zip(indices, stream):
            if slot >= vertices or (vertex_indices[slot] is not None and vertex_indices[slot] != index):
                raise ValueError("Invalid deduplication mapping")
            vertex_indices[slot] = index
        if any(index is None for index in vertex_indices):
            raise ValueError("Missing vertex slot")
        inputs = data[cursor:cursor+size_inputs]
        cursor += size_inputs
        program = data[cursor:cursor+instructions*16]
        cursor += instructions*16
        constants = data[cursor:cursor+3072]
        result.append(dict(primitive=primitive, mask=mask, compact=compact, inline=inline,
                           indices=n, vertices=vertices, lanes=lanes, attrs=attrs,
                           vertex_indices=vertex_indices, stream=stream, inputs=inputs, program=program,
                           constants=constants))
        offset += size
    if offset != len(data):
        raise ValueError("Trailing data")
    return result, reason


def analyze(data):
    rows, reason = records(data)
    formats, sizes, programs = Counter(), Counter(), Counter()
    previous = {}
    observed = matching = changed = immediates = inline = invalid = unsupported = decoded_bytes = 0
    for draw, row in enumerate(rows):
        sizes[(row['indices'], row['vertices'])] += 1
        programs[hashlib.sha256(row['program']).hexdigest()] += 1
        decoded_bytes += len(row['inputs'])
        attrs = [a for a in range(16) if row['mask'] & (1 << a)]
        for attr in attrs:
            offset, stride, kind, count = row['attrs'][attr]
            formats[(kind, count, stride)] += row['vertices']
            lane = attrs.index(attr) if row['compact'] else attr
            for slot, index in enumerate(row['vertex_indices']):
                if not count or not stride:
                    immediates += 1
                    continue
                if row['inline']:
                    inline += 1
                    continue
                if kind not in (0, 1, 2, 4, 5, 6):
                    unsupported += 1
                    continue
                n = min(count, 4)
                size = 4 if kind in (0, 6) else n*(2 if kind in (1, 5) else 1 if kind == 4 else 4)
                address = offset+index*stride
                if not offset or not (address+size <= 0x4000000 or 0x80000000 <= address and address+size <= 0x84000000):
                    invalid += 1
                    continue
                # Canonical physical aliases; format remains part of the key.
                key = (address & 0x3ffffff, kind, count)
                at = (slot*row['lanes']+lane)*16
                value = row['inputs'][at:at+16]
                observed += 1
                if key in previous and previous[key][0] != draw:
                    if previous[key][1] == value:
                        matching += 1
                    else:
                        changed += 1
                previous[key] = (draw, value)
    return dict(records=len(rows), end_reason=reason, decoded_bytes=decoded_bytes,
                guest_attribute_observations=observed, distinct_address_format_keys=len(previous),
                cross_draw_matching_observations=matching, cross_draw_changed_observations=changed,
                current_or_absent_observations=immediates, inline_observations=inline,
                invalid_guest_span_observations=invalid,
                unsupported_format_observations=unsupported,
                formats=[dict(type=k[0], size=k[1], stride=k[2], observations=v) for k,v in formats.most_common()],
                draw_sizes=[dict(indices=k[0], vertices=k[1], draws=v) for k,v in sizes.most_common()],
                programs=dict(programs),
                limits=["Decoded observations only; original raw source bytes were not reread or captured.",
                        "Matching observations do not prove no intervening guest writes or safe persistent reuse.",
                        "Only accepted resident-program callbacks; fixed draws, barriers and other state are not captured.",
                        "Bounded callback sequence, not a complete frame or performance measurement."])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('capture', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    report = analyze(data)
    report['capture_sha256'] = hashlib.sha256(data).hexdigest()
    args.output.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k not in ('draw_sizes','formats','programs')}, indent=2))

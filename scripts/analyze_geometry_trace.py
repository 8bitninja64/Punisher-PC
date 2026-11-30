"""Replay cache admission/eviction on diagnostic SHA-256 signatures, not game FPS.

Hashes estimate byte identity for this offline analysis only. Live rendering still
requires full owned byte comparisons. No game launch or GPU resources are needed.
"""
import argparse
from collections import OrderedDict
import csv
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def read_trace(path):
    rows = list(csv.DictReader(path.open(newline='')))
    if len(rows) != 4096:
        raise ValueError('Expected exactly 4096 completed submissions')
    for number, row in enumerate(rows):
        for field in ('record', 'stride', 'vertex_bytes', 'index_bytes'):
            row[field] = int(row[field])
        if row['record'] != number or not 16 <= row['stride'] <= 256 or row['stride'] % 16:
            raise ValueError('Invalid record or stride')
        if not 0 < row['vertex_bytes'] <= 65536*256 or row['vertex_bytes'] % row['stride'] or not 0 <= row['index_bytes'] <= 65536*4 or row['index_bytes'] % 4:
            raise ValueError('Invalid geometry size')
        for field, size in (('legacy_key', 16), ('wide_key', 16), ('vertex_sha256', 64), ('index_sha256', 64)):
            if not re.fullmatch('[0-9a-f]{'+str(size)+'}', row[field]):
                raise ValueError('Invalid signature')
        row['identity'] = (row['stride'], row['vertex_bytes'], row['index_bytes'], row['vertex_sha256'], row['index_sha256'])
    return rows


def replay(rows, key_kind, byte_limit, entry_limit):
    cache = OrderedDict()
    used = 0
    stats = dict(hits=0, misses=0, collisions=0, evictions=0, creations=0,
                 dynamic_bytes=0, immutable_bytes=0, compared_bytes=0)
    warm = None
    for number, row in enumerate(rows):
        key = row['identity'] if key_kind == 'full_signature' else row[key_kind]
        size = row['vertex_bytes']+row['index_bytes']
        entry = cache.get(key)
        matched = False
        if entry is not None:
            identity, old_size, admitted = entry
            same_shape = identity[:3] == row['identity'][:3]
            if same_shape:
                stats['compared_bytes'] += row['vertex_bytes']
                if identity[3] == row['vertex_sha256']:
                    stats['compared_bytes'] += row['index_bytes']
            matched = identity == row['identity']
            if not matched:
                stats['collisions'] += 1
                used -= old_size
                del cache[key]
        if matched:
            stats['hits'] += 1
            if not admitted:
                stats['creations'] += 1
                stats['immutable_bytes'] += size
                cache[key] = (row['identity'], size, True)
            cache.move_to_end(key)
        else:
            stats['misses'] += 1
            stats['dynamic_bytes'] += size
            if size <= byte_limit:
                while len(cache) >= entry_limit or used+size > byte_limit:
                    _, (_, old_size, _) = cache.popitem(last=False)
                    used -= old_size
                    stats['evictions'] += 1
                cache[key] = (row['identity'], size, False)
                used += size
        if number == 1023:
            warm = stats.copy()
    tail = {key: value-warm[key] for key, value in stats.items()}
    stats['total_upload_bytes'] = stats['dynamic_bytes']+stats['immutable_bytes']
    tail['total_upload_bytes'] = tail['dynamic_bytes']+tail['immutable_bytes']
    return dict(key=key_kind, byte_limit=byte_limit, entry_limit=entry_limit,
                counters=stats, after_1024_warmup=tail)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--corpus', required=True)
    parser.add_argument('--name', required=True)
    args = parser.parse_args()
    if any(not re.fullmatch('[a-zA-Z0-9_]+', value) for value in (args.corpus, args.name)):
        parser.error('Safe evidence directory names required')
    source = ROOT/'private/test_evidence'/args.corpus/'geometry.csv'
    rows = read_trace(source)
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    variants = [replay(rows, key, mib*1024*1024, count)
                for key in ('legacy_key', 'wide_key', 'full_signature')
                for mib in (32, 64, 128) for count in (256, 512, 1024)]
    unique = {r['identity']: r['vertex_bytes']+r['index_bytes'] for r in rows}
    report = dict(corpus=args.corpus, trace_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                  game_fps=False, scope='Offline signature-based resource traffic estimate; no CPU/GPU timing prediction',
                  records=len(rows), unique_geometry=len(unique), unique_bytes=sum(unique.values()),
                  uncached_bytes=sum(r['vertex_bytes']+r['index_bytes'] for r in rows), variants=variants)
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({key: value for key, value in report.items() if key != 'variants'}, indent=2))
    for row in sorted(variants, key=lambda r: r['counters']['total_upload_bytes'])[:4]:
        print(json.dumps(row))


if __name__ == '__main__':
    main()

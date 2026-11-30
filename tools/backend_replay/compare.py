"""Compare two back-end replay outputs (replay.cpp) record by record.

    python compare.py <reference.bin> <candidate.bin> [--report out.json] [--images DIR]

Records must pair one-to-one (same stream, same --per-draw window). For each
pair the colour surface is decoded to 8-bit RGBA (32-bit: BGRA bytes; 16-bit:
R5G6B5 expanded) and compared per channel. Alpha of 16-bit surfaces is not
compared. A pair "matches" when no channel differs by more than --tolerance
(default 0, i.e. exact). --images writes the reference, candidate and a
difference map of every mismatching linear surface, plus the last present of
each surface, as PNG (needs Pillow).
"""
import argparse
import json
import struct
from pathlib import Path

import numpy as np

KINDS = {0: 'present', 1: 'draw', 2: 'clear'}


def records(path):
    with open(path, 'rb') as f:
        while True:
            header = f.read(40)
            if len(header) < 40:
                return
            kind, index, va, pitch, width, rows, bpp, swizzled, size = struct.unpack('<8IQ', header)
            data = f.read(size)
            yield dict(kind=kind, index=index, va=va, pitch=pitch, width=width, rows=rows,
                       bpp=bpp, swizzled=swizzled), data


def rgba(meta, data):
    rows, pitch, bpp, width = meta['rows'], meta['pitch'], meta['bpp'], meta['width']
    raw = np.frombuffer(data, dtype=np.uint8).reshape(rows, pitch)[:, :width * bpp]
    if bpp == 4:
        px = raw.reshape(rows, width, 4)
        return np.stack([px[..., 2], px[..., 1], px[..., 0], px[..., 3]], axis=-1).astype(np.int16)
    v = raw.copy().view('<u2').reshape(rows, width).astype(np.uint32)
    r = (v >> 11) * 255 // 31
    g = ((v >> 5) & 63) * 255 // 63
    b = (v & 31) * 255 // 31
    return np.stack([r, g, b, np.full_like(r, 255)], axis=-1).astype(np.int16)


def save(path, image):
    from PIL import Image
    # RGB only: guest alpha is often zero and would hide the picture.
    Image.fromarray(np.clip(image[..., :3], 0, 255).astype(np.uint8), 'RGB').save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('reference', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--tolerance', type=int, default=0)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--images', type=Path)
    args = parser.parse_args()
    if args.images:
        args.images.mkdir(parents=True, exist_ok=True)
    pairs = mismatches = 0
    worst = []
    histogram = {}
    last_present = {}
    for (ma, da), (mb, db) in zip(records(args.reference), records(args.candidate)):
        if {k: ma[k] for k in ma} != {k: mb[k] for k in mb}:
            raise SystemExit(f'record layout differs at pair {pairs}: {ma} vs {mb}')
        pairs += 1
        if len(da) == 8 and len(db) == 8 and ma['kind']:
            # --hash replay: exact per-draw comparison only.
            histogram['hash_equal' if da == db else 'hash_differs'] = histogram.get('hash_equal' if da == db else 'hash_differs', 0) + 1
            if da != db:
                mismatches += 1
                worst.append(dict(record=f"{KINDS[ma['kind']]}_{ma['index']:05d}_{ma['va']:08X}", hash_differs=True))
            continue
        a, b = rgba(ma, da), rgba(mb, db)
        channels = 3 if ma['bpp'] == 2 else 4
        diff = np.abs(a[..., :channels] - b[..., :channels])
        peak = int(diff.max()) if diff.size else 0
        over = int((diff.max(axis=-1) > args.tolerance).sum())
        histogram[peak] = histogram.get(peak, 0) + 1
        name = f"{KINDS[ma['kind']]}_{ma['index']:05d}_{ma['va']:08X}"
        if ma['kind'] == 0:
            last_present[ma['va']] = (name, ma, a, b)
        if over:
            mismatches += 1
            worst.append(dict(record=name, max_channel_difference=peak, pixels_over_tolerance=over,
                              pixels=int(a.shape[0] * a.shape[1]), bpp=ma['bpp'], swizzled=ma['swizzled']))
            if args.images and not ma['swizzled'] and len(worst) <= 40:
                save(args.images / f'{name}_ref.png', a)
                save(args.images / f'{name}_cand.png', b)
                save(args.images / f'{name}_diff.png', np.dstack([np.repeat(np.minimum(diff.max(axis=-1, keepdims=True) * 16, 255), 3, -1),
                                                                   np.full(diff.shape[:2] + (1,), 255)]))
    if args.images:
        for va, (name, meta, a, b) in last_present.items():
            if not meta['swizzled']:
                save(args.images / f'last_{name}_ref.png', a)
                save(args.images / f'last_{name}_cand.png', b)
    first_hash = [w['record'] for w in worst if w.get('hash_differs')][:25]
    worst = [w for w in worst if not w.get('hash_differs')]
    worst.sort(key=lambda w: (-w['pixels_over_tolerance'], -w['max_channel_difference']))
    report = dict(reference=str(args.reference), candidate=str(args.candidate), tolerance=args.tolerance,
                  pairs=pairs, matching=pairs - mismatches, mismatching=mismatches,
                  max_channel_difference_histogram={str(k): v for k, v in sorted(histogram.items(), key=lambda kv: str(kv[0]))},
                  worst=worst[:25], first_hash_mismatches=first_hash)
    text = json.dumps(report, indent=1)
    if args.report:
        args.report.write_text(text)
    print(text)


if __name__ == '__main__':
    main()

"""Compare hash-verified native and original-xemu startup listener transfers."""
import argparse
import json
from pathlib import Path
import struct

from benchmark_checkpoint import ROOT, digest


def verified(folder, report, name):
    path = folder/name
    if digest(path) != report['files'][name]:
        raise ValueError('Capture changed: ' + str(path))
    return path.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists() or not args.output.resolve().is_relative_to(ROOT/'private'):
        raise ValueError('Use a new private output file')
    native = json.loads((args.native/'report.json').read_text())
    reference = json.loads((args.reference/'report.json').read_text())
    if not native['complete_listener'] or not reference['complete']:
        raise ValueError('Both captures must be complete')
    listeners = [e for e in native['events'] if e['kind'] == 3 and e['result'] < 0x80000000]
    if len(listeners) != 1:
        raise ValueError('Expected one startup listener')
    actual_listener = verified(args.native/'capture', native, listeners[0]['id']+'_listener.bin')
    expected_listener = verified(args.reference, reference, 'listener.bin')
    report = dict(native_executable_sha256=native['executable_sha256'],
                  reference_executable_sha256=reference['executable_sha256'],
                  listener_identical=actual_listener == expected_listener, transfers=[])
    for offset, length in ((0x10, 4), (0x118, 264)):
        matches = [e for e in native['events'] if e['kind'] == 4 and len(e['args']) == 5
                   and e['args'][0] == 0 and e['args'][1] == offset and e['args'][3] == length]
        originals = [e for e in reference['captures'] if e.get('effect') == 0
                     and e.get('offset') == offset and e.get('length') == length]
        if len(matches) != 1 or len(originals) != 1:
            raise ValueError('Ambiguous transfer')
        actual = verified(args.native/'capture', native, matches[0]['id']+'_transfer.bin')
        expected = verified(args.reference, reference, f"transfer_{originals[0]['index']}.bin")
        if len(actual) != length or len(expected) != length:
            raise ValueError('Transfer size changed')
        diffs = [dict(offset=hex(offset+i), native=hex(struct.unpack_from('<I', actual, i)[0]),
                      reference=hex(struct.unpack_from('<I', expected, i)[0]))
                 for i in range(0, length, 4) if actual[i:i+4] != expected[i:i+4]]
        report['transfers'].append(dict(offset=hex(offset), bytes=length,
                                       flags_identical=matches[0]['args'][4] == originals[0]['flags'],
                                       different_words=len(diffs), differences=diffs))
    report['exact'] = report['listener_identical'] and all(
        t['different_words'] == 0 and t['flags_identical'] for t in report['transfers'])
    args.output.write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2))
    return 0 if report['exact'] else 1


if __name__ == '__main__':
    raise SystemExit(main())

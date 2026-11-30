"""Compare retained original/native PCM across differently sized ring-buffer fills."""
import argparse
from array import array
import hashlib
import json
from pathlib import Path
import struct
import sys
import wave


def sha(data):
    return hashlib.sha256(data).hexdigest()


def checked(folder, report, name):
    data = (folder / name).read_bytes()
    if report['files'].get(name) != sha(data):
        raise ValueError('Capture hash mismatch: ' + str(folder / name))
    return data


def load_stream(folder, native):
    report = json.loads((folder / 'report.json').read_text())
    if native:
        events = [e for e in report['events'] if e['kind'] == 6]
        arguments = [e['args'] for e in events]
        names = [[f"{e['id']}_pcm_{i}.bin" for i in range(2)] for e in events]
        data_folder = folder / 'capture'
        formats = [checked(data_folder, report, e['id'] + '_wave_format.bin')
                   for e in report['events'] if e['kind'] == 5]
    else:
        events = [e for e in report['captures'] if e.get('kind') == 'pcm_unlock']
        arguments = [e['stack'][1:6] for e in events]
        names = [[f"pcm_{e['pcm_index']}_{i}.bin" for i in range(2)] for e in events]
        data_folder = folder
        formats = [checked(folder, report, f"wave_{e['index']}.bin")
                   for e in report['captures'] if 'bits' in e]
    movie_formats = [f for f in formats if struct.unpack_from('<HHI', f) == (1, 2, 44100)]
    if len(events) < 3 or len(movie_formats) != 1 or len(movie_formats[0]) != 18:
        raise ValueError('Missing or ambiguous movie captures')
    base, capacity = arguments[0][1:3]
    if not base or not 0 < capacity <= 131072 or capacity % 2:
        raise ValueError('Invalid stereo PCM ring')
    pieces = []
    cursor = 0
    prefix_stop = 'capture_end'
    for index, (args, paths) in enumerate(zip(arguments, names)):
        if len(args) != 5:
            raise ValueError('Invalid unlock arguments')
        # Bink can report the wrapped second span before its separate fill.
        # Compare only the initial contiguous prefix; do not count that span
        # twice or infer its contents from an earlier unlock notification.
        if index >= 2 and args[4]:
            prefix_stop = 'first_wrapped_unlock'
            break
        if index < 2:
            cursor = 0
            if args[1:] != [base, capacity, 0, 0]:
                raise ValueError('First clear/fill must cover the complete ring')
        value = bytearray()
        for segment, (pointer, length) in enumerate(((args[1], args[2]), (args[3], args[4]))):
            if not length:
                continue
            if length % 2 or pointer != base + cursor or not 0 < length <= capacity - cursor:
                raise ValueError('PCM capture is not a continuous stereo ring fill')
            data = checked(data_folder, report, paths[segment])
            if len(data) != length:
                raise ValueError('Incomplete PCM segment')
            value.extend(data)
            cursor = (cursor + length) % capacity
        pieces.append(bytes(value))
    return dict(format=movie_formats[0], clear=pieces[0], decoded=b''.join(pieces[1:]),
                unlocks=len(pieces), prefix_stop=prefix_stop, base=base, capacity=capacity, report=report)


def compare(reference, native):
    common = min(len(reference['decoded']), len(native['decoded']))
    left, right = reference['decoded'][:common], native['decoded'][:common]
    different = sum(a != b for a, b in zip(left, right))
    silence = reference['clear'] == native['clear'] and set(reference['clear']) == {128}
    format_equal = reference['format'] == native['format']
    return dict(accepted=silence and format_equal and common > 0 and different == 0,
                format_equal=format_equal, format_hex=reference['format'].hex(),
                clear_bytes=len(reference['clear']), clear_is_exact_u8_silence=silence,
                compared_decoded_bytes=common, different_decoded_bytes=different,
                first_different_byte=next((i for i, (a, b) in enumerate(zip(left, right)) if a != b), None),
                reference_decoded_sha256=sha(left), native_decoded_sha256=sha(right),
                reference_unlocks=reference['unlocks'], native_unlocks=native['unlocks'],
                reference_prefix_stop=reference['prefix_stop'], native_prefix_stop=native['prefix_stop'],
                note='Only the common captured PCM prefix is compared; host output timing and speaker fidelity are separate.')


def output_stats(path):
    with wave.open(str(path), 'rb') as source:
        if (source.getnchannels(), source.getsampwidth(), source.getframerate()) != (2, 2, 48000):
            raise ValueError('Unexpected native output format')
        pcm = array('h', source.readframes(source.getnframes()))
        if sys.byteorder != 'little':
            pcm.byteswap()
        if not pcm:
            raise ValueError('Empty output')
        return dict(channel_samples=len(pcm), mean=sum(pcm)/len(pcm),
                    rms=(sum(v*v for v in pcm)/len(pcm))**0.5,
                    peak=max(map(abs, pcm)), rails=sum(v in (-32768, 32767) for v in pcm))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('native', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        raise ValueError('Keep existing evidence; choose a new report path')
    reference, native = load_stream(args.reference, False), load_stream(args.native, True)
    result = compare(reference, native)
    result.update(reference=str(args.reference), native=str(args.native),
                  executable_sha256=native['report']['executable_sha256'])
    if (args.native/'output.wav').exists():
        result['host_output'] = output_stats(args.native/'output.wav')
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(json.dumps(result, indent=2))
    return 0 if result['accepted'] else 1


if __name__ == '__main__':
    raise SystemExit(main())

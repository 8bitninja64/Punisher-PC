"""Bounded, read-only Windows process sampling with a reviewed private address spec.

Snapshots are asynchronous, not atomic frame records. Do not use them as GPU
timings or sum sampled frame deltas: polling can skip or repeat frames.
"""
import argparse
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
from pathlib import Path
import struct
import time


class Reader:
    def __init__(self, pid):
        self.api = C.WinDLL('kernel32', use_last_error=True)
        self.api.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
        self.api.OpenProcess.restype = W.HANDLE
        self.api.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
        self.api.ReadProcessMemory.restype = W.BOOL
        self.api.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)]
        self.api.QueryFullProcessImageNameW.restype = W.BOOL
        self.api.CloseHandle.argtypes = [W.HANDLE]
        self.handle = self.api.OpenProcess(0x1000 | 0x10, False, pid)
        if not self.handle:
            raise C.WinError(C.get_last_error())

    def image(self):
        text = C.create_unicode_buffer(32768)
        size = W.DWORD(len(text))
        if not self.api.QueryFullProcessImageNameW(self.handle, 0, text, C.byref(size)):
            raise C.WinError(C.get_last_error())
        return Path(text.value)

    def read(self, address, size):
        data = C.create_string_buffer(size)
        count = C.c_size_t()
        if not self.api.ReadProcessMemory(self.handle, address, data, size, C.byref(count)) or count.value != size:
            raise C.WinError(C.get_last_error())
        return data.raw

    def close(self):
        self.api.CloseHandle(self.handle)


def sample(reader, spec, base):
    start = time.perf_counter_ns()
    values = {}
    for block in spec['blocks']:
        data = reader.read(base + int(block['address'], 0), block['size'])
        for field in block['fields']:
            if field['format'] not in ('<I', '<i', '<f', '<B'):
                raise ValueError('Unsupported field type')
            values[field['name']] = struct.unpack_from(field['format'], data, field['offset'])[0]
    return dict(begin_ns=start, end_ns=time.perf_counter_ns(), values=values)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid', required=True, type=int)
    p.add_argument('--spec', required=True, type=Path)
    p.add_argument('--guest-offset', required=True, type=lambda x: int(x, 0))
    p.add_argument('--seconds', type=int, choices=range(1, 61), default=30)
    p.add_argument('--output', required=True, type=Path)
    a = p.parse_args()
    spec = json.loads(a.spec.read_text())
    if not spec['checks'] or not 0 < len(spec['blocks']) <= 8:
        raise ValueError('Require identity checks and bounded blocks')
    if any(not 0 < b['size'] <= 4096 for b in spec['blocks']):
        raise ValueError('Oversized read')
    reader = Reader(a.pid)
    try:
        image = reader.image()
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        if digest != spec['executable_sha256']:
            raise ValueError('Executable identity differs')
        for check in spec['checks']:
            expected = bytes.fromhex(check['hex'])
            if not 0 < len(expected) <= 64:
                raise ValueError('Invalid identity check')
            if reader.read(a.guest_offset + int(check['address'], 0), len(expected)) != expected:
                raise ValueError('Guest identity/mapping check failed')
        with a.output.open('x') as output:
            output.write(json.dumps(dict(kind='identity', pid=a.pid, image=str(image), executable_sha256=digest,
                spec_sha256=hashlib.sha256(a.spec.read_bytes()).hexdigest(), guest_offset=a.guest_offset,
                seconds=a.seconds, interval_ms=100, atomic=False)) + '\n')
            start = time.perf_counter()
            count = 0
            while time.perf_counter() - start < a.seconds:
                output.write(json.dumps(sample(reader, spec, a.guest_offset), allow_nan=False) + '\n')
                count += 1
                time.sleep(max(0, start + count * .1 - time.perf_counter()))
            output.write(json.dumps(dict(kind='complete', samples=count, elapsed_seconds=time.perf_counter()-start)) + '\n')
    finally:
        reader.close()


if __name__ == '__main__':
    main()

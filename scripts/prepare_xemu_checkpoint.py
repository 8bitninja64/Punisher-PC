"""Create a new, isolated FATX disk containing a native save-fixture copy.

Run with build/fatx_env/Scripts/python.exe. Never opens an existing disk for
formatting. XboxDev pyfatx supplies the filesystem operations; source and binary
identities plus a synthetic reopen/round-trip check are recorded. Loading the
save in original execution is a separate compatibility test. Optional original
signature migration changes only the copied trailing HMAC, never source files.
"""
import argparse
import ctypes
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]
FATX_PIN = 'c83ba2340bd2805d1832bf2071e51ebe6b99e723'
DISK_BYTES = 8 * 1024**3


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def resign_native_profile(data, key):
    """The verified flags-zero title contract: payload plus 20-byte SHA-1 HMAC."""
    if len(data) != 29952 or len(key) != 16 or not any(key):
        raise ValueError('Unverified profile/key shape')
    payload, old_signature = data[:-20], data[-20:]
    if not hmac.compare_digest(old_signature, hmac.digest(bytes(16), payload, 'sha1')):
        raise ValueError('Source profile does not verify with the native zero key')
    result = payload+hmac.digest(key, payload, 'sha1')
    if result[:-20] != payload or result[-20:] == old_signature:
        raise ValueError('Migration did not change only the signature')
    return result


def original_signature_key(reference):
    reference = reference.resolve(strict=True)
    if not reference.is_relative_to(ROOT/'private/test_evidence'):
        raise ValueError('Use a private original-key capture')
    report = json.loads((reference/'report.json').read_text())
    key_file = reference/'signature.bin'
    if (not report['complete'] or not report['entry_code_verified']
        or not report['reference_unchanged'] or report['guest_memory_written']
        or report['exports']['signature']['ordinal'] != 325
        or report['exports']['signature']['all_zero']
        or digest(key_file) != report['exports']['signature']['sha256']):
        raise ValueError('Original title key capture is not verified')
    return key_file.read_bytes(), report


def new_sparse_file(path):
    # Exclusive creation precedes the sparse/size operations. No physical drive
    # or existing filesystem path is ever passed to the formatter.
    if os.name != 'nt':
        raise ValueError('This reference preparer currently supports Windows')
    import msvcrt
    from ctypes import wintypes
    ioctl = ctypes.WinDLL('kernel32', use_last_error=True).DeviceIoControl
    ioctl.argtypes = [wintypes.HANDLE, wintypes.DWORD, ctypes.c_void_p,
                     wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD,
                     ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
    ioctl.restype = wintypes.BOOL
    with path.open('xb') as stream:
        returned = wintypes.DWORD()
        if not ioctl(msvcrt.get_osfhandle(stream.fileno()), 0x900c4,
                     None, 0, None, 0, ctypes.byref(returned), None):
            raise ctypes.WinError(ctypes.get_last_error())
        stream.truncate(DISK_BYTES)


def close(fs):
    from pyfatx import fatx_close_device
    if fatx_close_device(fs.fs) != 0:
        raise RuntimeError('FATX close failed')
    fs.fs = None


def synthetic_check(path):
    from pyfatx import Fatx
    new_sparse_file(path)
    Fatx.format(str(path))
    content = bytes((i * 71 + (i >> 8)) & 255 for i in range(196625))
    fs = Fatx(str(path), drive='e')
    try:
        fs.mkdir('/nested')
        fs.mkdir('/nested/save')
        fs.write('/nested/save/binary', content)
        fs.mknod('/nested/empty')
    finally:
        close(fs)
    fs = Fatx(str(path), drive='e')
    try:
        if bytes(fs.read('/nested/save/binary')) != content:
            raise ValueError('Cross-cluster synthetic content differs after reopen')
        if bytes(fs.read('/nested/empty')) != b'':
            raise ValueError('Empty synthetic file differs')
        if sorted(a.filename for a in fs.listdir('/nested')) != ['empty', 'save']:
            raise ValueError('Nested synthetic directory differs')
        # An actual on-disk mutation must be distinguishable after another open.
        fs.write('/nested/save/binary', b'\xff', offset=16384)
    finally:
        close(fs)
    fs = Fatx(str(path), drive='e')
    try:
        changed = bytes(fs.read('/nested/save/binary'))
        if changed == content or changed != content[:16384] + b'\xff' + content[16385:]:
            raise ValueError('Synthetic mutation control failed')
    finally:
        close(fs)
    return dict(passed=True, bytes=len(content), checks=4,
                coverage='Nested directories, cross-cluster binary, empty file, reopen and byte mutation')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    parser.add_argument('--signature-reference', type=Path,
                        help='Explicitly migrate the copied profile HMAC using a verified original-key capture')
    args = parser.parse_args()
    if not re.fullmatch('[A-Za-z0-9_]+', args.name):
        raise ValueError('Use a simple evidence name')
    import pyfatx
    from pyfatx import Fatx
    source = ROOT / 'external/fatx'
    pin = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
    dirty = subprocess.check_output(['git', '-C', str(source), 'diff', 'HEAD'], text=True)
    if pin != FATX_PIN or dirty:
        raise ValueError('FATX source does not match the reviewed pin')
    fixture = ROOT / 'private/benchmarks/section2_fixture'
    expected = json.loads(fixture.with_suffix('.json').read_text())
    expected = {k: v for k, v in expected.items() if k.startswith('UDATA/')}
    actual = {p.relative_to(fixture).as_posix(): digest(p)
              for p in (fixture/'UDATA').rglob('*') if p.is_file()}
    if not expected or actual != expected:
        raise ValueError('Save fixture hashes differ')
    contents = {name:(fixture/name).read_bytes() for name in expected}
    migration = None
    if args.signature_reference:
        key, key_report = original_signature_key(args.signature_reference)
        profiles = [name for name in contents if Path(name).name == 'PUNISHER']
        if len(profiles) != 1:
            raise ValueError('Expected exactly one fixture profile')
        name = profiles[0]
        contents[name] = resign_native_profile(contents[name], key)
        migration = dict(path=name, source_sha256=expected[name],
                         result_sha256=hashlib.sha256(contents[name]).hexdigest(),
                         payload_sha256=hashlib.sha256(contents[name][:-20]).hexdigest(),
                         payload_bytes=29932, signature_bytes=20, payload_unchanged=True,
                         key_sha256=hashlib.sha256(key).hexdigest(),
                         key_capture=str(args.signature_reference.resolve()))
    imported_expected = {name:hashlib.sha256(value).hexdigest() for name,value in contents.items()}
    out = ROOT / 'private/test_evidence' / args.name
    out.mkdir(exist_ok=False)
    report = dict(accepted=False, fatx_commit=pin, pyfatx_version=pyfatx.__version__,
                  binding_sha256=digest(Path(pyfatx.libfatx.__file__)), fixture=expected,
                  save_bytes_modified=migration is not None, signature_migration=migration,
                  original_execution_accepted=False)
    shutil.copy2(__file__, out/Path(__file__).name)
    try:
        report['synthetic'] = synthetic_check(out/'synthetic.raw')
        disk = out/'checkpoint.raw'
        new_sparse_file(disk)
        Fatx.format(str(disk))
        fs = Fatx(str(disk), drive='e')
        try:
            for directory in sorted([fixture/'UDATA'] + [p for p in (fixture/'UDATA').rglob('*') if p.is_dir()],
                                    key=lambda p: (len(p.parts), p.as_posix())):
                fs.mkdir('/' + directory.relative_to(fixture).as_posix())
            for name in sorted(expected):
                fs.write('/'+name, contents[name])
        finally:
            close(fs)
        fs = Fatx(str(disk), drive='e')
        try:
            imported = {}
            for directory, _, files in fs.walk('/UDATA'):
                for filename in files:
                    name = (directory.rstrip('/')+'/'+filename).lstrip('/').replace('\\', '/')
                    imported[name] = hashlib.sha256(bytes(fs.read('/'+name))).hexdigest()
            if imported != imported_expected:
                raise ValueError('Imported save inventory/content differs after reopen')
        finally:
            close(fs)
        report['imported'] = imported
        report['disk_sha256'] = digest(disk)
        report['disk_bytes'] = disk.stat().st_size
        reference = ROOT/'private/test_evidence/xemu_title_reference_01'
        config = tomllib.loads((reference/'xemu.toml').read_text())
        paths = {k: Path(v) for k, v in config['sys']['files'].items()}
        report['reference_hashes'] = {k: digest(p) for k, p in paths.items()}
        if migration and any(report['reference_hashes'][name] != key_report['reference_hashes_before'][name]
                             for name in ('bootrom_path','flashrom_path')):
            raise ValueError('Original key was captured using different reference firmware')
        shutil.copy2(paths['eeprom_path'], out/'eeprom.bin')
        paths['eeprom_path'] = out/'eeprom.bin'
        paths['hdd_path'] = disk
        settings = '[general]\nshow_welcome = false\n\n[sys.files]\n'
        settings += ''.join(f'{k} = {json.dumps(str(v))}\n' for k, v in paths.items())
        settings += '\n[input.bindings]\nport1 = "keyboard"\n'
        (out/'xemu.toml').write_text(settings, encoding='utf-8')
        report['fixture_unchanged'] = all(digest(fixture/name) == sha for name, sha in expected.items())
        if not report['fixture_unchanged']:
            raise ValueError('Source save fixture changed')
        report['accepted'] = True
    finally:
        (out/'prepare.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()

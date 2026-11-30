"""Read-only PE inventory of the supplied PC installation; evidence stays private."""
import hashlib
import json
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[1]


def inspect(path):
    data = path.read_bytes()
    u16 = lambda at: struct.unpack_from('<H', data, at)[0]
    u32 = lambda at: struct.unpack_from('<I', data, at)[0]
    if data[:2] != b'MZ':
        raise ValueError('Not an MZ executable')
    nt = u32(0x3c)
    if data[nt:nt+4] != b'PE\0\0' or u16(nt+24) != 0x10b:
        raise ValueError('Expected a PE32 executable')
    opt = nt+24
    base = u32(opt+28)
    sections = []
    for i in range(u16(nt+6)):
        at = opt+u16(nt+20)+i*40
        sections.append(dict(name=data[at:at+8].split(b'\0')[0].decode('ascii', errors='replace'),
            virtual_size=u32(at+8), rva=u32(at+12), raw_size=u32(at+16), raw_offset=u32(at+20), flags=u32(at+36)))

    def offset(rva):
        if rva < u32(opt+60):
            return rva
        for section in sections:
            delta = rva-section['rva']
            if 0 <= delta < section['raw_size']:
                return section['raw_offset']+delta
        raise ValueError(f'RVA has no file backing: {rva:08X}')

    def string(rva):
        at = offset(rva)
        end = data.find(b'\0', at, at+4096)
        if end < 0:
            raise ValueError('Unterminated PE string')
        return data[at:end].decode('ascii', errors='replace')

    imports = []
    directory = u32(opt+104)
    if directory:
        at = offset(directory)
        for index in range(1024):
            original, _, _, name, first = struct.unpack_from('<5I', data, at+index*20)
            if not name and not first:
                break
            dll = string(name)
            thunk = offset(original or first)
            for slot in range(65536):
                value = u32(thunk+slot*4)
                if not value:
                    break
                symbol = f'ordinal:{value&0xffff}' if value&0x80000000 else string(value+2)
                imports.append(dict(dll=dll, name=symbol, iat_va=f'{base+first+slot*4:08X}'))
    exports = []
    directory = u32(opt+96)
    if directory:
        at = offset(directory)
        count = u32(at+24)
        names = offset(u32(at+32)) if count else 0
        for index in range(min(count, 65536)):
            exports.append(string(u32(names+index*4)))
    strings = [m.group().decode('ascii') for m in re.finditer(rb'[\x20-\x7e]{5,250}', data)]
    interesting = [s for s in strings if re.search(r'direct3d|d3d8|d3d9|texture|vertex|shader|render|\.pdb|github|fpslimit', s, re.I)]
    calls = []
    for imp in imports:
        if re.search(r'direct3d|createwindow|loadlibrary|getprocaddress', imp['name'], re.I):
            # MSVC can call a JMP [IAT] thunk rather than CALL [IAT] directly.
            # Byte-pattern candidates only; Ghidra validates code/caller context.
            for opcode, kind in ((b'\xff\x15', 'call'), (b'\xff\x25', 'jump_thunk')):
                pattern = opcode+struct.pack('<I', int(imp['iat_va'],16))
                for section in sections:
                    if not section['flags']&0x20000000:
                        continue
                    raw = data[section['raw_offset']:section['raw_offset']+section['raw_size']]
                    start = 0
                    while (start := raw.find(pattern,start)) >= 0:
                        calls.append(dict(import_name=imp['name'], kind=kind, va=f'{base+section["rva"]+start:08X}'))
                        start += len(pattern)
    return dict(path=str(path), sha256=hashlib.sha256(data).hexdigest(), size=len(data),
        machine=f'{u16(nt+4):04X}', image_base=f'{base:08X}', entry=f'{base+u32(opt+16):08X}',
        sections=sections, imports=imports, exports=exports, graphics_strings=interesting,
        iat_reference_candidates=calls)


def main():
    folder = ROOT/'The Punisher'
    out = ROOT/'private/analysis/pc_renderer_reference'
    out.mkdir(parents=True,exist_ok=True)
    names = ['pun.exe','punisher.exe','d3d8.dll','dinput8.dll','scripts/ThePunisher.WidescreenFix.asi']
    results = [inspect(folder/name) for name in names]
    (out/'inventory.json').write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
    for r in results:
        print(json.dumps(dict(file=Path(r['path']).name,sha256=r['sha256'],entry=r['entry'],
            sections=[s['name'] for s in r['sections']],
            graphics_imports=[i for i in r['imports'] if re.search(r'd3d|direct3d',i['dll']+' '+i['name'],re.I)],
            graphics_calls=[c for c in r['iat_reference_candidates'] if 'Direct3D' in c['import_name']],
            identifying_strings=[s for s in r['graphics_strings'] if '.pdb' in s or 'github' in s][:12]),indent=2))


if __name__ == '__main__':
    main()

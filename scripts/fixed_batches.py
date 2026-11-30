"""Receipt gate for the measured indexed fixed-state renderer/runtime pair."""
import hashlib


def indexed_program_capability(receipt, root):
    if not indexed_fixed_capability(receipt, root):
        return False
    hashes = {k.replace('\\', '/'): v for k, v in receipt.get('source_sha256', {}).items()}
    return all((root/name).is_file() and hashes.get(name) == hashlib.sha256((root/name).read_bytes()).hexdigest()
               for name in ['src/renderer/resident_program.cpp', 'src/renderer/resident_program.h'])


def fixed_index_capability(receipt, root):
    patches = list((root / 'patches/xboxrecomp').glob('*-fixed-index-epoch.patch'))
    return bool(receipt and len(patches) == 1 and
                receipt.get('framework_patch_hashes', {}).get(patches[0].name) ==
                hashlib.sha256(patches[0].read_bytes()).hexdigest())


def indexed_fixed_capability(receipt, root):
    patches = list((root / 'patches/xboxrecomp').glob('*-indexed-fixed-state.patch'))
    if not receipt or len(patches) != 1:
        return False
    def digest(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()
    if receipt.get('framework_patch_hashes', {}).get(patches[0].name) != digest(patches[0]):
        return False
    hashes = {k.replace('\\', '/'): v for k, v in receipt.get('source_sha256', {}).items()}
    return all((root / name).is_file() and hashes.get(name) == digest(root / name)
               for name in ['src/renderer/d3d11_renderer.cpp', 'src/renderer/fixed_function.hlsl'])

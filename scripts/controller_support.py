"""Enable SDL controllers only for a matching build and pinned local package."""
import hashlib
import json

def controller_environment(receipt, root, exe):
    digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    hashes = {k.replace('\\', '/'): v for k,v in receipt.get('source_sha256', {}).items()}
    names = ['src/runtime/controller_sdl.c', 'src/runtime/controller_sdl.h']
    if not all((root/name).is_file() and hashes.get(name) == digest(root/name) for name in names):
        return {}  # An older binary continues using its native XInput path.
    patches=list((root/'patches/xboxrecomp').glob('*-sdl-controller-backend.patch'))
    if len(patches)!=1 or receipt.get('framework_patch_hashes',{}).get(patches[0].name)!=digest(patches[0]):
        return {}
    pins=json.loads((root/'third_party/controllers/provenance.json').read_text())
    sdl_ok=(pins['sdl']['dll_sha256'],pins['sdl']['official_windows']['dll_sha256'])  # MSYS2 or official build
    for name, expected in [('SDL2.dll',sdl_ok),('gamecontrollerdb.txt',(pins['database']['sha256'],))]:
        path=exe.parent/name
        if not path.is_file() or digest(path) not in expected:
            raise ValueError('Controller dependency missing or changed: '+str(path)+'. Run scripts/stage_controllers.py for this build directory, or select --xinput-only.')
    return {'PUNISHER_SDL_CONTROLLERS':'1','PUNISHER_CONTROLLER_DIR':str(exe.parent.resolve())}

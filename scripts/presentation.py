"""Require the new-frame notification implementation before enabling D3D scanout."""
import hashlib

def event_presenter_capability(receipt,root):
    patches=list((root/'patches/xboxrecomp').glob('*-new-frame-presentation.patch'))
    return bool(len(patches)==1 and receipt.get('framework_patch_hashes',{}).get(patches[0].name)==
                hashlib.sha256(patches[0].read_bytes()).hexdigest())

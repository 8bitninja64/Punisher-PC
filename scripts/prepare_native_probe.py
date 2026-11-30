"""Specialize the pinned upstream host template without copying it into Git."""
from pathlib import Path
import hashlib
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / 'external/xboxrecomp'
OUT = ROOT / 'private/native_probe'
EXPECTED = '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3'

def main():
    # --runtime-only (release and CI builds, no disc): the game module carries the XBE's
    # SHA-256 and the runtime refuses any other (src/module/module_host.c), so the host
    # needs no disc here; the strict stubs live in the module (gen_module_glue.py).
    runtime_only = '--runtime-only' in sys.argv
    xbe = ROOT / 'private/extracted/default.xbe'
    if not runtime_only and hashlib.sha256(xbe.read_bytes()).hexdigest() != EXPECTED:
        raise ValueError('unsupported XBE: rerun feasibility analysis before adapting this probe')
    OUT.mkdir(parents=True, exist_ok=True)
    source = (SDK / 'templates/new-game/src/main.c').read_text(encoding='utf-8')
    source = re.sub(r'^#define YOUR_GAME_ENTRY_POINT.*$', '#define YOUR_GAME_ENTRY_POINT 0x001CAF64', source, flags=re.M)
    source = re.sub(r'^#define YOUR_GAME_XBE_PATH.*$', '#define YOUR_GAME_XBE_PATH "private/extracted/default.xbe"', source, flags=re.M)
    source = re.sub(r'^#define YOUR_GAME_DIR.*$', '#define YOUR_GAME_DIR "private/extracted"', source, flags=re.M)
    source = source.replace('YOUR_GAME_NAME', 'The Punisher feasibility probe')
    source = source.replace('SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME',
                            'SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_LOAD_LINES')
    source = source.replace('    xbox_kernel_bridge_init();',
                            '    xbox_kernel_bridge_init();\n'
                            '    { extern void xbox_OhciInit(void); xbox_OhciInit(); }')
    source = source.replace('    xbox_WatchdogStart();',
                            '    xbox_WatchdogStart();\n'
                            '    { extern void probe_diagnostics_start(void); probe_diagnostics_start(); }')
    source = source.replace('    /* Step 2: Initialize Xbox memory layout */',
                            '    { extern void probe_graphics_init(void); probe_graphics_init(); }\n'
                            '    { extern void probe_renderer_init(void); probe_renderer_init(); }\n'
                            '    /* Step 2: Initialize Xbox memory layout */')
    # Capture native state before reading guest TLS or walking a possibly
    # corrupted guest stack. A TLS fault must not lose its dump in diagnostics.
    crash_anchor = '        fprintf(stderr, "[CRASH] Access violation'
    if source.count(crash_anchor) != 1:
        raise ValueError('upstream crash diagnostic anchor changed')
    source = source.replace(crash_anchor,
                            '        { extern void probe_native_crash(EXCEPTION_POINTERS *); probe_native_crash(ep); }\n'
                            + crash_anchor)
    # Optional uncensor switches act on the mapped retail .data before the
    # title runs. The XBE hash gate above is what makes the fixed VA valid.
    memory_anchor = '    g_xbox_mem_offset = xbox_GetMemoryOffset();\n'
    if source.count(memory_anchor) != 1:
        raise ValueError('upstream memory-offset anchor changed')
    source = source.replace(memory_anchor, memory_anchor +
                            '    { extern int punisher_env_kill_color_apply(unsigned char *, size_t);\n'
                            '      punisher_env_kill_color_apply((unsigned char *)g_xbox_mem_offset, xbox_GetMappedSize()); }\n'
                            '    { extern int punisher_asset_overlay_install(void); punisher_asset_overlay_install(); }\n'
                            '    { extern void punisher_f1_menu_install(void); punisher_f1_menu_install(); }\n')
    # Dedicated private save path, never the supplied PC installation.
    source = source.replace('xbox_path_init(YOUR_GAME_DIR, NULL);', 'xbox_path_init(YOUR_GAME_DIR, getenv("PUNISHER_SAVE_DIR") ? getenv("PUNISHER_SAVE_DIR") : "private/saves");')
    (OUT / 'main.c').write_text(source, encoding='utf-8')
    stubs = ROOT / 'private/generated/xboxrecomp/recomp_stubs_unresolved.c'
    if runtime_only and not stubs.exists():
        (OUT / 'UPSTREAM_LICENSE').write_bytes((SDK / 'LICENSE').read_bytes())
        print('Prepared the native host for a runtime-only build (no disc)')
        return
    if not stubs.exists():
        raise ValueError('code generation must finish before preparing the probe')
    names = re.findall(r'^void (sub_[0-9A-Fa-f]+)\(void\)', stubs.read_text(), re.M)
    strict = '#include <stdio.h>\n#include <stdlib.h>\n'
    for name in names:
        strict += f'void {name}(void) {{ fputs("[UNRESOLVED] {name}\\n", stderr); fflush(stderr); exit(90); }}\n'
    (OUT / 'strict_stubs.c').write_text(strict, encoding='utf-8')
    (OUT / 'UPSTREAM_LICENSE').write_bytes((SDK / 'LICENSE').read_bytes())
    print('Prepared hash-gated native host probe from pinned upstream template')

if __name__ == '__main__':
    main()

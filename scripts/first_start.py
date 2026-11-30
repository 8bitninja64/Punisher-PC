"""First start: build the game module from the player's disc when it is missing.

Shared by scripts/play_native.py and scripts/play_native_linux.py (Tenchu Z / Blitz model,
docs/RELEASE_MODEL_TENCHU.md). The runtime contains no game code; when the module or the
extracted disc is missing, the launcher asks for the disc image once and runs
scripts/make_module.py, which translates and compiles it with the bundled-or-downloaded Zig.

The disc image is found, in order: --iso, the path remembered from last time
(private/disc.json), the ISO in the project folder, then a file chooser (Windows dialog;
Linux zenity or kdialog) when a display is available.
"""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REMEMBERED = ROOT / 'private/disc.json'
DEFAULT_ISO = ROOT / 'Punisher, The (USA).iso'


def _choose_file():
    title = 'Choose your The Punisher (USA) Xbox disc image (.iso)'
    if sys.platform == 'win32':
        # The Windows file dialog through PowerShell: the bundled Python has no tkinter.
        script = ('Add-Type -AssemblyName System.Windows.Forms;'
                  '$d = New-Object System.Windows.Forms.OpenFileDialog;'
                  f"$d.Title = '{title}';"
                  "$d.Filter = 'Disc image (*.iso)|*.iso|All files (*.*)|*.*';"
                  "if ($d.ShowDialog() -eq 'OK') { $d.FileName }")
        try:
            r = subprocess.run(['powershell.exe', '-NoProfile', '-STA', '-Command', script],
                               capture_output=True, text=True, timeout=3600)
        except (OSError, subprocess.TimeoutExpired):
            return None
        return Path(r.stdout.strip()) if r.stdout.strip() else None
    if not (os.environ.get('DISPLAY') or os.environ.get('WAYLAND_DISPLAY')):
        return None
    for cmd in (['zenity', '--file-selection', f'--title={title}', '--file-filter=*.iso'],
                ['kdialog', '--getopenfilename', str(Path.home()), '*.iso']):
        if shutil.which(cmd[0]):
            r = subprocess.run(cmd, capture_output=True, text=True)
            return Path(r.stdout.strip()) if r.returncode == 0 and r.stdout.strip() else None
    return None


def find_iso(given=None):
    if given:
        return Path(given).resolve()
    if REMEMBERED.is_file():
        p = Path(json.loads(REMEMBERED.read_text()).get('iso', ''))
        if p.is_file():
            return p
    if DEFAULT_ISO.is_file():
        return DEFAULT_ISO
    return _choose_file()


def ensure_game_module(module, iso_arg=None, check_only=False):
    """Make sure `module` and the extracted disc exist; build them if not.
    Returns True when the module was (re)built now."""
    extracted = ROOT / 'private/extracted/default.xbe'
    if module.is_file() and extracted.is_file():
        return False
    if check_only:
        raise SystemExit('The game module is not built yet: start the launcher without --check, '
                         'or run scripts/make_module.py --iso YOUR.iso')
    iso = find_iso(iso_arg)
    if not iso or not iso.is_file():
        raise SystemExit('First start: pass your disc image with --iso "PATH/Punisher, The (USA).iso"')
    REMEMBERED.parent.mkdir(parents=True, exist_ok=True)
    REMEMBERED.write_text(json.dumps({'iso': str(iso)}, indent=1))
    print(f'First start: building the game from {iso.name}. This takes a few minutes, once.', flush=True)
    r = subprocess.run([sys.executable, str(ROOT / 'scripts/make_module.py'), '--iso', str(iso),
                        '--out', str(module)], cwd=ROOT)
    if r.returncode:
        raise SystemExit('Building the game module failed; the log is in private/test_evidence/setup/module_build.log')
    return True

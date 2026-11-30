"""Build the uncensor asset overlay from the user's own Xbox ISO only.

Usage: python tools/uncensor_candidate/make_overlay.py [--iso PATH] --out NEW_DIR

Reads data/tables.vpp directly from the ISO (read-only), checks it is the
retail archive this recipe was audited on, applies the env_kills.tbl blood
recipe (port_env_kills.py), repacks with vpp_pack.py and checks the result
against pinned hashes, so every user gets the identical overlay. It writes
NEW_DIR/tables.vpp and NEW_DIR/overlay.json. No PC installation, gore patch
download or other file is needed.
"""
from pathlib import Path
import argparse
import hashlib
import json
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tools.xiso.xdvdfs import Xiso, SECTOR  # noqa: E402
import vpp_inspect  # noqa: E402
import vpp_pack  # noqa: E402
import port_env_kills  # noqa: E402

DEFAULT_ISO = ROOT / 'Punisher, The (USA).iso'
RETAIL_TABLES_VPP = '4ca7ae0352a6cbddad7a59aed6907f1936dd3a72f440be6c5ddc139f3752b1b0'
RETAIL_ENV_KILLS = '9cd535a1c1f6b724a4c04f95c627daeaac0bdedb08d64ef5c0bf828e21952034'
PATCHED_ENV_KILLS = '5da14c2cd0c1e3fbcb5261e8bf8c443bb06579be245d6cbd753ac71e41e4810f'
PATCHED_TABLES_VPP = 'f9079cce552dc92a2747eaa586091574721376a48a84520daa19686df96f7da8'


def sha(b):
    return hashlib.sha256(b).hexdigest()


def read_iso_file(iso_path, wanted):
    with Xiso(iso_path) as iso, Path(iso_path).open('rb') as image:
        for directory, entry in iso.walk():
            if (Path(directory) / entry.name).as_posix().lower() == wanted:
                image.seek(iso.base + entry.sector * SECTOR)
                data = image.read(entry.size)
                if len(data) != entry.size:
                    raise ValueError('truncated ISO entry')
                return data
    raise FileNotFoundError(wanted)


def build(tables):
    if sha(tables) != RETAIL_TABLES_VPP:
        raise ValueError('tables.vpp is not the audited retail archive (wrong disc or region?)')
    vpp_pack.selftest(tables)
    entry = next(e for e in vpp_inspect.index(tables)['entries'] if e['name'].lower() == 'env_kills.tbl')
    table = vpp_inspect.read_entry(tables, entry)
    if sha(table) != RETAIL_ENV_KILLS:
        raise ValueError('env_kills.tbl differs from the audited retail table')
    patched, report = port_env_kills.port(table)
    if sha(patched) != PATCHED_ENV_KILLS:
        raise ValueError('recipe output differs from the pinned table')
    out = vpp_pack.repack(tables, {entry['name']: patched})
    vpp_pack.verify(tables, out, {entry['name']: patched})
    if sha(out) != PATCHED_TABLES_VPP:
        raise ValueError('repacked archive differs from the pinned overlay')
    return out, report


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--iso', type=Path, default=DEFAULT_ISO)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    if a.out.exists():
        raise SystemExit('--out must be a new directory')
    out, report = build(read_iso_file(a.iso, 'data/tables.vpp'))
    a.out.mkdir(parents=True)
    (a.out / 'tables.vpp').write_bytes(out)
    (a.out / 'overlay.json').write_text(json.dumps(dict(
        source='data/tables.vpp from ' + a.iso.name, retail_sha256=RETAIL_TABLES_VPP,
        tables_vpp_sha256=PATCHED_TABLES_VPP, env_kills_sha256=PATCHED_ENV_KILLS,
        edits=report['edits']), indent=2))
    print('overlay', a.out / 'tables.vpp', PATCHED_TABLES_VPP)


if __name__ == '__main__':
    main()

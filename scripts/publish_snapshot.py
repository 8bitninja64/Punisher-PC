"""Publish the current commit's tree to GitHub as a new commit on `github-main`.

The local `master` history is never pushed (its early commits carry identities and paths
that must stay private). Each publish makes one commit with HEAD's tree, parented on the
last published commit, under the noreply identity, after these checks:
  - the working tree's HEAD is committed (only committed files are published);
  - no file path under private/, external/, build/ and no disc or binary file types;
  - no line matches the local deny-list `private/publish_denylist.txt` (one literal per
    line, case-insensitive; the file is git-ignored and never published), checked in
    file contents, paths and the commit message.

    python scripts/publish_snapshot.py -m "summary of the change" [--dry-run]
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BRANCH = 'github-main'
IDENTITY = {'GIT_AUTHOR_NAME': '8bitninja64', 'GIT_AUTHOR_EMAIL': '8bitninja64@users.noreply.github.com',
            'GIT_COMMITTER_NAME': '8bitninja64', 'GIT_COMMITTER_EMAIL': '8bitninja64@users.noreply.github.com'}
BLOCKED_PATH = re.compile(r'^(private|external|build)/|\.(iso|ISO|xbe|XBE|xbx|vpp|dll|exe|so|pdb|lib|zip|7z)$')


def git(*args, env=None, text=True):
    import os
    full = dict(os.environ, **(env or {}))
    return subprocess.run(['git', *args], cwd=ROOT, check=True, capture_output=True, text=text, env=full).stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-m', '--message', required=True)
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    deny_file = ROOT / 'private/publish_denylist.txt'
    if not deny_file.is_file():
        raise SystemExit(f'missing {deny_file} (one private literal per line)')
    deny = [line.strip() for line in deny_file.read_text(encoding='utf-8').splitlines() if line.strip()]
    if not deny:
        raise SystemExit('deny-list is empty')
    tree = git('rev-parse', 'HEAD^{tree}').strip()
    paths = git('ls-tree', '-r', '--name-only', 'HEAD').splitlines()
    problems = [p for p in paths if BLOCKED_PATH.search(p)]
    pattern = '|'.join(re.escape(d) for d in deny)
    hits = subprocess.run(['git', 'grep', '-l', '-i', '-E', pattern, 'HEAD', '--', '.'], cwd=ROOT,
                          capture_output=True, text=True)
    problems += [h for h in hits.stdout.splitlines() if h]
    problems += [p for p in paths if re.search(pattern, p, re.I)]
    if re.search(pattern, a.message, re.I):
        problems.append('commit message')
    if problems:
        raise SystemExit('refusing to publish; blocked or private content in:\n  ' + '\n  '.join(problems))
    parent = git('rev-parse', BRANCH).strip()
    if git('rev-parse', parent + '^{tree}').strip() == tree:
        print('nothing new to publish')
        return 0
    message = a.message.rstrip() + '\n\nCo-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>\n'
    if a.dry_run:
        print(f'checks passed; would publish tree {tree[:12]} on {parent[:12]}')
        return 0
    commit = git('commit-tree', tree, '-p', parent, '-m', message, env=IDENTITY).strip()
    git('update-ref', f'refs/heads/{BRANCH}', commit, parent)
    subprocess.run(['git', 'push', 'origin', f'{BRANCH}:main'], cwd=ROOT, check=True)
    print(f'published {commit[:12]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())

"""Port the gore patch 3.7 blood edits onto the Xbox env_kills.tbl.

Usage: python tools/uncensor_candidate/port_env_kills.py XBOX_TBL OUT_TBL [--crosscheck PC_TBL GORE_TBL]

Only the Xbox table (from the user's own disc) is required: the edits are an
audited recipe kept in this file. The gore patch was written against the PC
table, which differs from the Xbox one, so its file is never copied.

1. Developer cross-check only (--crosscheck): the PC -> gore difference is
   recomputed per $Group on whitespace-normalised lines and must equal
   EXPECTED_PC_DELTA, which records what the recipe was derived from.
2. Each edit is applied to the matching Xbox $Group by anchored line edits.
   Every anchor must occur exactly once in that group.
3. PC-only fixes the Xbox table already has (Mortuary Casket line split,
   Drugboat Forklift camera trigger) are checked, not applied.
4. The piano's `blood_hit_0` effect is not defined in the Xbox effects.tbl; the
   Xbox `blood_hit_1` uses the same blood_large VFX and is used instead.
5. Optionally (default) the output keeps the original byte length by removing
   the same number of trailing spaces/tabs at line ends outside the edited
   groups, so the archive layout and any fixed-size reader stay unchanged.

Writes OUT_TBL and OUT_TBL.json (edit report). Inputs are only read.
"""
from pathlib import Path
import difflib
import hashlib
import json
import re
import sys

RAILS = ['DClub Railing', 'Zoo Railing', 'Zoo Railing 2',
         'Harbor Railing', 'Harbor Railing 2', 'Harbor Railing 3']
FLAGS_OLD = '+DamageFlags: ( "rag_doll" "no_physics_before_ragdoll" "no_blood" )'
FLAGS_NEW = '+DamageFlags: ( "rag_doll" "no_physics_before_ragdoll" )'
POS = '+EffectPos: "head"'
DEATH = '+EffectDeath: "blood_area2"'

# PC -> gore delta per group, as (deleted lines, inserted lines), normalised.
EXPECTED_PC_DELTA = {
    **{g: [([], [POS, DEATH]), ([FLAGS_OLD], [FLAGS_NEW])] for g in RAILS},
    'Mortuary Casket': [(['+EffectPos: "head" +Acceleration: 120'], [POS, '+Acceleration: 120'])],
    'Mortuary Piano': [(['+EffectDamage: "env_kill_cskt_hit"'], ['+EffectDamage: "blood_hit_0"', POS])],
    'Drugboat Forklift': [(
        ['+Action: "int_amove_impact_1" "pnsh_fork_hit.rfa" +Trigger: "camera1" 0 +Trigger: "camera1" 67'],
        ['+Action: "int_amove_impact_1" "pnsh_fork_hit.rfa" +Trigger: "camera1" 1 +Trigger: "camera1" 67'])],
}


def norm(line):
    return ' '.join(line.split())


def groups(lines):
    """Map group name -> (start, end) line range; the range starts at $Group."""
    starts = [(i, re.match(r'\$Group:\s*"([^"]*)"', l).group(1))
              for i, l in enumerate(lines) if l.startswith('$Group:')]
    out = {}
    for k, (i, name) in enumerate(starts):
        if name in out:
            raise ValueError(f'duplicate group {name}')
        out[name] = (i, starts[k + 1][0] if k + 1 < len(starts) else len(lines))
    return out


def text_lines(data):
    s = data.decode('latin-1')
    nl = '\r\n' if '\r\n' in s else '\n'
    return s.split(nl), nl


def pc_delta(pc, gore):
    gp, gg = groups(pc), groups(gore)
    if set(gp) != set(gg):
        raise ValueError('gore patch adds or removes groups')
    delta = {}
    for name, (a, b) in gp.items():
        x = [norm(l) for l in pc[a:b]]
        y = [norm(l) for l in gore[gg[name][0]:gg[name][1]]]
        ops = [(x[i1:i2], y[j1:j2]) for t, i1, i2, j1, j2 in
               difflib.SequenceMatcher(None, x, y, autojunk=False).get_opcodes() if t != 'equal']
        if ops:
            delta[name] = ops
    return delta


def find_one(lines, a, b, want):
    hits = [i for i in range(a, b) if norm(lines[i]) == want]
    if len(hits) != 1:
        raise ValueError(f'{want!r}: {len(hits)} matches in lines {a}-{b}')
    return hits[0]


def crosscheck(pc, gore):
    """Developer check that the recipe matches the supplied PC gore patch."""
    if pc_delta(text_lines(pc)[0], text_lines(gore)[0]) != EXPECTED_PC_DELTA:
        raise ValueError('gore patch delta differs from the audited edit list')
    return True


# One hunk per damage line edited for the historical Xbox patch: punch 3, face 1.
HISTORICAL_HUNKS = 4


def port(xbox, keep_size=True):
    xl, nl = text_lines(xbox)
    g = groups(xl)
    edits = []
    # Work bottom-up so earlier line numbers stay valid.
    plan = []
    for name in RAILS:
        a, b = g[name]
        i = find_one(xl, a, b, FLAGS_OLD)
        d = find_one(xl, a, b, '+Damage1: 10000')
        plan.append((i, 'replace', xl[i].replace(' "no_blood"', ''), name, 'remove no_blood'))
        plan.append((d, 'insert', ['+EffectPos:       "head"', '+EffectDeath:  "blood_area2"'], name,
                     'add head blood_area2 death effect'))
        if any(norm(xl[k]).startswith(('+EffectPos:', '+EffectDeath:')) for k in range(a, d)):
            raise ValueError(f'{name} already has group effects')
    a, b = g['Mortuary Piano']
    i = find_one(xl, a, b, '+EffectDamage: "env_kill_cskt_hit"')
    plan.append((i, 'replace', xl[i].replace('"env_kill_cskt_hit"', '"blood_hit_1"'), 'Mortuary Piano',
                 'lid hit effect blood_hit_1 (Xbox has no blood_hit_0; same blood_large VFX)'))
    plan.append((i + 1, 'insert', ['  +EffectPos:       "head"'], 'Mortuary Piano', 'hit effect at head'))
    # Historical Xbox "Punisher Uncensored Patch" v2.0 (XboxScene forums):
    # blood in the punch and face-smash interrogations. Its exact demo values
    # are not available, so this re-enables what the retail table already
    # defines but switches off: the punch group's "no_blood" damage flags,
    # and the +Decal both groups declare but never use (the table header says
    # a decal needs "use_decal"; Harbor Display Case shows it commented out).
    for name, drop_no_blood in (('int analog punch', True), ('int analog face', False)):
        a, b = g[name]
        if not any(norm(xl[k]).startswith('+Decal:') for k in range(a, b)):
            raise ValueError(f'{name} has no +Decal to enable')
        hits = [k for k in range(a, b) if norm(xl[k]).startswith('+DamageFlags:') and xl[k].lstrip().startswith('+DamageFlags')]
        if not hits:
            raise ValueError(f'{name} has no damage flags')
        for k in hits:
            line = xl[k]
            if 'use_decal' in line:
                raise ValueError(f'{name} already uses its decal')
            new = line.replace(' "no_blood"', '').replace('"no_blood"', '') if drop_no_blood else line
            if drop_no_blood and new == line:
                raise ValueError(f'{name} damage line lacks no_blood')
            close = new.rindex(')')
            new = new[:close].rstrip() + ' "use_decal" )' + new[close + 1:]
            plan.append((k, 'replace', new, name,
                         ('remove no_blood, ' if drop_no_blood else '') + 'enable the defined blood decal (historical Xbox patch v2.0)'))
    # PC-only fixes: confirm the Xbox table already has them.
    a, b = g['Mortuary Casket']
    if any(chr(13) in l or norm(l) == '+EffectPos: "head" +Acceleration: 120' for l in xl[a:b]):
        raise ValueError('Xbox casket has the PC line-join bug')
    a, b = g['Drugboat Forklift']
    find_one(xl, a, b, '+Action: "int_amove_impact_1" "pnsh_fork_hit.rfa" +Trigger: "camera1" 1 +Trigger: "camera0" 67')
    for i, kind, value, name, why in sorted(plan, key=lambda p: (p[0], p[1] == 'replace'), reverse=True):
        if kind == 'replace':
            edits.append(dict(group=name, line=i + 1, why=why, old=xl[i], new=value))
            xl[i] = value
        else:
            edits.append(dict(group=name, line=i + 1, why=why, inserted=value))
            xl[i:i] = value
    out = nl.join(xl).encode('latin-1')
    trimmed = []
    if keep_size:
        excess = len(out) - len(xbox)
        if excess < 0:
            raise ValueError('output shrank')
        protected = set()
        for name in RAILS + ['Mortuary Piano', 'int analog punch', 'int analog face']:
            a, b = groups(xl)[name]
            protected.update(range(a, b))
        for k in range(len(xl) - 1, -1, -1):
            if excess == 0:
                break
            if k in protected or '"' in xl[k][len(xl[k].rstrip(' \t')):]:
                continue
            strip = xl[k][len(xl[k].rstrip(' \t')):]
            n = min(len(strip), excess)
            if n:
                xl[k] = xl[k][:len(xl[k]) - n]
                excess -= n
                trimmed.append(dict(line=k + 1, bytes=n))
        if excess:
            raise ValueError('not enough trailing whitespace to keep the size')
        out = nl.join(xl).encode('latin-1')
        assert len(out) == len(xbox)
    # Semantic check: normalised lines differ from the Xbox input only by the edits.
    before = [norm(l) for l in text_lines(xbox)[0]]
    after = [norm(l) for l in xl]
    sem = [(before[i1:i2], after[j1:j2]) for t, i1, i2, j1, j2 in
           difflib.SequenceMatcher(None, before, after, autojunk=False).get_opcodes() if t != 'equal']
    if len(sem) != 2 * len(RAILS) + 1 + HISTORICAL_HUNKS:
        raise ValueError(f'unexpected semantic diff size {len(sem)}')
    cuts = blank_kill_camera_cuts(xl)
    if len(cuts) != KILL_CAMERA_CUTS:
        raise ValueError(f'unexpected kill camera cut count {len(cuts)}')
    out = nl.join(xl).encode('latin-1')
    if keep_size and len(out) != len(xbox):
        raise ValueError('camera blanking changed the size')
    return out, dict(edits=edits, trimmed_whitespace=trimmed, semantic_hunks=len(sem),
                     kill_camera_cuts=cuts, keep_size=keep_size)


# Historical Xbox patch v2.0: "remove the interrogation-kill censor". Every
# environmental kill's death animation (int_amove_dead) fires a "cameraN"
# trigger (almost always at frame 1) that cuts to a camera placed in the level
# for that kill (sub_00111220); in play at the Chop Shop grinder it frames the
# top of Frank's head while the victim and machine leave the screen. Without the
# cut the interrogation camera stays, facing the victim, and the player can turn
# it. The follow-up "camera-move" trigger only acts after a cut (flag
# 0x00BA7A53), so it is left as is. Each trigger is overwritten with the same
# number of spaces: no size change, other triggers on the line are untouched.
KILL_CAMERA_CUTS = 58
CAMERA_TRIGGER = re.compile(r'\+Trigger:\s*"camera[0-9]"\s*\d+')


def blank_kill_camera_cuts(xl):
    cuts, group, action = [], None, None
    for k, line in enumerate(xl):
        code = line.split('//', 1)[0]
        m = re.search(r'\$Group:\s*"([^"]+)"', code)
        if m:
            group, action = m.group(1), None
            continue
        if re.search(r'\$Skel:|\+State:', code):
            action = None
        m = re.search(r'\+Action:\s*"([^"]+)"', code)
        if m:
            action = m.group(1)
        if action != 'int_amove_dead':
            continue
        for hit in reversed(list(CAMERA_TRIGGER.finditer(code))):
            cuts.append(dict(group=group, line=k + 1, trigger=hit.group(0)))
            line = line[:hit.start()] + ' ' * (hit.end() - hit.start()) + line[hit.end():]
        xl[k] = line
    return cuts


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument('xbox', type=Path)
    ap.add_argument('out', type=Path)
    ap.add_argument('--crosscheck', nargs=2, type=Path, metavar=('PC_TBL', 'GORE_TBL'))
    a = ap.parse_args()
    if a.out.exists():
        raise SystemExit('output exists')
    data, report = port(a.xbox.read_bytes())
    report['inputs'] = {str(a.xbox): hashlib.sha256(a.xbox.read_bytes()).hexdigest()}
    if a.crosscheck:
        report['pc_delta_matches_recipe'] = crosscheck(*(p.read_bytes() for p in a.crosscheck))
        report['crosscheck_inputs'] = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in a.crosscheck}
    report['output_sha256'] = hashlib.sha256(data).hexdigest()
    a.out.write_bytes(data)
    a.out.with_name(a.out.name + '.json').write_text(json.dumps(report, indent=2))
    print(report['output_sha256'], 'crosscheck' if a.crosscheck else 'recipe only')


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
r"""attack_overlay_names.py (human 2026-12-20): the names behind the Training "Attack names" overlay
-> mod/training/attack_overlay_names_gen.h.

    py -I tools/re/attack_overlay_names.py <Nioh3 game dir> [--labels <movelabels.lua>] [--out mod/training/attack_overlay_names_gen.h]

1. Skill names, from the game's own files (read-only, tools/n3lfm.py):
   - skill table /BD/055B66... (skill_names.py): skill id -> English name (983 of 1191 rows on 3.0.2);
   - live skill table /3B/9BC04AB2... (arts_unlock_list.py): which skills are martial arts (+0x2C arts slot 1..63, +0xAC weapon type != -1)
     and which are Transformed Arts (learned from a Martial Arts Guide). A Transformed Art row has no name of its own ("SKILL NAME DUMMY"):
     its base art is the live row's u16 +0x24 and its kind word ("Wind", "Impact", "Lightning" ...) is the /BD row's text id at +0x28
     (u32 index 10), so it is shown as "<base art>: <kind>".
   The player's current move carries the skill id in its action row (R+0xDC, the style meter's SmSkillWord, proven live).
2. Basic moves (no skill word: Quick / Strong strings, plunges, dashes...): labels per weapon move table by row id from
   Bonhomme's Nioh 3 Skill Mod v2.4 (scripts/movelabels.lua, his hand-made labels - credit: Bonhomme, used with his permission). Optional: without --labels the
   overlay names basic moves "<weapon> move 0xID". Rows whose label is a note rather than a move ("wep disappear", "anim ...",
   "router ...") are left out. Used with Bonhomme's permission (2026-12-20); the generated header is shipped.
   The weapon of a table: the u32 at +0xF0 of its first low-stance idle row (anim u16 +0x20 == 0xFA0; Ninja tables: 0x7D0) - the hashes
   are Bonhomme's (N3.WEAPONS in items/1.enable.lua), as is the row signature used to find a table's ends (N3.SIG, 0x150-byte rows).
"""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import n3lfm  # noqa: E402
import skill_names  # noqa: E402
import arts_unlock_list  # noqa: E402

KIND_MA, KIND_TA, KIND_SKILL = 1, 2, 3

# Bonhomme's weapon table hashes (row +0xF0 of the first 0xFA0 / 0x7D0 idle row) and his display names.
WEAPONS = [
    (0xDA7C65C5, 'spear', 'Spear'), (0x987020A5, 'sword', 'Sword'), (0xA4509645, 'switchglaive', 'Switchglaive'),
    (0x004606A1, 'dual_swords', 'Dual Swords'), (0x95689C83, 'axe', 'Axe'), (0x76E0C9D1, 'odachi', 'Odachi'),
    (0xC7131463, 'caestus', 'Caestus'), (0x7B1EFE85, 'hoko_shield', 'Hoko and Shield'),
    (0xA0F7A047, 'ninja_sword', 'Ninja Sword'), (0x505F05B9, 'ninja_dual_swords', 'Ninja Dual Swords'),
    (0x8AF39EC7, 'kusarigama', 'Kusarigama'), (0xB817D9D7, 'tonfa', 'Tonfa'), (0xD7B46C79, 'hatchets', 'Hatchets'),
    (0xC992BCE9, 'splitstaff', 'Splitstaff'), (0xC0D63895, 'talons', 'Talons'), (0x73D3DC27, 'ninja_hoko_shield', 'Ninja Hoko and Shield'),
]
GENERAL = ['general_samurai', 'general_ninja', 'common']  # the shared tables (sheathed, moving, seals): looked up in this order
# Bonhomme's N3.SIG: bytes that are the same in every row of a move table (>= 80 % must match).
SIG = {0x8: 0x00, 0xF: 0xFF, 0x13: 0x00, 0x18: 0x00, 0x26: 0xFF, 0x27: 0xFF, 0x38: 0x00, 0x39: 0x00, 0x3A: 0x00, 0x3B: 0x00, 0x43: 0x00,
       0x5B: 0x00, 0x61: 0x00, 0x67: 0x00, 0x6D: 0x00, 0x73: 0x00, 0x8B: 0x00, 0x91: 0x00, 0x97: 0x00, 0x98: 0xFF, 0x99: 0xFF, 0x9D: 0x00,
       0xA3: 0x00, 0xA9: 0x00, 0xAF: 0x00, 0xB5: 0x00, 0xB6: 0xFF, 0xB7: 0xFF, 0xB8: 0xFF, 0xB9: 0xFF, 0xBA: 0x00, 0xBB: 0x00, 0xBC: 0xFF,
       0xBD: 0xFF, 0xC1: 0x00, 0xC7: 0x00, 0xCD: 0x00, 0xD0: 0xFF, 0xD1: 0xFF, 0xD2: 0x00, 0xD3: 0x00, 0xD4: 0xFF, 0xD5: 0xFF, 0xD6: 0xFF,
       0xD7: 0xFF, 0xD8: 0x00, 0xD9: 0x00, 0xDA: 0xFF, 0xDB: 0xFF, 0xE3: 0x00, 0xE6: 0x01, 0xE7: 0x00, 0xF6: 0x00, 0xF7: 0x00, 0x104: 0x00,
       0x105: 0x00, 0x106: 0x00, 0x10C: 0x00, 0x10D: 0x00, 0x112: 0x00, 0x116: 0x00, 0x128: 0x00, 0x129: 0x00, 0x12A: 0x00, 0x12B: 0x00,
       0x12C: 0x00, 0x12D: 0x00, 0x12E: 0x00, 0x12F: 0x00, 0x133: 0x00, 0x139: 0x00, 0x13E: 0x00, 0x13F: 0x00, 0x144: 0x00, 0x145: 0x00,
       0x14A: 0x00, 0x14B: 0x00, 0x14E: 0x00, 0x14F: 0x00}
JUNK = re.compile(r'wep disappear|^nothing|^anim |^router|condition|^\d+ ms$|^\?$|no wep', re.I)
ASCII = {'\u2019': "'", '\u2018': "'", '\u201c': '"', '\u201d': '"', '\u2013': '-', '\u2014': '-', '\u014d': 'o', '\u016b': 'u',
         '\u014c': 'O', '\u016a': 'U', '\u0101': 'a', '\u0113': 'e', '\u012b': 'i', '\u2026': '...', '\u00a0': ' '}
NAME_MAX = 40
# Shared rows (ids below 0x6000) are the same row in every weapon table, but Bonhomme labelled them per sheet and the sheets disagree
# (0x0468 = "falling" / "Recovery to idle (Mid)" / "Aerial Strong" / "start plunge aerial"): only a label every sheet that has the row
# agrees on is used for another weapon's table (k_ao_shared); these are fixed by hand from the user's own logs (human 2026-12-20:
# 0x0468 opens a hit window after the jump rows when Strong is pressed in the air, then the plunge rows run, with every weapon).
SHARED_FIX = {0x0468: 'Aerial Strong'}


def ascii_name(s):
    s = ''.join(ASCII.get(ch, ch) for ch in s)
    s = ''.join(ch for ch in s if 32 <= ord(ch) <= 126)
    return re.sub(r'\s+', ' ', s).strip()


def clean_label(s):
    s = ascii_name(s)
    if not s or JUNK.search(s):
        return None
    s = s.split('; ')[0]
    s = re.sub(r'\s*\(animation [0-9A-Fa-f]+\)', '', s)
    s = re.sub(r'\s*\?+$', '', s).strip()
    s = re.sub(r'\.\.\.$', '', s).strip()
    if not s:
        return None
    s = s[0].upper() + s[1:]
    return s[:NAME_MAX].rstrip()


def c_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def skill_list(game):
    lfm = n3lfm.Lfm(game)
    bd = lfm.get(skill_names.SKILL_PATH)
    live = lfm.get(arts_unlock_list.LIVE)
    en = skill_names.english(lfm)
    names, kindword = {}, {}
    for i, sid, nid, _ in skill_names.skill_rows(bd):
        names[sid & 0xFFFF] = en.get(nid, '')
        kindword[sid & 0xFFFF] = en.get(struct.unpack_from('<I', bd, 8 + i * 0x94 + 0x28)[0], '')
    base = {}
    for i in range(struct.unpack_from('<I', live, 4)[0]):
        b = live[8 + i * 0xC4: 8 + (i + 1) * 0xC4]
        base[struct.unpack_from('<H', b, 0x18)[0]] = struct.unpack_from('<H', b, 0x24)[0]
    arts = {sid: tr for sid, _m, _s, _w, tr, _row, _n in arts_unlock_list.build(game)}
    # human 2026-12-20 ("purely normal weapon moves and martial arts"): a skill tied to one weapon (live row s8 +0xAC weapon type
    # 0..20; 21+ = common Samurai / Ninja / all, 25 Ninjutsu, 26 Onmyo, -1 soul cores) is a weapon skill-tree move (Haze II,
    # Wildfire Flux ...) -> listed with the martial arts (gold). The rest stay KIND_SKILL; the overlay drops those (universal).
    wtype = {}
    for i in range(struct.unpack_from('<I', live, 4)[0]):
        b = live[8 + i * 0xC4: 8 + (i + 1) * 0xC4]
        wtype.setdefault(struct.unpack_from('<H', b, 0x18)[0], struct.unpack_from('<b', b, 0xAC)[0])
    out = {}
    for sid, name in names.items():
        if not sid:
            continue
        good = name and name != 'SKILL NAME DUMMY' and 'UNUSED' not in name
        if sid in arts and arts[sid]:
            b = base.get(sid, 0)
            bn = names.get(b, '') if b else ''
            kw = kindword.get(sid, '')
            if bn and bn != 'SKILL NAME DUMMY':
                nm = bn + (': ' + kw if kw else ' (Transformed)')
            elif good:
                nm = name
            else:
                continue
            out[sid] = (KIND_TA, ascii_name(nm)[:NAME_MAX])
        elif good:
            # human 2026-12-20 "stance switch skills for Frost Moon should stay": the Frost Moon / Morning Moon stance-switch attacks
            # are common Samurai rows (type 21, e.g. 0x7D1E Rising Frost Moon) but they are attacks, so they stay listed too.
            weapon = 0 <= wtype.get(sid, -1) <= 20 or 'Frost Moon' in name or 'Morning Moon' in name
            out[sid] = (KIND_MA if sid in arts or weapon else KIND_SKILL, ascii_name(name)[:NAME_MAX])
    return out


def parse_labels(path):
    tabs, cur = {}, None
    with open(path, encoding='utf-8') as f:
        for line in f:
            m = re.match(r'^  ([a-z_]+) = \{\s*$', line)
            if m:
                cur = m.group(1)
                tabs[cur] = {}
                continue
            if line.startswith('  _'):
                cur = None
            m = re.match(r'^    \[0x([0-9A-Fa-f]+)\] = "(.*)",\s*$', line)
            if m and cur:
                s = clean_label(m.group(2).replace('\\"', '"').replace("\\'", "'"))
                rid = int(m.group(1), 16)
                if s and rid <= 0xFFFF:  # ids above 16 bits are his variant keys, not game rows
                    tabs[cur][rid] = s
    return tabs


STEP1 = re.compile(r'^(?:.* )?(?:Quick|Strong) 1$')


def inherit_press_rows(tabs):
    """human 2026-12-20: Switch Glaive 0x61CC (the Mid light's hit row) showed a bare id when it came straight out of Switch Stance.
    Bonhomme labels the row where a press STARTS the first strike of a string (0x61CB "Mid Quick 1", no hit window) and often leaves
    the hit row right after it (row + 1) unlabelled; some sheets label both (0x6238 / 0x6239 "Low Quick 1"). Only the first strike of a
    string has such a press row (later steps chain straight into their hit row), so: an unlabelled weapon row whose row - 1 carries a
    "<X> Quick|Strong 1" label, and whose row - 2 does not carry that same label (then row - 1 is already the hit half of a labelled
    pair and row is the next step, left to the runtime step rule), takes the label. Static, so the same row has the same name whatever
    came before it (stance switch, martial art, idle). Uses the sheet's own labels only (no chaining)."""
    out = {}
    for t, rows in tabs.items():
        orig = dict(rows)
        got = []
        for rid, lab in sorted(orig.items()):
            r = rid + 1
            if rid < 0x6000 or r in orig or not STEP1.match(lab) or orig.get(rid - 1, '').lower() == lab.lower():
                continue
            rows[r] = lab
            got.append((r, lab))
        out[t] = got
    return out


DODGE = re.compile(r'(?i)\b(dodge|evade|roll|backstep)\b')
DODGE_KEEP = re.compile(r'(?i)(atk|attack|slash|heel|quick|strong)')


def fill_dodge_gaps(tabs, reach=3):
    """human 2026-12-20 "it's also showing extra no-id moves for Spear": Spear 0x6257 / 0x6258 (guard dodges, LB + A) are unlabelled rows
    between Bonhomme's "Dodge ?" rows 0x6255 and 0x6259 / 0x625A. An unlabelled weapon row whose nearest labelled rows below AND above
    (each within `reach` rows) are both dodge labels (no attack word) is a dodge too; it gets "Dodge", which the overlay never lists."""
    out = {}
    for t, rows in tabs.items():
        orig = dict(rows)
        got = []
        ids = sorted(r for r in orig if r >= 0x6000)
        for a, b in zip(ids, ids[1:]):
            if b - a < 2 or b - a > reach + 1:
                continue
            la, lb = orig[a], orig[b]
            if DODGE.search(la) and DODGE.search(lb) and not DODGE_KEEP.search(la) and not DODGE_KEEP.search(lb):
                for r in range(a + 1, b):
                    rows[r] = 'Dodge'
                    got.append(r)
        out[t] = got
    return out


# Rows no sheet names, fixed by hand from the user's own logs (inferred - see the comment of each).
WEAPON_FIX = {
    # Spear, user's 2026-12-20 23:32-23:36 log (stance not known, so no stance in the name; Bonhomme: 0x61D5 / 0x61D6 = Dash Quick /
    # Strong (Mid)): 0x63DA 834 ms, window at 15 f, pad A held (dash 0x6347 -> 0x7FF) + Y; 0x6254 900 ms, 14 f, dash 0x629B + Y;
    # 0x6253 784 ms, 6 f, dash 0x629B + X; 0x6322 800-1134 ms, 22 f, Y straight out of a dodge (0x6256).
    # 2026-12-20 23:45 log: High stance dash attacks 0x6213 (A+X, 684 ms, window 8 f) / 0x6214 (A+Y, 951-1484 ms, window 13 f),
    # out of the dash 0x629B / 0x62CC like Mid 0x61D5/0x61D6 and Low 0x6253/0x6254. Stance from the row layout: each stance block
    # starts at its Idle row (Mid 0x61A8, High 0x61E4, Low 0x6222) and Quick 1 is +0x24 in all three (0x61CC / 0x6208 / 0x6246);
    # Mid dash = +0x2D/+0x2E, High dash 0x6213/0x6214 = +0x2F/+0x30 (High block), Low 0x6253/0x6254 = +0x31/+0x32 (Low block,
    # after Low Quick 5 / Strong 2). 0x621F: pad A alone, hit window at frame 0 (the guard-dodge class), High block -> Dodge (hidden).
    'spear': {0x63DA: 'Dash Strong', 0x61D5: 'Mid Dash Quick', 0x61D6: 'Mid Dash Strong', 0x6213: 'High Dash Quick',
              0x6214: 'High Dash Strong', 0x6253: 'Low Dash Quick', 0x6254: 'Low Dash Strong', 0x621F: 'Dodge',
              0x6322: 'Dodge Strong',
              # 2026-12-21 00:02-00:04 log: 0x62AD X straight out of a dodge (0x6256 Low block / 0x61D8 Mid block), window 22 f -> Dodge Quick
              # (pair of 0x6322); 0x63A0 / 0x63A5 attacks out of the High dodges 0x6219 / 0x621A / 0x621F, window 15 f, 0x63A5 pad Y ->
              # High Dodge Quick / High Dodge Strong (0x63A0's button not logged: inferred from the pair). 0x6219 / 0x621A: High dodges
              # (window at frame 0) -> Dodge (hidden).
              0x62AD: 'Dodge Quick', 0x63A0: 'High Dodge Quick', 0x63A5: 'High Dodge Strong', 0x6219: 'Dodge', 0x621A: 'Dodge'},
}


def render(skills, tabs):
    L = ['// GENERATED by tools/re/attack_overlay_names.py - do not edit by hand.',
         '// Skill names: the game\'s own skill tables (English). Basic move labels: Bonhomme\'s Nioh 3 Skill Mod v2.4 movelabels.lua',
         '// (credit: Bonhomme, used with his permission), generated from the user\'s own download; weapon hashes + row signature also from his mod.',
         '#pragma once', '#include <stdint.h>',
         '#define AO_K_MA %d' % KIND_MA, '#define AO_K_TA %d' % KIND_TA, '#define AO_K_SKILL %d' % KIND_SKILL,
         'typedef struct { uint16_t id; uint8_t kind; const char* name; } AoSkillName;',
         'static const AoSkillName k_ao_skills[] = {']
    for sid in sorted(skills):
        k, n = skills[sid]
        L.append('    {0x%04X, %d, %s},' % (sid, k, c_str(n)))
    L += ['};', '#define AO_SKILLS_N ((int)(sizeof(k_ao_skills) / sizeof(k_ao_skills[0])))',
          'typedef struct { uint16_t id; const char* name; } AoLabel;']
    order = [w[1] for w in WEAPONS] + GENERAL
    counts = []
    for t in order:
        rows = tabs.get(t, {})
        counts.append(len(rows))
        L.append('static const AoLabel k_ao_lab_%s[] = {' % t)
        for rid in sorted(rows):
            L.append('    {0x%04X, %s},' % (rid, c_str(rows[rid])))
        if not rows:
            L.append('    {0xFFFF, ""},')
        L.append('};')
    L.append('typedef struct { uint32_t hash; const char* name; const AoLabel* lab; int n; } AoWeapon;')
    L.append('static const AoWeapon k_ao_weapons[] = {')
    for (h, key, disp), n in zip(WEAPONS, counts):
        L.append('    {0x%08X, %s, k_ao_lab_%s, %d},' % (h, c_str(disp), key, n))
    L += ['};', '#define AO_WEAPONS_N ((int)(sizeof(k_ao_weapons) / sizeof(k_ao_weapons[0])))',
          'static const AoWeapon k_ao_general[] = {']
    for key, n in zip(GENERAL, counts[len(WEAPONS):]):
        L.append('    {0, %s, k_ao_lab_%s, %d},' % (c_str(key), key, n))
    shared = {}
    for rid in sorted({r for w in WEAPONS for r in tabs.get(w[1], {}) if r < 0x6000}):
        labs = {tabs[w[1]][rid] for w in WEAPONS if rid in tabs.get(w[1], {})}
        if len({x.lower() for x in labs}) == 1:
            shared[rid] = sorted(labs)[0]
    shared.update(SHARED_FIX)
    L += ['};', '#define AO_GENERAL_N ((int)(sizeof(k_ao_general) / sizeof(k_ao_general[0])))',
          '// shared rows (< 0x6000): a label only when every weapon sheet that has the row agrees (+ SHARED_FIX)',
          'static const AoLabel k_ao_shared[] = {']
    L += ['    {0x%04X, %s},' % (rid, c_str(shared[rid])) for rid in sorted(shared)] or ['    {0xFFFF, ""},']
    L += ['};', '#define AO_SHARED_N ((int)(sizeof(k_ao_shared) / sizeof(k_ao_shared[0])))',
          'typedef struct { uint16_t off; uint8_t v; } AoSig;', 'static const AoSig k_ao_sig[] = {',
          '    ' + ', '.join('{0x%X, 0x%02X}' % (o, v) for o, v in sorted(SIG.items())),
          '};', '#define AO_SIG_N ((int)(sizeof(k_ao_sig) / sizeof(k_ao_sig[0])))', '']
    return '\n'.join(L), counts


def main(a):
    if not a or a[0].startswith('-'):
        raise SystemExit(__doc__)
    out = a[a.index('--out') + 1] if '--out' in a else None
    lab = a[a.index('--labels') + 1] if '--labels' in a else None
    skills = skill_list(a[0])
    tabs = parse_labels(lab) if lab else {}
    for t in tabs.values():  # a hand fix wins in every sheet that has the row too
        for rid, s in SHARED_FIX.items():
            if rid in t:
                t[rid] = s
    pairs = inherit_press_rows(tabs)
    gaps = fill_dodge_gaps(tabs)
    sys.stderr.write('unlabelled rows between dodge rows named Dodge (not listed): %d (%s)\n'
                     % (sum(len(v) for v in gaps.values()), ', '.join('%s %d' % (k, len(v)) for k, v in gaps.items() if v)))
    for t, fx in WEAPON_FIX.items():
        for rid, lab in fx.items():
            tabs.setdefault(t, {})[rid] = lab  # hand fix wins (adds stance to sheet labels too)
    sys.stderr.write('press-row names given to their unnamed hit rows: %d (%s)\n'
                     % (sum(len(v) for v in pairs.values()), ', '.join('%s %d' % (k, len(v)) for k, v in pairs.items() if v)))
    text, counts = render(skills, tabs)
    k = [sum(1 for v in skills.values() if v[0] == x) for x in (KIND_MA, KIND_TA, KIND_SKILL)]
    sys.stderr.write('skills named: %d (martial arts + weapon skills %d, Transformed Arts %d, universal skills (not listed) %d); basic labels: %s\n'
                     % (len(skills), k[0], k[1], k[2], ', '.join('%s %d' % (w, n) for w, n in zip([w[1] for w in WEAPONS] + GENERAL, counts))))
    if out:
        with open(out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    else:
        print(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

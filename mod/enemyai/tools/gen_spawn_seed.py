# gen_spawn_seed.py - which enemies the game itself puts at every group we can add to, and what the encounter plans know about every enemy type
# (name, base HP, role class) -> ai/spawn_seed_gen.h (data of ai/spawn_seed.h and ai/spawn_plan.h).
# usage: python3 gen_spawn_seed.py <dir with the unpacked archive_03 files> <dir with the unpacked archive_17 files> <ai folder>
# Reads elites_gen.h, deny_keys.h, spawndeny.h, adds_data_gen.h, dlc_gen.h, elite_kind_gen.h and the lists in elite.h, so run it after the other generators.
# APPEND ONLY: kSdType (numbers inside encounter codes) and kSdTable keep the order of the header that is there; new ones go to the end. The answers of a world code
# depend on everything in here: when a list or a rule changes what a code gives, raise SD_VER in spawn_seed.h.
# Placement tables: 8 byte header (u32 count at +4), rows of 312 bytes (+0 placement id, +4 key, +40 position, +98 flags), then the record names.
import sys, os, struct, re, collections
A3, A17, AI = sys.argv[1:4]; OUT = os.path.join(AI, 'spawn_seed_gen.h')
rd = lambda n: open(os.path.join(AI, n), encoding='utf-8').read()
def arr(t, name):
    i = t.index(name); i = t.index('{', t.index('=', i)); return [int(x) for x in re.findall(r'\d+', re.sub(r'/\*.*?\*/|//[^\n]*', '', t[i:t.index('};', i)]))]
el, eg, dg, kg, ag = rd('elite.h'), rd('elites_gen.h'), rd('dlc_gen.h'), rd('elite_kind_gen.h'), rd('adds_data_gen.h')
def block(t, name): i = t.index(name); return t[i:t.index('\n};', i)]
camps = [(int(a), int(b), int(c), int(d)) for a, b, c, d in re.findall(r'\{(-?\d+), (-?\d+), (\d+), (\d+), "', block(eg, 'kElCamp[EL_NCAMP]'))]
pock = [tuple(map(int, x)) for x in re.findall(r'\{(-?\d+), (-?\d+), (\d+), (\d+)\}', block(eg, 'kElPocket['))]
CAMP2 = int(re.search(r'#define EL_CAMP2 (\d+)', eg)[1]); assert len(camps) == int(re.search(r'#define EL_NCAMP (\d+)', eg)[1]) and len(pock) == int(re.search(r'#define EL_NPOCKET (\d+)', eg)[1])
kind = dict(zip(arr(dg, 'kDlcKey['), arr(dg, 'kDlcKind['))); kind.update(zip(arr(kg, 'kElKindKey['), arr(kg, 'kElKindVal[')))
for k in arr(el, 'y[21]'): kind[k] = 0
kind[367292] = 1
deny = set(arr(rd('spawndeny.h'), 'd[]')) | {int(x) for x in re.findall(r'^    (\d+)u,', rd('deny_keys.h'), re.M)}; assert len(deny) >= int(re.search(r'DENY_N (\d+)', rd('deny_keys.h'))[1]); role = dict(zip(arr(rd('elite_role_gen.h'), 'kElRoleKey['), arr(rd('elite_role_gen.h'), 'kElRoleCls['))); biwa = set(arr(rd('graves.h'), 'kGvBiwa[')); assert biwa
# text of archive_17 (English): records u32 id, u32 length, utf-16
f = [x for x in os.listdir(A17) if x.startswith('27158B1C')][0]; b = open(os.path.join(A17, f), 'rb').read(); TX = {}; p = 0
while p + 8 <= len(b):
    h, l = struct.unpack_from('<II', b, p)
    if l > 4000 or p + 8 + 2 * l > len(b): break
    TX[h] = b[p + 8:p + 8 + 2 * l].decode('utf-16le', 'ignore').rstrip('\0'); p += 8 + 2 * l
f = [x for x in os.listdir(A3) if x.startswith('C4E1CBAE')][0]; b = open(os.path.join(A3, f), 'rb').read(); HP = {}; NM = {}
for i in range((len(b) - 8) // 924):
    r = 8 + 924 * i; k, = struct.unpack_from('<I', b, r + 0x64); HP.setdefault(k, struct.unpack_from('<I', b, r + 0x18)[0]); NM.setdefault(k, TX.get(struct.unpack_from('<I', b, r + 0xA0)[0], ''))
boss = [(int(k), n) for k, n in re.findall(r'\{(\d+), \d, "([^"]*)"\}', block(eg, 'kEl[EL_N]'))]
# every type that may stand in a code
old = open(OUT, encoding='utf-8').read() if os.path.exists(OUT) else ''
T = [int(x) for x in re.findall(r'\{(\d+), [012], "', block(old, 'kSdType['))] if old else []
TB = [int(x, 16) for x in re.findall(r'0x[0-9A-F]{8}', block(old, 'kSdTable['))] if old else []
cand = [k for k, _ in boss] + arr(ag, 'kAdChar[') + arr(eg, 'kElBaseTy[') + arr(dg, 'kDlcKey[') + [k for n in ('kElNinja[', 'kElMage[', 'kElAlch[', 'kElDlcH1[', 'kElDlcH2[', 'kElDlcY[') for k in arr(el, n + 'EL_')]
bk = {k for k, _ in boss}; names = dict(boss)
for k in cand:
    if k and k not in T and k not in deny and k not in biwa and (k in bk or kind.get(k, 2) != 2): T.append(k)
assert len(T) < 512, len(T)
# no enemies by name. Not for whoever belongs to an enemy base (area id): KYOTEN is a hideout of friends and also the name of three Heian bases; MIKATA = friend, and Mikatagahara;
# KYOTEN_VILLAGE_ENEMY is the occupied village itself (2026-12-28 20:18: its three camps were in no table, each was answered for itself and three armies stood in one village)
SKIP = re.compile(r'SUNEKOSURI|CROW|NPC|COOP|NIGI|SORANAKI|SHOP|EVENT|TATSUJIN|DUEL|MASTER|CHIJIKO|KYOTEN(?!_VILLAGE_ENEMY)|MIKATA|DEAD|SUDAMA|NURIKABE|THUNDER_\d|ROLLING|BOSS(?!_ENEMY)|SHIROGARASU')
# ... and who is an enemy all the same (2026-12-28, every placement of the game looked at): the Soranaki part of the last mission, the enemies of Mikatagahara, who stand round a Scampuss, who roll barrels and rocks, four gaki of the Bakumatsu map
REAL = re.compile(r'^CH07_MAIN01_SORANAKI_|^S01_MAIN04_MIKATA_(JIGOKU_|KAPPA|ONRYO|WHITE_FIRE|STONE_ONI|UNIKYOU|MASATERU_ENEMY|MASANOBU_OTOMO)|SUNEKOSURI\d*_ENEMY|VILLAGE_SUNEKOSURI|ROLLING_(BARREL|ROCK|NOZUCHI)|GAKIEVENT')
MAPS = [('CH09', 0xEA), ('CH08_WORLD', 0x35), ('CH06_WORLD', 0xE0), ('CH06_BAKU', 0xE0), ('CH03_WORLD', 0xB1), ('CH03_HEI', 0xB1), ('HEI', 0xB1), ('CH02_WORLD_HEIAN', 0xB1), ('CH02_WORLD', 0x96)]   # map numbers as in arena_zones_gen.h; 0 = a mission of its own
TMAP = {}
P = []
# who stands there instead of a Jailer Oni (gen_jailer_swap.py, which needs the types of this header: run this, that, and this again)
JO = {int(a): int(b) for a, b in re.findall(r'\{(\d+),\d+,(\d+),\d+\}', rd('jailer_gen.h'))} if os.path.exists(os.path.join(AI, 'jailer_gen.h')) else {}
for x in sorted(os.listdir(A3)):
    b = open(os.path.join(A3, x), 'rb').read()
    if len(b) < 320: continue
    n, = struct.unpack_from('<I', b, 4)
    if not 0 < n < 5000 or 8 + n * 312 > len(b): continue
    if sum(struct.unpack_from('<I', b, 8 + 312 * i + 4)[0] in HP for i in range(n)) < 0.7 * n: continue
    nm = [s.decode('latin1') for s in b[8 + n * 312:].split(b'\0') if s]
    if len(nm) != n: continue
    q = []
    for i in range(n):
        r = 8 + 312 * i; pid, k = struct.unpack_from('<II', b, r); k = JO.get(pid, k); px, py, pz = struct.unpack_from('<3f', b, r + 0x40); w = b[r + 0x98:r + 0xA4]
        if (SKIP.search(nm[i].upper()) and not (REAL.search(nm[i].upper()) and k not in deny) and not struct.unpack_from('<H', b, r + 0x18)[0] and not nm[i].startswith('S01_MAIN04_MIKATA_ENEMY')) or not w[0] & 3 or w[4] == 0x20 or w[7] & 0x10 or HP.get(k, 99999) >= 8000 or (abs(px) < 1 and abs(pz) < 1): continue
        q.append((pid, kind.get(k, 2), px, pz, bool(re.match(r'CH09|PARALLEL_?3\d\d', nm[i])), k))
    if not q: continue
    h = int(x[:8], 16)
    if h not in TB: TB.append(h)
    P += [(TB.index(h),) + e for e in q]
    TMAP[h] = collections.Counter(next((v for a, v in MAPS if nm[i].startswith(a)), 0) for i in range(n)).most_common(1)[0][0]
assert len(TB) < 127, len(TB); assert len({p[1] for p in P}) == len(P)
G = {}; near = set()
for o in range(len(camps) + len(pock)):
    c = o < len(camps); cx, cz = (camps[o] if c else pock[o - len(camps)])[:2]; R = 3000.0 if c else 2500.0
    for i, (t, pid, kd, x, z, d2, k) in enumerate(P):
        if (x - cx) ** 2 + (z - cz) ** 2 > R * R or d2 != (c and o >= CAMP2): continue
        g = G.setdefault((t, o), [0, 0, 0, collections.Counter()]); g[0] += 1; g[1] += kd == 1; g[2] += kd == 0; g[3][k] += kd != 2; near.add(i)
BM = collections.defaultdict(dict)
for a, b, c in re.findall(r'\{(\d+),0x([0-9A-F]+),(\d+)\}', block(eg, 'kElBaseMap[EL')): BM[int(a)][int(b, 16)] = int(c)
def base(t, o):   # ElAreaOn of elite.h
    if o >= len(camps): return False
    m = TMAP.get(TB[t], 0); return (BM[o].get(m, 0) if o in BM and m in (0x96, 0xB1, 0x35, 0xE0, 0xEA) else camps[o][3]) >= 2
asc = lambda s: re.sub(r'["\\]', '', s.encode('ascii', 'ignore').decode()).strip()[:30]
# ---- what the plans know about a type: every fighter of the lists, sorted by key ----
el_ = lambda n: set(arr(el, n + 'EL_'))
NINJA, CASTER = el_('kElNinja['), el_('kElMage[') | el_('kElAlch['); DLCT = el_('kElAlch[') | el_('kElDlcH1[') | el_('kElDlcH2[') | el_('kElDlcY[') | set(arr(dg, 'kDlcKey['))
ANY = (set(arr(ag, 'kAdChar[')) | set(arr(eg, 'kElBaseTy[')) | el_('kElDlcH1[') | el_('kElDlcH2[') | el_('kElDlcY[')) & set(T)   # may come anywhere: base game add lists and the regular DLC enemies (no story variants)
HPMAX = 8000   # Gaki Chief (8800): only where he belongs, never as a plan's pick
PCLS = {'Doronyudo': 3, 'Yagyo Soldier': 3, 'Abura-sumashi': 2, 'Dweller': 0, 'One-eyed Imp': 2, 'Flying Bolt': 2}   # (the Dweller swings a pickaxe and leaps at you: a front fighter) yokai whose part in a PLAN is another than their fighting role (DLC audit 2026-12-23): two brutes, one that controls with fire and hits weakly; and by the user (2026-12-29): the imp belongs at the back, the bolt supports
SOFT = {'Itsumade', 'Karasu Tengu', 'Flying Bolt', 'Abura-sumashi'}   # never a brute or a guard: they fly, or they have the HP but not the hits (Abura-sumashi: median damage 17)
PLACED = {p[6] for p in P}   # seen in a mission table of the game: a type nobody ever placed may not even load (Fuku Kappa 569286)
PK = sorted(k for k in set(kind) | set(T) if k not in bk and k not in deny and kind.get(k, 2) != 2 and k in HP and asc(NM.get(k, '')))
PN = sorted({asc(NM[k]) for k in PK}); assert len(PN) < 255
F_ADD, F_ANY, F_NINJA, F_CASTER, F_DLC, F_SOFT = 1, 2, 4, 8, 16, 32
NEVER = {'Wild Dog'}   # user 2026-12-23: "remove wild dogs from the mix"
def flags(k):
    add = k in T and k not in deny and asc(NM[k]) not in NEVER and k not in biwa and HP[k] < HPMAX and (k in PLACED or k in NINJA or k in CASTER)   # the ninjas and casters of the lists were all spawned live
    return F_ADD * add | F_ANY * (add and k in ANY) | F_NINJA * (k in NINJA) | F_CASTER * (k in CASTER) | F_DLC * (k in DLCT) | F_SOFT * (asc(NM[k]) in SOFT)
PIX = {k: i for i, k in enumerate(PK)}
assert set(PCLS) <= set(PN)
RECIPE = ['Flying Bolt', 'Oni-bi', 'Karakasa Umbrella', 'Ippon-Datara', 'Lesser Umi-bozu', 'Yoki', 'Ubume', 'Skeleton Warrior', 'One-eyed Oni', 'One-eyed Imp', 'Kappa', 'Red Kappa', 'Fuku Kappa', 'Garappa', 'Magatsu Warrior', 'Gaki', 'Thorned Gaki', 'Tesso', 'Akaname', 'Doronyudo', 'Takurobi', 'Abura-sumashi']
for n in RECIPE: assert any(asc(NM[k]) == n and flags(k) & F_ADD for k in PK) or n in ('Red Kappa',), n   # every enemy of a signature group can be added
# FAMILIES (user 2026-12-24: "No adds should feel random and without intent or design"): who belongs together. A yokai we add shares a family with somebody of the group, or the game itself puts the two together
# (kPlMate). Every family has front fighters, quick, controlling and heavy ones, so the plans of spawn_plan.h find what a group lacks inside it.
FAMN = ['Water', 'Undead', 'Fire', 'Ice', 'Oni', 'Mountain', 'Parade', 'Vermin', 'Made']
FAM = {'Water': 'Kappa,Red Kappa,Fuku Kappa,Garappa,Lesser Umi-bozu,Nure-onna,Bakegani,Akaname,Ubume,Gamatsuki,Karakasa Umbrella', 'Undead': 'Skeleton Warrior,Magatsu Warrior,Kyokotsu,Ubume,Yagyo Soldier,Dweller,Grudge Spirit,Flying Bolt,Wheelmonk,Sentry',
       'Fire': 'Oni-bi,Wheelmonk,Red Kappa,Abura-sumashi,Takurobi,Flying Bolt,Ippon-Datara,Jailer Oni', 'Ice': 'Snowclops,Tsurara-onna,One-eyed Imp', 'Oni': 'Gaki,Gaki Chief,Thorned Gaki,Yoki,Ninja Yoki,One-eyed Oni,One-eyed Imp,Snowclops,Yasha,Enki,Shunobon,Oni-bi,Jailer Oni',
       'Mountain': 'Crucible Wasp,Yamabiko,Yamainu,Waira,Yamanba,Nozuchi,Karasu Tengu,Koroka,Konaki-Jiji,Itsumade,Sunakake-baba,Enki,Spider,Wild Dog,One-eyed Imp,Tsurara-onna,Ninja Yoki,Flying Bolt', 'Parade': 'Karakasa Umbrella,Shunobon,Mikoshi Nyudo,Wheelmonk,Takurobi,Flying Bolt,Ippon-Datara,Kyokotsu,Konaki-Jiji,One-eyed Imp,Yagyo Soldier,Biwa Boku-boku,Koroka',
       'Vermin': 'Spider,Crucible Wasp,Tesso,Akaname,Doronyudo,Dweller,Gamatsuki,Bakegani,Sunakake-baba,Nozuchi', 'Made': 'Aberrant Soldier,Doronyudo,Koroka,Sentry,Magatsu Warrior,Takurobi,Abura-sumashi,Spider'}
# soldiers fight beside their own, or beside those who would really stand with them; Outlaw, Rogue and Rebel Ronin are for hire, and a Black Knight hires them (2026-12-26: more of the DLC in the base game)
ALLY = {'Takeda Soldier': 'Rogue,Outlaw,Rebel Ronin', 'Shogunate Soldier': 'Shinsengumi Member,Yagyo Soldier', 'Shinsengumi Member': 'Shogunate Soldier', 'Rebel Ronin': 'Rebel Member,Rogue', 'Rebel Member': 'Rebel Ronin,Black Knight', 'Black Knight': 'Rebel Member', 'Kamakura Warrior': 'Outlaw,Rebel Ronin', 'Yamatai Soldier': 'Kamakura Warrior',
        'Yagyo Soldier': 'Shogunate Soldier', 'Outlaw': 'Rogue,Rebel Ronin,Black Knight', 'Rogue': 'Outlaw,Rebel Ronin,Black Knight', 'Ninja': 'Takeda Soldier,Shogunate Soldier,Rogue', 'Onmyo Mage': 'Kamakura Warrior,Takeda Soldier,Shogunate Soldier,Yamatai Soldier', 'Alchemist': 'Rebel Ronin,Rebel Member,Black Knight', 'Alchemist Soldier': 'Black Knight,Rebel Member'}
for v in list(FAM.values()) + list(ALLY.values()) + [','.join(ALLY)]: assert not set(v.split(',')) - set(PN), set(v.split(',')) - set(PN)
yok = {asc(NM[k]) for k in PK if kind[k] == 0}; assert yok <= set(','.join(FAM.values()).split(',')) | {'Gaki Chief'}, yok - set(','.join(FAM.values()).split(','))
def mates():   # two yokai the game puts together on purpose: the commonest names of a group, together at 3 places or more and at least twice as often as chance would have it
    at = collections.defaultdict(set); one = collections.defaultdict(set)
    for (t, o), v in G.items():
        s = sorted({asc(NM[PK[i]]) for i, _ in natives(t, o, v[3]) if kind[PK[i]] == 0})
        for a in s:
            one[a].add(o)
            for b_ in s: a != b_ and at[a, b_].add(o)
    N = len(set().union(*one.values())); return {(a, b_) for (a, b_), o in at.items() if len(o) >= 3 and len(o) * N >= 2 * len(one[a]) * len(one[b_])}
def bits(names): v = sum(1 << PN.index(n) for n in names); return '{0x%XULL, 0x%XULL}' % (v & (1 << 64) - 1, v >> 64)
# who stands at a group: the tables list every state of a place, so only the commonest names count, until two thirds of the placements are covered (3 names, bases 4)
def natives(t, o, c):
    out = []
    for q in (0, 1):
        by = collections.defaultdict(list)
        for k, n in c.items():
            if k in PIX and kind[k] == q: by[asc(NM[k])].append((k, n))
        tot = sum(n for v in by.values() for _, n in v); got = 0
        for i, (nm_, v) in enumerate(sorted(by.items(), key=lambda e: (-sum(n for _, n in e[1]), e[0]))):
            if i and (got * 3 >= tot * 2 or i >= (4 if base(t, o) else 3)): break
            got += sum(n for _, n in v); out += sorted((PIX[k], n) for k, n in v)
    return out
rows = sorted(G.items(), key=lambda g: (g[0][0], not base(g[0][0], g[0][1]), g[0][1]))
pids = sorted((P[i] for i in near), key=lambda p: p[1])
with open(OUT, 'w', newline='\n') as o:
    o.write('// GENERATED by mod/enemyai/tools/gen_spawn_seed.py - do not edit. What the game itself places at every group (all missions), for ai/spawn_seed.h.\n#pragma once\n#include <stdint.h>\n')
    o.write('// every enemy type a code can name: key, 0 yokai / 1 human / 2 human boss, name. APPEND ONLY: the position is the number inside an encounter code\n')
    o.write('#define SD_NTYPE %d\ntypedef struct { uint32_t key; uint8_t kind; char name[31]; } SdType;\nstatic const SdType kSdType[SD_NTYPE] = {\n' % len(T))
    for k in T: o.write('    {%d, %d, "%s"},\n' % (k, 2 if k in bk else kind[k], asc(names.get(k) or NM.get(k, ''))))
    o.write('};\n// the placement tables (one per mission or map part, first 8 digits of the file name). APPEND ONLY\n#define SD_NTABLE %d\nstatic const uint32_t kSdTable[SD_NTABLE] = {\n' % len(TB))
    for i in range(0, len(TB), 12): o.write('    ' + ', '.join('0x%08X' % t for t in TB[i:i + 12]) + ',\n')
    o.write('};\n// the map each table belongs to, 0 = a mission of its own\nstatic const uint8_t kSdTabMap[SD_NTABLE] = {' + ','.join('%d' % TMAP.get(h, 0) for h in TB) + '};\n// group (camp, or EL_NCAMP + pocket) in a table: enemies placed within its radius, humans, yokai, how many entries of kSdNat, from where; by table, bases first\n#define SD_NGROUP %d\ntypedef struct { uint16_t owner; uint8_t tab, n, h, y, nn; uint16_t nat; } SdGroup;\nstatic const SdGroup kSdGroup[SD_NGROUP] = {\n' % len(rows))
    L, NA = [], []
    for g in rows:
        a = natives(g[0][0], g[0][1], g[1][3]); assert len(a) <= 32; L.append('{%d,%d,%d,%d,%d,%d,%d}' % (g[0][1], g[0][0], min(g[1][0], 255), min(g[1][1], 255), min(g[1][2], 255), len(a), len(NA))); NA += a
    assert len(NA) < 65536
    for i in range(0, len(L), 10): o.write('    ' + ', '.join(L[i:i + 10]) + ',\n')
    o.write('};\n// who stands there: index of kPlType, how many\n#define SD_NNAT %d\ntypedef struct { uint16_t t; uint8_t n; } SdNat;\nstatic const SdNat kSdNat[SD_NNAT] = {\n' % len(NA))
    for i in range(0, len(NA), 16): o.write('    ' + ', '.join('{%d,%d}' % (t, min(n, 255)) for t, n in NA[i:i + 16]) + ',\n')
    o.write('};\n// ---- ai/spawn_plan.h: every fighter by key: base HP, name, role class (elite_role_gen.h, three yokai differ: PCLS in the generator), human, flags\nenum { PL_F_ADD = 1 /* may be added */, PL_F_ANY = 2 /* on every map */, PL_F_NINJA = 4, PL_F_CASTER = 8, PL_F_DLC = 16, PL_F_SOFT = 32 /* never a brute */ };\n#define PL_NTYPE %d\n#define PL_NNAME %d\ntypedef struct { uint32_t key; uint16_t hp; uint8_t name, cls, human, fl; } PlType;\nstatic const PlType kPlType[PL_NTYPE] = {\n' % (len(PK), len(PN)))
    L = ['{%d,%d,%d,%d,%d,%d}' % (k, min(HP[k], 65535), PN.index(asc(NM[k])), 1 if k in NINJA else 2 if k in CASTER else PCLS.get(asc(NM[k]), role.get(k, 0)) if kind[k] == 0 else role.get(k, 0), kind[k] == 1, flags(k)) for k in PK]
    for i in range(0, len(L), 10): o.write('    ' + ', '.join(L[i:i + 10]) + ',\n')
    o.write('};\nstatic const char* const kPlName[PL_NNAME] = {\n')
    for i in range(0, len(PN), 8): o.write('    ' + ', '.join('"%s"' % n for n in PN[i:i + 8]) + ',\n')
    o.write('};\n// the names, for the plans and the signature groups\nenum { ' + ', '.join('PN_%s = %d' % (re.sub(r'\W', '_', n).upper(), PN.index(n)) for n in PN) + ' };\n')
    MT = mates(); o.write('// families of the yokai: who belongs together (one bit each), and who the game itself puts together (names, 128 bits); for soldiers: who stands with whom\n#define PL_NFAM %d\nstatic const char* const kPlFamName[PL_NFAM] = {%s};\nstatic const uint16_t kPlFam[PL_NNAME] = {\n' % (len(FAMN), ', '.join('"%s"' % f for f in FAMN)))
    for n in PN: o.write('    0x%X,   // %s\n' % (sum(1 << i for i, f in enumerate(FAMN) if n in FAM[f].split(',')), n))
    o.write('};\nstatic const uint64_t kPlMate[PL_NNAME][2] = {\n'); [o.write('    %s,\n' % bits([b_ for b_ in PN if (n, b_) in MT])) for n in PN]; o.write('};\nstatic const uint64_t kPlAlly[PL_NNAME][2] = {\n'); [o.write('    %s,\n' % bits(ALLY[n].split(',') if n in ALLY else [])) for n in PN]
    o.write('};\n// their placement ids ([actor+4]), sorted: id, centimetres, table, kind (0 yokai, 1 human, 2 unknown)\n#define SD_NPID %d\ntypedef struct { uint32_t pid; int32_t x, z; uint8_t tab, kind; } SdPid;\nstatic const SdPid kSdPid[SD_NPID] = {\n' % len(pids))
    L = ['{%d,%d,%d,%d,%d}' % (p[1], round(p[3]), round(p[4]), p[0], p[2]) for p in pids]
    for i in range(0, len(L), 8): o.write('    ' + ', '.join(L[i:i + 8]) + ',\n')
    o.write('};\n')
print('%d types (%d without a name), %d tables, %d groups, %d placement ids, %d KB' % (len(T), sum(not asc(names.get(k) or NM.get(k, '')) for k in T), len(TB), len(rows), len(pids), os.path.getsize(OUT) // 1024))
nr = [k for k in PK if k not in role and k not in NINJA and k not in CASTER]; print('plan types %d, names %d, no role class: %d (%s)' % (len(PK), len(PN), len(nr), ', '.join(sorted({'%s%s' % (asc(NM[k]), '*' if flags(k) & F_ADD else '') for k in nr}))))
print('listed but never placed by the game, not used by the plans:', ', '.join('%d %s' % (k, asc(NM[k])) for k in PK if k in T and k not in PLACED))

"""make_test_ct.py - the test session kit: ce_tables/Nioh3_Test_v1.ct (one entry per scenario) and TEST.md, from ONE scenario list.

    py -I tools_ce/make_test_ct.py <Nioh3-Modding-Local>

Every CE entry only writes lines to <game>/Nioh3Training.cmd, the Training mod's own command file (read every 100 ms, run on the game
thread): spawnq (queued plain spawn, no boss bar), summon (boss path with a boss bar), kill / despawn, and ga / rx / sq (live
[GroupAI] / [Reactions] / [SquadRules] settings by menu ABI number, NOT saved to the ini). No Cheat Engine memory edits at all.
Click an entry (on or off, both run it). Edit SCENARIOS below and re-run to regenerate the files:
    ce_tables/Nioh3_Test_v1.ct   (the Cheat Engine table; every click also saves the PREVIOUS scenario's log to Nioh3Run_<id>_<time>.log)
    TEST.md                      (table form, for Claude)
    TEST_RUNBOOK.html            (the document the user reads while playing: one card per scenario, tick boxes, notes, copy results)
"""
import os, sys
from xml.sax.saxutils import escape

# ---- character ids (mob-brain-census.tsv / yokai_variants.tsv: the char id with the most field placements) ---------------------
# NOTE 2026-12-04: values are the placement key64 (what Load::Character / spawn takes), NOT the census char_id (that gave 'no resource entry')
C = {
    "katana": 128461,     # Shinsengumi Member, CP_HUMAN_KATANA C36664C0
    "spear": 316202,      # Rebel Ronin, CP_HUMAN_YARI B46AEA89 (has the grab 0x1730 family)
    "axe": 269224,        # Rogue, CP_HUMAN_ONO 9721535F
    "tachi": 354265,      # Shogunate Soldier, CP_HUMAN_TACHI 55B17131
    "ninja": 226987,      # Ninja BA51B11B
    "mage": 477936,       # Onmyo Mage A2975C9B (ranged caster)
    "common": 682372,     # Tokugawa Soldier on CP_HUMAN_COMMON 95A50CA1 (the shared set with bow / gun moves; may or may not shoot)
    "yasha": 560912, "kodama": 660211, "gozuki": 665148, "yoki": 188508, "ninjayoki": 383854, "karasu": 250251, "enki": 109203,
    "kyokotsu": 536709, "itsumade": 204634, "gakichief": 97377,
    "jailer_small": 924346, "jailer_big": 771222, "oneeyedoni": 243822, "snowclops": 871539, "skeleton": 328716, "skeleton_axe": 773211,
    "dog": 924607, "gaki": 3842, "thorned_gaki": 629808, "mermaid": 792745, "dweller": 929389, "spider": 17288,
    "flyingbolt": 663148, "yamabiko": 912932, "ubume": 429222, "nuppeppo": 904088, "redkappa": 163259, "nureonna": 875240,
    "karakasa": 439646, "mikoshi": 595316, "imp": 653829, "onibi": 143228,
}
# squad rule index (squad_rules.h kSqKey order) -> menu ABI: switch 2 + i, chance 20 + i, cooldown 40 + i
SQ = ["WhiffPunish", "LandingPunish", "ReadTheRoll", "AntiTurtle", "BlockAndGrab", "ProtectArcher", "UseTheBeast", "HealGrab", "PokeToHeavy", "FeintAndGrab",
      "DontEatCharge", "BreakTheLoop", "TagOut", "WoundedRetreat", "MageBehindWall", "OffAngle"]
REMOVED = set()   # 2026-12-08: the 8 never-fired rules (15 19 21 25 34 38 39 41) and the 5 hold rules (10 11 32 35 42) are deleted from the code; SQ is exactly the 16 live rules
SQNO = [9, 12, 13, 17, 20, 22, 33, 49, 18, 24, 2, 16, 23, 28, 36, 27]


def sqw(kind, i):
    """menu ABI (squad_rules.h SqWhat): kind 0 switch, 1 chance, 2 cooldown; rules 0..17 at 2 / 20 / 40 + i, rules 18+ at 100 / 120 / 140 + (i - 18)."""
    base = (2, 20, 40)[kind]; ext = (100, 120, 140)[kind]
    return base + i if i < 18 else ext + (i - 18)


def spawn(*names, dist=700, spread=30):
    """spawnq lines: n enemies fanned out in front of the camera (angles -spread .. +spread)."""
    n = len(names)
    out = []
    for i, nm in enumerate(names):
        ang = 0 if n == 1 else -spread + 2 * spread * i / (n - 1)
        out.append(f"spawnq {C[nm]} {dist} {ang:.0f}")
    return out


BASE_OFF = ["spawnclear", "despawn all", "sq 0 0", "sq 86 0", "rx 0 0", "ga 21 0", "rx 21 0", "sq 80 0", "ga 9 0", "ga 10 0", "ad 0 1", "campwatch 0", "fk on 0", "df off", "da on 0", "da evtest 0", "da evlearn 0", "ds off", "dp off", "pr on 0", "pr hitlog 0", "eb 50 6 1"]   # 2026-12-05: base growth defaults; flank / probe / pressure off too (TF3 leaked flanking into TP2 on 2026-12-04). 2026-12-08 21:29 (user found it): this used to end "eb 50 6 0" (BaseHold OFF), written before BaseHold existed/was proven - it silently undid the proven BaseHold fix every time T01 was clicked (last flipped on 18:42:21 2026-12-08 THB1, flipped back off 21:19:13 by this session's T01 click, stayed off through TNP2/TBA1/TSQ1). BaseHold is now a standing proven feature (ini BaseHold 1 too) so the reset forces it ON like the rest of the defaults. TE2 still explicitly overrides to OFF in its own cmds for that one scenario.
GA_ON = ["ga 0 1", "ga 1 3", "ga 4 400", "ga 6 1", "ga 7 1", "ga 8 100"]          # GroupAI on, cap 3, stagger 400, log, LeaveAlone, Yasha stock
RX_ON = ["rx 0 1", "rx 14 1", "rx 16 127"]                                        # reactions on, log, every trigger


def sq_roles_only():
    """squad rules master on + log, every rule off: roles / fight / lean lines only."""
    return ["sq 0 1", "sq 1 1"] + [f"sq {sqw(0, k)} 0" for k in range(len(SQ))]


def sq_lean(rules=(3, 4, 15), chance=100, cd=3000):
    """roles / lean test: rules 17 AntiTurtle, 20 BlockAndGrab, 27 OffAngle on (the role-aware ones; indices follow SQ)."""
    out = sq_roles_only()
    for i in rules: out += [f"sq {sqw(0, i)} 1", f"sq {sqw(1, i)} {chance}", f"sq {sqw(2, i)} {cd}"]
    return out


def sq_only(i, chance=100, cd=3000):
    """squad rules on with ONLY rule i, chance / cooldown for testing, log on."""
    out = ["sq 0 1", "sq 1 1"] + [f"sq {sqw(0, k)} 0" for k in range(len(SQ))]
    return out + [f"sq {sqw(0, i)} 1", f"sq {sqw(1, i)} {chance}", f"sq {sqw(2, i)} {cd}"]


# ---- scenarios: (id, group, title, commands, how to test, pass if, backlog refs) ---------------------------------------------------
S = []
EX = {}   # per-scenario extras: see= (what to look at in game), note= (a warning shown on the card), session= True (log check reads the whole session)
def sc(id_, grp, title, cmds, how, ok, refs="", **kw):
    S.append((id_, grp, title, cmds, how, ok, refs)); EX[id_] = kw

G0, G1, G2, G3, G4, G5 = ("0 Setup and tools", "1 Group turns + exclusions", "2 Yasha aggression", "3 Reactions (opening punishes)",
                          "4 Squad rules (one at a time)", "5 Data capture (player log, variants)")
sc("T00", G0, "Startup check (no spawns)", [],
   "Start the game with the new Nioh3Training.asi + Nioh3EngineFix.asi. Click 'Open Nioh3Training.log'. Open F10 -> AI tab and scroll it.",
   "Log has GROUPAI ini (LeaveAlone, AggressionYasha), REACT ini (Triggers 0x7F, 53 excluded files), SQUAD ini, ENCOUNTER ini and ADDS ini "
   "(`CompositionAdds 0 ... - off`, data 512 pockets / 793 adds / 1078 anchor ids) lines; no 'prologue mismatch'. AI tab shows the Group, "
   "Reactions and Squad rules sections (62 rows, incl. 'Observe enemies') and scrolls to the end.", "B1-B3, B13")
sc("T01", G0, "ALL OFF (stock baseline)", BASE_OFF + ["ga 0 0"],
   "Use between tests or for any stock comparison. Despawns test enemies, every mod feature off (live, not saved).",
   "Log: CMD lines with -> 0; enemies behave stock.", "")
sc("T02", G0, "Spawn check: 3 katana humans", BASE_OFF + GA_ON + spawn("katana", "katana", "katana"),
   "Stand in open flat ground (shrine nearby). Click. Let them fight you 30 s. Then click T01.",
   "Three enemies appear one after another (log SPAWNQ start x3, 'appeared in table', three DIFFERENT `CreateDynamic(owner N)` ids and no "
   "'SPAWNQ WARNING owner': CreateDynamic keeps one actor per owner, so spawnq now picks a free owner each time), NO boss bar, they attack you, the GROUPAI "
   "line shows checks rising (they take group turns like placed enemies). If they stand idle or never get group turns, note it: "
   "everything below that spawns enemies depends on it.", "spawn path, Phase C, B29")
sc("T03", G1, "GroupAI regression: 3 katana + 2 spear", BASE_OFF + GA_ON + spawn("katana", "katana", "katana", "spear", "spear", spread=45),
   "90 s normal play, 90 s guard only. Watch the AI tab Live row.",
   "Up to 3 attackers at once, staggered; 'held' and 'let through' counters move as on 2 Dec. Same feel as before.", "B8")
sc("T04", G1, "LeaveAlone: Kodama next to 2 humans", BASE_OFF + GA_ON + RX_ON + spawn("kodama", "katana", "katana"),
   "Fight next to the Kodama, heal near it twice.",
   "GROUPAI 'left alone' grows only from the Kodama; it is never forced to punish (REACT lines never name it); humans unaffected.",
   "B9, B14")
sc("T05", G1, "Regular Gozuki (no boss bar) + 2 humans", BASE_OFF + GA_ON + spawn("gozuki", "katana", "katana", dist=900),
   "Fight the group.", "No boss bar. Gozuki is capped / staggered like any enemy (it is a regular placement type here).", "B14")
sc("T06", G1, "Gozuki WITH a boss bar (spawn) + 2 humans", BASE_OFF + GA_ON + ["spawn 665148 900"] + spawn("katana", "katana"),
   "Fight. Then ga 7 0 (LeaveAlone off) via T06b and compare.",
   "Gozuki has a bar; with LeaveAlone 1 the log shows 'left alone' rising for it and the humans are still capped. If the bar does "
   "not count as a boss bar (KbCollect), note it: then test with a real open-field Gozuki.", "B14, KbCollect check")
sc("T06b", G1, "LeaveAlone OFF (live)", ["ga 7 0"], "Click during T06.", "Gozuki now goes through the cap like the others.", "B14")
for pct in (100, 200, 300):
    sc(f"T1{pct // 100}", G2, f"Yasha 1v1 at {pct}%", BASE_OFF + GA_ON + [f"ga 8 {pct}"] + spawn("yasha", dist=900),
       "Fight 90 s, count her attack starts (or film it). Same distance and play style each run.",
       "Startup log said 'countdown hook installed'. Attack starts: 100% = baseline; 200% / 300% visibly more. 'sped-up ticks' > 0 only "
       "near her. If 200-300% looks the same as 100%: the countdown is not what holds her back -> next lever (reload / NOW).", "B15")
sc("T14", G2, "Yasha + 2 humans at 200%", BASE_OFF + GA_ON + ["ga 8 200"] + spawn("yasha", "katana", "spear", dist=900),
   "Fight the group.", "Yasha more aggressive than the humans; group turns still work.", "B15")
sc("T15", G2, "Boss-bar Yasha (spawn, with a boss bar) at 200%", BASE_OFF + GA_ON + RX_ON + ["ga 8 200", "rx 17 1", "spawn 560912 900"],
   "Fight; heal once in range.", "Bar shown, sped up too ('sped-up ticks'), punishes with Bosses 1. Real side mission (KITAN_16) "
   "later: mission still completes.", "B9, B15")
sc("T20", G3, "Punishes: 1 katana (60% solo)", BASE_OFF + GA_ON + RX_ON + spawn("katana"),
   "Heal, talisman, item, ninjutsu, weapon switch, bow aim, guardian spirit skill: each 5 times at 3-6 m.",
   "REACT lines: forced moves land as the first new action, no stutter / crash; about 60% punished; spirit skill is a trigger now "
   "(rule 7). Compare the feel with CE v7.", "B4, B5, rule 7")
sc("T21", G3, "Punishes: 2 humans (40%)", BASE_OFF + GA_ON + RX_ON + spawn("katana", "spear"), "As T20 (heals only).", "~40%.", "B5")
sc("T22", G3, "Punishes: 4 humans (35%), cap full", BASE_OFF + GA_ON + RX_ON + spawn("katana", "spear", "axe", "tachi", spread=45),
   "Heal while 3 attack.", "~35%; a punish can be the 4th attacker (lane over the cap).", "B5, B6")
sc("T23", G3, "Punishes: guard strict vs relaxed", BASE_OFF + GA_ON + RX_ON + ["rx 8 2"] + spawn("katana", "spear"),
   "Heal right after they swing.", "Relaxed: an enemy in its recovery may punish; strict (rx 8 1): never mid-swing.", "B5")
sc("T24", G3, "Test key F8", BASE_OFF + GA_ON + RX_ON + ["rx 15 119"] + spawn("katana"),
   "Press F8 a few times.", "Each press forces the nearest free enemy (cooldowns ignored).", "B4")
TEST_SPAWNS = {  # rule index -> (enemies, how, pass)
    0: (("katana", "katana"), "Whiff your slow heavy attacks (miss on purpose) 5 times.", "SQUAD R9 lines; a poke lands in your recovery."),
    1: (("katana", "spear", "axe"), "Aim your bow 3 s, 5 times.", "While you aim, only the nearest closes in; the others wait (R10 hold lines)."),
    2: (("katana", "spear", "axe"), "Guard until your Ki breaks (or get to low HP).", "One enemy goes for you (R11), the others wait ~0.8 s."),
    3: (("katana", "katana"), "Jump and land next to them 5 times.", "R12 punish after landings."),
    4: (("katana",), "Dodge the same direction 3 times in a row (several rounds).", "R13: the next forced attack is a late-hitting one (DELAY)."),
    5: (("spear", "spear", "axe"), "First let them grab you once each (grabs are forced only after the enemy used one). Then guard 2 s+ while one attacks.",
        "R17 grab from a nearby enemy; AI tab 'cap change' shows -1 while you turtle."),
    6: (("mage", "katana", "spear"), "Keep 6-15 m away and keep moving for 3 s+.", "R19: the mage fires, one melee closes in."),
    7: (("spear", "spear", "axe"), "As R17: let them grab once. Then guard briefly while one attacks you.", "R20: a different enemy grabs."),
    8: (("katana", "spear", "mage"), "Let the melee enemies attack you with the mage 8 m+ away.", "R21: the mage fires as a melee enemy swings."),
    9: (("mage", "katana", "spear"), "Run at the mage and get within 4 m.", "R22: a melee enemy steps in at you."),
    10: (("katana", "katana", "spear"), "Click 'kill last spawned' (separate entry) while the others fight you.", "R25: survivors hesitate 0.5-1 s (or one rushes)."),
    11: (("jailer_big", "katana", "spear"), "Fight near the big Jailer so the humans stand close to it.", "R32: humans hold while its heavy swings (hold lines)."),
    12: (("jailer_big", "katana", "spear"), "Dodge the Jailer's heavy attacks.", "R33: a human punishes your dodge recovery."),
    13: (("dog", "dog", "katana"), "Click 'kill last spawned' (the katana) next to the dogs.", "R38: a dog attacks at once."),
    14: (("katana", "katana", "spear"), "Combo ONE enemy 5+ hits in a row.", "R39: another enemy interrupts, from your side / back when possible."),
    15: (("katana", "katana", "spear"), "Back away fast from the group (no sprint-off, just retreat 3-4 m).", "R41: one chases with its longest learned move."),
    16: (("mermaid",), "Get the Mermaid under 40% HP, stay close.", "R49: it goes for its (healing) grab."),
    17: (("katana", "spear", "axe"), "Fight one enemy head-on with the others standing behind you, then turn around and face them. Log=1 prints the first 12 facing samples.",
         "`SQUAD facing` lines: forward matches where you look, angle ~0 for the enemy you face and > 100 for those behind; R42 hold lines only while they are behind. If the angle is mirrored or 90 deg off, the facing floats are wrong: send the log."),
    18: (("axe", "katana"), "Let the axe human start a slow wind-up, then dodge or attack early (first half of the wind-up). Needs a human with a heavy move.",
         "(rule 15 HeavyFeint was deleted 2026-12-08) `SQUAD R15 HeavyFeint ... cancelled into 0x..`; the enemy aborts into a dodge / step instead of the heavy hit; never twice in 15 s per enemy. Note the move picked and whether it looks readable."),
    19: (("spear", "katana", "axe"), "Guard (shared human weapon set) while 2-3 enemies poke you, 3+ pokes within 3 s.",
         "`SQUAD R18`: a free enemy then uses its heavy. Nothing if the enemy has no heavy."),
    20: (("axe", "spear", "katana"), "Guard 0.5 s+ while one enemy winds up a slow attack and another is within 3.5 m.",
         "`SQUAD R24`: cancel line, then a grab from the second enemy 0.25 s later."),
    21: (("dog", "katana"), "Attack the bandit while a dog stands beside / behind you.", "`SQUAD R34`: that dog bites; only one dog at a time. Facing check as for rule 42."),
    22: (("jailer_big", "katana", "spear"), "Let the big yokai grab you while the humans stand within 9 m.",
         "`SQUAD R35 hold` lines at the grab start; the humans do not attack until it is over (+0.3 s)."),
    23: (("katana", "spear"), "Start a slow heavy of yours (first hit 70+ frames) near an enemy.", "`SQUAD R2`: a poke lands before your heavy."),
    24: (("katana", "axe"), "Use the same attack 3 times in a row next to a human.", "`SQUAD R16 ... cancelled into 0x..`: it steps out of range."),
    25: (("katana", "spear", "axe"), "Let an enemy finish a 2+ hit combo (guard it) with another waiting.", "`SQUAD R23`: the first backs off, the second pokes 0.25 s later."),
    26: (("katana", "spear"), "Get a human under 25% HP and stay near with another around.", "`SQUAD R28`: it steps back, another covers."),
    27: (("jailer_big", "mage", "katana"), "Stand within 5 m of the big yokai with the ranged enemy 6 m+ away.", "`SQUAD R36`: the ranged enemy fires."),
    28: (("katana", "spear", "axe", "katana"), "Stand still facing two enemies that close in on your front while the others circle to your side.", "`SQUAD R27 off-angle: enemy .. darts in, 2 press the front`, and a side enemy pokes you."),
}
import re as _re
_old = TEST_SPAWNS; TEST_SPAWNS = {}
for _i, _n in enumerate(SQNO):   # re-key by rule number (indices shifted when 13 rules were deleted 2026-12-08)
    for _v in _old.values():
        if _re.match(r"^`?SQUAD R%d\b|^R%d\b" % (_n, _n), _v[2]): TEST_SPAWNS[_i] = _v; break
for i, key in enumerate(SQ):
    if key in REMOVED: continue   # rules removed 2026-12-05: nothing may hold an attack back
    en, how, ok = TEST_SPAWNS[i]
    sc(f"T3{i:02d}", G4, f"Rule {SQNO[i]} {key}", BASE_OFF + GA_ON + ["rx 0 0"] + sq_only(i) + spawn(*en, dist=700),
       how + " (chance 100%, cooldown 3 s for testing)", ok + " Then T01 and the same play: it must not happen.", f"rule {SQNO[i]}")
sc("T3K", G4, "kill last spawned enemy", ["kill last"], "Helper (kill the last spawned enemy).", "Log CMD kill.", "")
sc("T3A", G4, "ALL squad rules on (defaults) + 4 humans", BASE_OFF + GA_ON + RX_ON + ["sq 0 1", "sq 1 1"] + [f"sq {sqw(0, k)} 1" for k in range(len(SQ)) if SQ[k] not in REMOVED]
   + spawn("katana", "spear", "axe", "mage", spread=45),
   "Play normally 3-5 min.", "Feels sharp but readable, never 'input reading'; no stutter; note anything cheap.", "feel")
sc("T51", G5, "Observe mode + player reaction log", BASE_OFF + GA_ON + ["sq 86 1"] + spawn("katana", "spear", "axe", "dog"),
   "This entry switches Observe on (live, `sq 86 1`; log line `OBSERVE menu: Enable = 1`). Play any normal fight 5+ min with mixed enemies. During it get knocked down, flinched, launched and grabbed once each.",
   "`Nioh3Training_observe.tsv` next to the mod: rows per (file key, action id) with plausible travel / durations; `OBS group` lines match who you fought; `OBS player reaction id 0x.. motion .. lasted .. ms` lines give the knockdown / flinch ids (rules 26, 40). No stutter. Send the tsv and the log.", "1.12, rule 26, rule 40")
sc("T52", G5, "Burst counter probe (what the GreatAttack flag really does)", BASE_OFF + ["plog 1"] + spawn("oneeyedoni", dist=700),
   "No code needed. Fight one Oni (any with a red-aura unblockable). Note for 3 of its red attacks: (a) aura appears, (b) can you guard it / does guard break, (c) does Burst Counter / Burst Break prompt and work, (d) do normal hits still reach you. "
   "FINDINGS §20.3 says the flag only gates the aura / effect-set preload at move start, so the unblockable hit and the counter window are probably separate data. Then repeat 2 of them and, while the red attack is coming, (e) use your Guardian Spirit skill and (f) swap Samurai <> Ninja: does the burst fizzle, get absorbed, or still land? Say which of (a)-(f) you saw. This entry switches Training's Player log on (`plog 1`). At the end do ONE burst counter with your dedicated button (RT+B) and ONE style shift (Samurai <> Ninja) on a red attack, then send Nioh3PlayerLog.txt: it gives the exact player action ids of both.",
   "A written answer for (a)-(f) per attack, plus Nioh3PlayerLog.txt with the RT+B and style-shift ids. That decides whether rule 51 is a flag strip (visual only) or a move veto (see move_toggle: MvBlocked).", "2.11, rule 51")
sc("T53", G4, "Roles live: who becomes what", BASE_OFF + GA_ON + ["sq 0 1", "sq 1 1"] + spawn("katana", "spear", "axe", "dog"),
   "Squad rules ON with Log on (no rule needs to fire). Stand near the group, then kill one enemy, then another.",
   "`SQUAD roles 4: <ptr>=Presser* ...` lines in Nioh3Training.log (a trailing * = flexible human / unreviewed file, no * = fixed yokai role); the dog = Swarmer; a new `SQUAD roles` line after each kill; roles stay put between kills.", "3.3, B21")
sc("T54", G4, "Lane: swarmer pairs ON (cap 2)", BASE_OFF + GA_ON + ["ga 1 2", "ga 9 1", "sq 0 1", "sq 1 1"] + spawn("dog", "dog", "dog", "katana"),
   "This entry sets SwarmerPairs 1 and cap 2 live (`ga 9 1`, `ga 1 2`). Fight 3 dogs + a katana for 60 s. Then click T54b (SwarmerPairs 0, same fight) to compare.",
   "With 1: two dogs can attack together with one non-swarmer (they share one slot), never three dogs at once. With 0: stock cap behaviour. `GROUPAI` counters show the cap vetoes.", "3.1, B21")
sc("T54b", G4, "Lane: swarmer pairs OFF (comparison, cap 2)", BASE_OFF + GA_ON + ["ga 1 2", "ga 9 0", "sq 0 1", "sq 1 1"] + spawn("dog", "dog", "dog", "katana"),
   "Same fight as T54 with SwarmerPairs 0.", "Stock cap behaviour: dogs fill the 2 slots, the katana waits more often than in T54.", "3.1, B21")
sc("T55", G4, "Human cap 4 (yokai stay at 2): five humans", BASE_OFF + GA_ON + ["ga 1 2", "ga 10 4", "sq 0 0"] + spawn("katana", "spear", "axe", "katana", "spear"),
   "This entry sets cap 2 and human cap 4 live (`ga 1 2`, `ga 10 4`). Fight the five humans for 60 s. Then click T55b (four small Jailers, same caps) to compare.",
   "Humans: up to 4 attack at once (GROUPAI `veto cap` counter lower than with 0); yokai: still 2.", "3.2b")
sc("T56", G4, "Role lean 1v1: one Jailer Oni (lean 0)", BASE_OFF + GA_ON + sq_lean() + spawn("jailer_big", dist=900),
   "Code 2026-12-03 20:30 (TODO 3.18 / 3.19). Fight the Jailer 60 s: guard 2 s+ a few times, combo it, back away 4 m. Then T56b.",
   "`SQUAD roles 1 (lean 0%): <ptr>=Anchor` (fixed yokai role, no *). Rules 17 / 39 / 41 may still fire as plain rules (nearest enemy), "
   "never with a role preference. Feels like the base-game Jailer, just quicker.", "3.18, 3.19, B25")
sc("T56b", G4, "Role lean 4v1: four mixed yokai (lean 70)", BASE_OFF + GA_ON + sq_lean() + spawn("jailer_big", "kyokotsu", "dog", "skeleton", dist=900, spread=40),
   "Same play as T56: guard 2 s+ while one presses (17 / 20), combo one enemy 5 hits (39), back away 4 m (41). Kill one, then repeat once.",
   "`SQUAD roles 4 (lean 70%)` (Jailer Anchor or Breaker, Kyokotsu Skirmisher, dog Swarmer, skeleton flexible *) and after the kill `roles 3 (lean 70%)`. "
   "If the roles line lists a Breaker, the 17 / 20 grab comes from it more often than not (~70%); the 39 interrupt / 41 chase from the Skirmisher when it is free. Compare with T56: 1v1 plays the whole moveset, the group plays roles.", "3.18, 3.19, B25")
sc("T56c", G4, "Fight membership: aware enemies count as engaged", BASE_OFF + GA_ON + sq_roles_only() + spawn("dog", "dog", dist=1300, spread=10) + spawn("katana", dist=2300),
   "Two dogs at ~13 m, a katana at ~23 m. Training makes every spawned enemy aware of you (SetAwareFlg, log `AWARE spawn`), so all three should count as engaged even beyond 15 m. Kill one dog with T3K.",
   "`SQUAD roles 3 (lean 70%): ...=Swarmer/Ea ...=Swarmer/Ea ...=Presser*/Ea` (/E engaged, a = aware: the game's own check +27E788 works), then `roles 2 (lean 35%)` after the kill. "
   "If no `a` ever appears, the aware read fails (note it; fights still work by distance). Linking (/L) and hold (/H) need placed enemies: T59.", "3.19, B26")
sc("T55b", G4, "Human cap 4 (yokai stay at 2): four small Jailers", BASE_OFF + GA_ON + ["ga 1 2", "ga 10 4", "sq 0 0"] + spawn("jailer_small", "jailer_small", "jailer_small", "jailer_small"),
   "Fight the four Jailers for 60 s.", "Yokai: never more than 2 attack at once (the human cap does not apply to them).", "3.2b")
sc("T57", G4, "Composition adds: ONE live spawn probe (manual)", BASE_OFF + GA_ON + ["sq 0 0"] + spawn("jailer_big", "yasha", dist=900),
   "Offline proposal is `placements/encounter_adds.tsv` (DESIGN 8.8). Probe only. Stand next to a lone yokai in the field, face it, click: a Jailer Oni and a Yasha appear 9 m in front of you (spawnq, the same path the adds module uses). Fight them together. (The adds module, T61 / T62, uses the same spawn path with an absolute position.)",
   "The added yokai fight on the same side, take group turns (GROUPAI log), obey the cap; note if they pop in visibly, drop loot, or break the area's scripts. Result decides the spawn module.", "1.17")
sc("T58", G4, "Camp probe: enter an enemy camp (Edo02 first), log group + counter", ["spawnclear", "despawn all", "sq 0 0", "rx 0 0", "ga 21 0", "rx 21 0", "campwatch 1 80"],
   "Log only. Best camp: Edo02 (it has a Gaki Chief variant (census id 28097) that exists only there; placements/enemy_camps.tsv, FINDINGS 25). Press this entry BEFORE you walk in. Approach, note the `0/N` on screen when it appears, fight the camp, then press T58b once while inside. Write down: base name, N, how many died when it ticked, whether a Gaki Chief was there.",
   "Nioh3Training.log has `CAMP + placement <id> chr <id> ... groups <g>` lines as members appear (group creation) and `CAMP - ... gone` as they die. Compare the number of `+` lines with N, and the ids with placements_pos.csv (record names, BASE vs RETRY vs RUINS set). "
   "NEW: `groups` = the actor's script group ids (FINDINGS 27): if the camp members share one group id and the count of members with it equals N, that group is the conquest counter. Decides TODO 5.5 / 5.6.", "5.5")
sc("T58b", G4, "Camp probe: snapshot (press once inside the camp)", ["campscan 80"],
   "Press while standing in the camp, before fighting and again when half are dead.",
   "A `CAMP scan` block lists every registered live enemy within 80 m with placement id, char id, distance, team and script `groups`. Count the members of the shared group id against N.", "5.5")
sc("T58c", G4, "Camp probe off", ["campwatch 0"], "Press when done.", "`CMD campwatch 0` in the log.", "5.5")
sc("T59", G4, "Camp aggro linking + encounter membership", BASE_OFF + GA_ON + sq_roles_only() + ["campwatch 1 80"],
   "Approach an enemy camp slowly from outside aggro range with squad rules + Log on. Let ONE member notice you, then back off 20 m and wait 6 s.",
   "`SQUAD roles` lines mark each member /E engaged (aware or <= 15 m), /L linked (within 11 m of an engaged one), /H held (left, kept 5 s); `a` = aware of you. Note whether the other members turn `a` "
   "by themselves (the game wakes the group) or only when you come close; whether /L members are listed before they attack; whether the list empties ~5 s after you leave. `CAMP` lines give the group ids. Decides EngageM / LinkM (DESIGN 8.10).", "3.19, B26")
sc("T60", G4, "Config keys load (encounter / lean / spawns)", ["pos"],
   "Start the game with the new Nioh3Training.asi + ini (sections [Encounter], [Roles], [Spawns]). Nothing to play.",
   "Nioh3Training.log has one `ENCOUNTER ini (engage / link / hold / lean used by squad rules roles; adds / camp config only): ...` line with engage 1500 cm, link 1100 cm, hold 5000 ms, lean 0/35/70/100, adds 0, camp 1 pct 40 max 6 spread 3 m, and one `ADDS ini: CompositionAdds 0, DryRun 1, window 25-70 m, reset 60 s, spread 4 m` line. Change a key, restart, the line follows.", "3.18")
sc("T61", G4, "Composition adds DRY RUN: which pockets would get adds", BASE_OFF + ["ad 1 1"],
   "This entry switches composition adds on in DRY RUN (live, `ad 1 1`; nothing spawns). Then travel a region with many proposed pockets: "
   "Warring States `SENGOKU04` (61 pockets) or Edo02 (21, same trip as T58). Walk towards small yokai groups from 70 m+ away; also once rest at a shrine right next to one.",
   "`ADDS pocket N (solo / pair / group / support-solo): anchor <id> live 6x.x m away ... DRY RUN, would add k add(s): char ...` lines as you approach (25-70 m), "
   "one per pocket per visit; `skipped this visit (no pop-in)` when you start closer than 25 m; `pocket N reset` about 60 s after you leave. Nothing spawns. "
   "Check 2-3 lines against what you see (the pocket's enemies stand where you are heading). Click T63 (adds off) when done.", "1.17, B28")
sc("T62", G4, "Composition adds LIVE (only after T61 + T57 pass)", BASE_OFF + GA_ON + sq_roles_only() + ["ad 1 0"],
   "This entry switches adds on for real (`ad 1 0`). Repeat the T61 route. Fight 3-4 pockets that got adds.",
   "`ADDS pocket N add k char C -> 0x1000.... owner O` per add (distinct owners), the adds stand ~4 m beyond the pocket and join the fight "
   "(GROUPAI / SQUAD roles list them), no boss bar, they die and drop normally, no stutter. Note pop-in, adds stuck in walls / water, "
   "or a pocket that gets adds twice. Then click T63.", "1.17, B28")
sc("T63", G4, "Composition adds OFF", BASE_OFF, "Click when you are done with T61 / T62.", "Log: `CMD ad: CompositionAdds 0`.", "1.17")
sc("T0H", G0, "Heal me (RecoverFull)", ["recover"], "Click any time your health is low during a test.", "HP and Ki refill.", "")
sc("T0P", G0, "Player log OFF", ["plog 0"], "Click after the player-log scenarios (T40-T46, T52).", "Log: `CMD plog 0 -> 0`.", "")
sc("T40", G5, "Player log: setup yokai (one at a time)", BASE_OFF + ["plog 1"] + spawn("yamabiko", dist=900),
   "This entry switches Training's Player log on (`plog 1`). Get screamed / paralysed / pulled: use T41-T46 one at a time, plus: let your Ki hit 0, "
   "get Ki-broken, get knocked down, knock an enemy down and stagger one.",
   "Nioh3PlayerLog.txt has the action ids. Send me the file.", "B10, TODO 1.16 / 2.7")
for j, (nm, what) in enumerate([("ubume", "Ubume scream"), ("redkappa", "Red Kappa droplets"), ("nuppeppo", "Nuppeppo suction"),
                                 ("flyingbolt", "Flying Bolt cloth"), ("karakasa", "Karakasa darts"), ("nureonna", "Nure-onna stare")]):
    sc(f"T4{j + 1}", G5, f"Player log: {what}", BASE_OFF + ["plog 1"] + spawn(nm, dist=900), f"Get hit by the {what}.", "Logged.", "B10")
sc("T47", G5, "Variants: 2 Gaki (one eats the other)", BASE_OFF + ["sq 86 1", "sq 0 1", "sq 1 1"] + spawn("gaki", "gaki"),
   "Kill one Gaki with the other alive (T3K kills the last spawned); watch it eat the corpse and grow.", "Observe is on. Note what changes (size) and whether `OBS char change .. id A -> B` / `SQUAD state chr ..` lines appear in Nioh3Training.log (they say if growth swaps the char id).", "B11")
sc("T48", G5, "Variants: One-eyed Imp", BASE_OFF + ["sq 86 1", "sq 0 1", "sq 1 1"] + spawn("imp", dist=900), "Observe is switched on by this entry. Wait for it to transform.", "Note time to transform and the `OBS char change` / `SQUAD state` lines (Imp 30383 -> Oni 30408/30462?).", "B11")
sc("T49", G5, "Variants: Mikoshi Nyudo", BASE_OFF + ["sq 86 1", "sq 0 1", "sq 1 1"] + spawn("mikoshi", dist=1000), "Observe is switched on by this entry. Hit it until it shrinks.", "Note the `OBS char change` / `SQUAD state` lines (26296/26343/26374 = small stages).", "B11")


# ---- attack rate + elite (offline build 2026-12-04, untested in game) ---------------------------------------------------------------
G6 = "6 Attack rate + elite spawns (new)"
AGG_BASE = BASE_OFF + GA_ON + ["ga 11 100", "ga 12 100", "ga 13 100", "aggr 100 boss"]
_fight = spawn("katana", "katana", "katana", dist=700)
sc("T7Z", G6, "Build check (is the NEW asi loaded?)", ["pos"],
   "Nothing to play. Click it once after the game has started and a save is loaded.",
   "Auto check: the log has `ELITE ini:`, `AIMASTER ini:` and `GROUPAI ini ... AggressionAll`. If it says MISSING the old Nioh3Training.asi is still in use: stop and tell me.", "build")
sc("TAM1", G6, "MASTER SWITCH: F10 AI tab checkbox ON / OFF (needs the rebuilt EngineFix)",  ["pos"],
   "F10 -> AI tab: ONE row 'Enemy AI overhaul', value ON. Click this entry first (it marks the log). Then press A on the row: it must say OFF. Walk to a shrine, rest, "
   "and fight a camp or group for a minute: no extra enemies, no elite boss, no flanking, stock turns. Press A again: ON. Rest and walk to a camp: extras and adds are back.",
   "Auto check: the log has `AIMASTER: OFF` and `AIMASTER: ON`. Pass if the menu row follows your presses, OFF really plays stock (no adds / elites / flanking) and ON restores everything without a restart.", "release")
sc("TAM2", G6, "MASTER SWITCH: game started with [AiMaster] Enable = 0 (vanilla from the first fight)", ["pos"],
   "Close the game. In Nioh3Training.ini set [AiMaster] Enable = 0 (or leave the row OFF in F10, it saves). Start the game, load a save, click this entry, then walk to two camps / groups "
   "and fight for a few minutes. Afterwards set Enable = 1 again (or press A on the row).",
   "Pass if everything feels stock (no extra enemies, no elite bosses, no flanking, normal one-at-a-time attacks, no extra Ki regen). The log should show `AIMASTER ini: Enable 0` at start; tell me anything that is not stock.", "release")
sc("TAM3", G6, "SOAK: everything ON, normal play 30-60 min (never run all together before)", ["pos"],
   "AI row ON. Click this entry, then just play: open world, a base or two, a few groups, a boss with a human (deflect), rest at shrines, warp once. "
   "Note anything that looks wrong: stuck enemies, too many bosses, crashes, stutter, lost loot, base that will not complete, adds that spawn in your face.",
   "Pass if no crash and nothing looks wrong; note FEEL entries (too hard / too easy / unnatural). I read the log for FAULTED lines, repeated errors and spawn counts.", "release")
sc("T70", G6, "Attack rate baseline (3 katana, stock)", AGG_BASE + _fight,
   "Fight the three katana for about 60 s, stock rate. Count attacks aimed at you in that minute.",
   "Reference run. `GROUPAI checks` line shows `sped-up ticks 0`.", "attack rate")
sc("T71", G6, "Attack rate x1.5 (ga 11 150, all enemies)", AGG_BASE + ["ga 11 150"] + _fight,
   "Same fight, 60 s. Compare attacks per minute with T70.", "`sped-up ticks` > 0; noticeably more attacks than T70, no stutter.", "attack rate")
sc("T72", G6, "Attack rate x2 (ga 11 200)", AGG_BASE + ["ga 11 200"] + _fight,
   "Same fight, 60 s.", "Roughly twice the attacks of T70 (cap is 25..500%). Note whether it feels unfair.", "attack rate")
sc("T73", G6, "Humans only x1.6 (ga 12 160) with a Yasha beside them", AGG_BASE + ["ga 12 160"] + spawn("katana", "katana", "yamabiko", dist=800),
   "Fight 2 katana + a yokai for 60 s. Humans should attack faster than the yokai.", "`sped-up ticks` > 0; humans faster than yokai.", "attack rate")
sc("T74", G6, "Act-set recast aggr 60 all (attack choice cooldown 60%)", AGG_BASE + ["aggr 60 all"] + _fight,
   "Same fight 60 s. This is the second lever (recast of the next attack).", "`CMD aggr 60% scope all -> hook on`. If the log also shows a `2757A8` prologue mismatch, the two countdown hooks collide: tell me.", "attack rate")
sc("T75", G6, "Combined: ga 11 140 + aggr 70 all", AGG_BASE + ["ga 11 140", "aggr 70 all"] + _fight,
   "Same fight 60 s. Check you do not get overwhelmed.", "More attacks than T71; no FAULTED lines.", "attack rate")
sc("T76", G6, "Elite: Fuma-class field boss, no bar (elite 1)", BASE_OFF + ["ec 0", "elite 1 700 0 100"],
   "Look in front of you after the command. A human boss should stand 7 m ahead. Fight it.",
   "No boss bar, no boss music; log `ELITE ... HP a -> b (100%)`. Does it attack you? Does it drop boss loot? Does it count as a boss kill?", "elite")
sc("T77", G6, "Elite + 2 katana (elite add to a group)", BASE_OFF + ["ec 0", "elite 2 900 0 100"] + spawn("katana", "katana", dist=700),
   "Fight the group; the elite joins them.", "Elite fights alongside, no bar.", "elite")
sc("T78", G6, "Elite at 50% HP", BASE_OFF + ["ec 0", "elite 1 700 0 50"], "Fight it.", "`ELITE ... (50%)`: HP half of T76.", "elite")
sc("T79", G6, "Camp elites DRY RUN", BASE_OFF + ["ec 1 1 100 100"],
   "Go to the enemy base north-east of the Mezuki field boss, near the Ikeda Ferry shrine (the one with the kodama). Stop ~100 m away for 20 s, then walk in. Camps are now generated from ALL placements (756 clusters), so this base should be in the table.", "`ELITE camp ... would add <name>` line per camp. Nothing spawns.", "elite")
sc("T7A", G6, "Camp elites LIVE (chance 100)", BASE_OFF + GA_ON + ["ec 1 0 100 100"],
   "Same base and route as T79. One elite should appear 6 m beyond the camp, facing you, no boss bar. Fight it. Click T7B after.", "`ELITE camp N <name> -> 0x...` with a handle, no bar. Report loot/kill credit and any stuck spawn.", "elite")
sc("T7B", G6, "Camp elites OFF", BASE_OFF + ["ec 0"], "Click after T79 / T7A.", "Log `CMD ec`.", "elite")


# ---- combo pressure + deflect research (offline build 2026-12-04, untested in game) ----------------------------------------------------
PR_BASE = BASE_OFF + GA_ON + ["pr log 1"]
# 2026-12-07 test-harness fix (FINDINGS "2026-12-05 21:53": TP8 silently inherited TP7's STRONG preset because nothing reset
# pr agg/esc0/esc between scenarios). Every TP scenario now explicitly sets its OWN agg/esc0/esc/aggmax via one of these two
# lists, so the live console state from whichever TP ran before it never leaks in. PR_DEFAULTS = the ini defaults
# (AggPerHeat 25, EscapeBasePct 15, EscapePerHeat 12, AggMax 300 - never clamps at these numbers, MaxHeat 6 * 25 = 150 < 300).
# PR_STRONG = the harsher preset; AggMax raised to 400 (not the shipped default) so heat 5/6 are no longer identical: at
# AggPerHeat 50 the old AggMax 300 ceiling was reached at heat 4 (100+50*4=300), making heat 5/6 mechanically the same
# ("no discernible change" at high heat); 400 lets every heat level 1-6 (150/200/250/300/350/400) stay distinct.
PR_DEFAULTS = ["pr agg 25", "pr esc0 15", "pr esc 12", "pr aggmax 300"]
PR_STRONG = ["pr agg 50", "pr esc0 40", "pr esc 20", "pr aggmax 400"]
sc("TP1", G6, "Pressure ON (defaults), 3 katana", PR_BASE + PR_DEFAULTS + ["pr on 1", "pr hitlog 0"] + _fight,
   "Chain 5+ hits on ONE katana without pausing, then stop hitting. Watch whether it steps out or pokes as it leaves hit-stun, and whether the others get more aggressive. Repeat 3-4 times.",
   "`PRESSURE ... heat` lines, then `STEP OUT` / `REVERSAL` lines. Tell me whether it feels fair or too much.", "pressure")
sc("TP2", G6, "Pressure strong (agg 50/heat, escape 40%+20/heat, aggmax 400)", PR_BASE + PR_STRONG + ["pr on 1"] + _fight,
   "Same, harsher. Try martial-arts spam on one enemy.", "More STEP OUT / REVERSAL lines than TP1; no FAULTED.", "pressure")
sc("TP3", G6, "Pressure on a human boss", PR_BASE + PR_DEFAULTS + ["pr on 1", "pr boss 1", "elite 1 700 0 100"],
   "Chain-hit the elite boss with a long combo then pause. It should try to escape / counter and be more aggressive.", "`PRESSURE ... heat` lines for the boss; `STEP OUT` or `REVERSAL`.", "pressure")
# ---- boss forced-move bulletproofing (2026-12-05 TB1-9 found only SQUAD rules ever fired; 2026-12-07 shipped force_lock.h,
#      a shared per-enemy priority claim deflect > punish > squad > pressure > flank - retest here whether other forcers now show up) ----
HOLDS = REMOVED
def sq_forcers(chance=100, cd=3000):
    """every squad rule that FORCES a move (all HOLD rules and the removed rule 42 off), chance / cooldown for testing."""
    out = ["sq 0 1", "sq 1 1"]
    for k, nm in enumerate(SQ):
        on = nm not in HOLDS
        out.append(f"sq {sqw(0, k)} {1 if on else 0}")
        if on: out += [f"sq {sqw(1, k)} {chance}", f"sq {sqw(2, k)} {cd}"]
    return out
ALLF = GA_ON + RX_ON + ["pr on 1", "pr boss 1", "pr log 1", "da on 1", "rx 17 1"]
sc("TB1", G6, "Boss forcing 1: every forcer ON, one boss (normal rates)", BASE_OFF + ALLF + sq_forcers(60, 3000) + ["elite 1 700 0 100"],
   "Fight ONE boss for 3-4 min with everything on. Use every tool: combos, guard, dodge, ninjutsu, a martial art, then stand still 10 s. Stay alive (heal when needed).",
   "No crash, no freeze, boss never stands idle > 3 s while you are in reach, no animation pop. Tell me about any move that looked out of place.", "forcing")
sc("TB2", G6, "Boss forcing 2: force STORM (chance 100%, cooldown 0.5 s, heat strong)", BASE_OFF + ALLF + sq_forcers(100, 500) + ["pr agg 50", "pr esc0 60", "pr esc 20", "rx 6 500", "elite 1 700 0 100"],
   "Hammer ONE boss with a long combo, pause, repeat; guard a lot; dodge a lot. This is meant to make every forcer fire as often as possible.",
   "Log has REACT / SQUAD / PRESSURE forced lines for the SAME boss; no FAULTED. I check how many land within 300 ms of each other. Tell me if the boss glitched, froze, slid or played two moves at once.", "forcing")
sc("TB3", G6, "Boss forcing 3: boss + 2 katana, all forcers", BASE_OFF + ALLF + sq_forcers(80, 2000) + ["elite 1 900 0 100"] + spawn("katana", "katana", dist=700),
   "Fight the group 3 min. Kill a katana, then the other, then fight the boss alone.", "No FAULTED; the boss keeps attacking when the soldiers die (no dead time).", "forcing")
sc("TB4", G6, "Boss forcing 4: TWO bosses (base-like), all forcers", BASE_OFF + ALLF + sq_forcers(80, 2000) + ["elite 1 800 -25 100", "elite 1 800 25 100"],
   "Fight both for 3 min. Keep both alive; try to be hit by both at once (this is what a base will do).",
   "Constant pressure from both (not one waiting for the other), no FAULTED, no stuck boss.", "forcing")
sc("TB5", G6, "Boss forcing 5: kill / despawn WHILE a forced move plays", BASE_OFF + ALLF + sq_forcers(100, 500) + ["elite 1 700 0 100"],
   "Fight the boss; when it is mid-attack click 'kill last spawned' (T3K). Repeat with a new boss and click 'despawn all' mid-attack instead. Do this 3 times each.",
   "No crash, no log 'FAULTED', the next boss spawns normally.", "forcing")
sc("TB6", G6, "Boss forcing 6: low-HP boss (retreat rule + deflect + heat)", BASE_OFF + ALLF + sq_forcers(100, 2000) + ["elite 1 700 0 30"],
   "Fight the 30% HP boss. The wounded-retreat rule (28) must make it back off ONCE and then it must come back at you, never run away for good.",
   "`SQUAD R28` line, then the boss attacks again within 4 s. No FAULTED.", "forcing")
sc("TB7", G6, "Boss forcing 7: martial art / ninjutsu / burst spam (crash precedent TDG1)", BASE_OFF + ALLF + sq_forcers(100, 1000) + ["elite 1 700 0 100"],
   "SAVE FIRST. Use martial arts, ninjutsu and burst counters on the boss over and over, also while it winds up.",
   "No crash. If the game dies, send Nioh3EngineFix-crash-*.txt and the last 50 log lines.", "forcing")
sc("TB8", G6, "Boss forcing 8: named boss file (few fast moves)", BASE_OFF + ALLF + sq_forcers(80, 2000) + ["elite 3 700 0 100"],
   "Fight this boss (a named-boss move file: very few quick pokes) for 3 min.",
   "Forced pokes either use one of its own moves or are skipped (`no fitting move`), never a move that looks borrowed. No FAULTED.", "forcing")
sc("TB9", G6, "Boss forcing OFF (everything back)", BASE_OFF + ["rx 0 0", "pr boss 0", "da on 0", "sq 0 0"], "Click when done.", "Log `CMD sq`, `CMD da on 0`.", "forcing")

# ---- aggression MAP (2026-12-05): the same passive player behaviour against many settings, measured by the AggMeter (aggmeter.h) -----------------------------
G7 = "7 Aggression map (measured)"
_AGX = []
AQ = ["rx 0 1", "rx 8 2", "am range 1200", "am win 15000", "am on 1", "am reset 1"]
AQHOW = ("Stand still in the open and ONLY guard / dodge for 90 s: do not attack, do not run. (The same behaviour every time is the whole point: I compare the numbers.) "
         "Then click 'SAVE + OPEN the log check'. Wait for the first enemy to arrive before you start counting.")
AQOK = "`AGG window:` lines every 15 s (coverage, gap, starts per enemy-minute, idle shares). I read and compare them; you need not judge feel here."
def _ag(id_, title, cfg, n, key):
    sc(id_, G7, title, BASE_OFF + AQ + cfg + spawn(*(["katana"] * n), dist=700), AQHOW, AQOK, "aggression")
    _AGX.append(id_)
_ST = ["ga 0 0", "rx 0 0"]
_GA = ["ga 0 1", "ga 1 3", "ga 4 400", "ga 6 0", "ga 7 1", "ga 8 100", "ga 11 100"]
_ag("AG1", "Aggression map 1: STOCK game, 3 katana", _ST, 3, "stock3")
_ag("AG2", "Aggression map 2: STOCK game, 1 katana (1v1 baseline)", _ST, 1, "stock1")
_ag("AG3", "Aggression map 3: GroupAI defaults (cap 3, stagger 400 ms), 3 katana", _GA, 3, "ga3")
_ag("AG4", "Aggression map 4: AggressionAll 200%, cap 3, stagger 400, 3 katana", _GA + ["ga 11 200"], 3, "agg200")
_ag("AG5", "Aggression map 5: AggressionAll 400% (ceiling), cap 3, stagger 400, 3 katana", _GA + ["ga 11 400"], 3, "agg400")
_ag("AG6", "Aggression map 6: permission only: cap 4, stagger 0, speed 100%, 3 katana", _GA + ["ga 1 4", "ga 4 0"], 3, "perm")
_ag("AG7", "Aggression map 7: permission + speed: cap 4, stagger 0, speed 200%, 3 katana", _GA + ["ga 1 4", "ga 4 0", "ga 11 200"], 3, "perm200")
_ag("AG8", "Aggression map 8: LiftRoles (everybody counts down at the nearest-enemy speed), cap 3, 3 katana", _GA + ["ga 5 1"], 3, "lift")
_ag("AG9", "Aggression map 9: speed 200%, ONE katana", _GA + ["ga 11 200"], 1, "agg200x1")
_ag("AG10", "Aggression map 10: speed 400%, ONE katana", _GA + ["ga 11 400"], 1, "agg400x1")
sc("AG0", G7, "Aggression map OFF (meter off, settings back)", BASE_OFF + ["am report 0", "am on 0", "ga 11 100"], "Click when done.", "Log `AGG TOTAL` and `CMD am on 0`.", "aggression")

# ---- bug retest (2026-12-08): the two bugs found 2026-12-07 - enemy BASES not repopulating after being thinned, and the HUD N/N -----------------------------
# counter not tracking mod-added enemies. Real open-world bases, not CE spawns: these only arm logging (campwatch + GroupAI/Reactions) and tell the
# player what to do in the open world. Only shrine rest has a proven signal (GameState()[2] rising edge, FINDINGS 2026-12-07 21:25/21:45); fast travel
# and Memories-repopulate have NO confirmed signal yet (TBR2 / TBR3 are log captures for me to analyze, not pass/fail judged by the player).
G8 = "8 Bug retest: base reinforcement + HUD counter"
BR_BASE = BASE_OFF + GA_ON + RX_ON + ["campwatch 1 80"]
sc("TBR1", G8, "Base reinforcement: thin + SHRINE REST retest (do this one first)", BR_BASE,
   "Walk to any enemy BASE you have not fully cleared yet (an ENEMYAREA / conquest marker on the map) and note its current N/N. Kill roughly half its "
   "defenders - do NOT fully clear it. Leave, go to a shrine, and rest (let the kneel animation finish all the way). Walk back to the base.",
   "Log shows one `ADDS LOAD COVER up` line for the rest (the proven shrine-rest signal), and after it new `CAMP + placement` lines inside the base's "
   "own radius - real reinforcements, not patrol wander from a neighbouring camp. On your return the HUD N/N should climb back up and the new adds "
   "should actually be there. Tell me pass or fail either way - this is the top-priority retest.", "base",
   note="Thin it, don't clear it - we're testing that defenders come back, not conquest completion. Note the base's name/area if you can, so I can line it up in the log.")
sc("TBR2", G8, "Base reinforcement: thin + FAST TRAVEL retest", BR_BASE,
   "Same setup as TBR1: thin a base's defenders without clearing it. Instead of resting at a shrine, fast travel away and then fast travel back (or to "
   "a shrine near it).", "No signal is confirmed yet for fast travel. Just play it and let the log run - I'll check whether the same `ADDS LOAD COVER "
   "up` edge fires, something else does, or nothing does. Tell me whether the reinforcements actually came back in-game.", "base")
sc("TBR3", G8, "Base reinforcement: Memories manual-repopulate retest", BR_BASE,
   "This time fully clear a base, then use Memories to manually repopulate it.",
   "No signal is confirmed yet for this either. Just play it with the log running, then tell me whether repopulating actually worked in-game - I'll "
   "check the log around that moment for anything that looks like a matching signal.", "base")
sc("THC1", G8, "HUD N/N counter: fresh base capture (BXPROBE, now logs on change only)", BR_BASE + ["eb 50 6 1"],   # BaseHold ON: the probe only runs while the conquest hook is installed
   "Find a completely FRESH, unthinned base with the HUD N/N counter visible (rest at a shrine first if you already touched it). Click this entry BEFORE you get "
   "within ~80 m. Part 1: engage and kill the defenders ONE AT A TIME, watching the counter after each kill - does it count down cleanly (7/7 -> 6/7 -> 5/7 ...) "
   "or jump around? Say out loud (note) which kill number anything odd happened on. Part 2: when our reinforcements / bosses have appeared, kill every NATIVE "
   "defender but leave one of OUR extras alive for ~20 seconds and watch the counter, then kill it. Finish by clearing the base.",
   "No pass/fail needed from you. Write down for each kill: counter before -> after, and whether an extra of ours was alive. The log now writes one `BXPROBE group-dead "
   "query` line only when a group's answer or caller CHANGES (it used to log every poll and ran out in 35 s), so a base kill = a handful of lines and the ones "
   "that matter (0 -> 1 flip, caller RVA) are all there. I correlate them with your notes.", "hud",
   note="Needs the 2026-12-08 11:15 build (BXPROBE change-only logging). If the log has zero BXPROBE lines the old asi is still loaded: run T7Z.")
sc("TRX1", G8, "Reactions sanity: opening punish actually fires", BASE_OFF + RX_ON + spawn("katana", dist=700),
   "Let the katana human close to engaged range, then use a healing elixir (or a talisman) right in front of it. Repeat a few times if nothing happens "
   "the first time.", "`REACT ... forced 0x..` log line: a nearby free enemy starts one of its own quick attacks shortly after your heal / item. If "
   "nothing fires after several tries, say so.", "reactions")

# ---- field boss chance validation (2026-12-08 10:20): elite.h's shared RNG was found to be statistically broken (2 successes out of 59 distinct -----
# field spawns at a 30% chance, vs ~18 expected) - fixed with a murmur3-style output mix (ElMix), and EliteChancePct raised 30 -> 60 (one global key,
# so it is already equal across regions by construction). Not yet validated in-game. These are data-collection passes, not pass/fail calls: just play
# and fight near as many 3+-member field spawns (open-field groups, NOT conquerable bases) as you can; I tally the distinct-spawn success rate from the log.
G9 = "9 Human boss frequency (gate deferral, 50 % field, bases 1-2)"
EB_BASE = BASE_OFF + GA_ON + RX_ON
sc("TEB1", G9, "Field boss chance: general open-world play (any region)", EB_BASE,
   "Play normally for 20-30+ minutes anywhere, engaging as many different field enemy groups (open-field spawns, 3+ members, NOT conquerable bases) as "
   "you can. No special action needed beyond playing and fighting - the more distinct groups you pass near, the better the sample.",
   "No pass/fail needed from you - I'll tally distinct field-spawn rolls from the log afterward and check the success rate lands near 60% (it was "
   "~3% before the fix). Tell me roughly how many groups you fought through, and whether you noticed more field bosses than last session.", "elite",
   note="This is a data-collection pass - just play normally. The more varied field spawns you pass near, the better the sample.")
sc("TEB2", G9, "Field boss chance: HEIAN-focused session", EB_BASE,
   "Same as TEB1, but spend this session specifically in a Heian-era region/mission, engaging as many 3+-member field groups as you can. Heian had "
   "the least data of any region so far, so this is specifically to build up a Heian sample.",
   "No pass/fail needed - I'll tally Heian-region successes the same way and compare the rate to the overall/Warring-States one to confirm there's no "
   "regional gap.", "elite")
sc("TEB3", G9, "Field spawns: human boss rate with 2+ humans (new gate timing)", EB_BASE,
   "Play 25-40 minutes in a region full of HUMAN enemies (Warring States / Bakumatsu / Keian open field; Heian too if you like). Walk up to as many open-field "
   "human groups (2+ humans, NOT conquerable bases) as you can and fight them. Do not rush past: approach each group normally.",
   "No pass/fail from you. Tell me roughly how many human groups you fought and how many human bosses you met. I tally from the log: `waiting (humans still "
   "loading in` lines (the new deferral), `adding` lines, and any remaining `only N human(s)` skips - target: about half of the groups that really have 2+ humans get a boss.", "elite",
   note="This is the first run of the deferred gate: the roll now waits until 2+ humans have loaded in (or you are within 40 m). EliteChancePct is 50, count radius 30 m.")
sc("TBO1", G9, "Bases with 2+ humans: 1-2 human bosses EVERY time", EB_BASE,
   "Visit at least 6 different conquerable bases (N/N counter) that have human defenders; include at least two that sit close together (within ~100 m or so) and approach "
   "them one after the other. Engage each normally. Also visit one yokai-only base.",
   "For each human base tell me: did 1-2 human bosses show up? (Yes/No per base.) Expected: yes every time, even when another base fired just before. The yokai-only base "
   "should get no human boss, only its own-type reinforcements. I check the log: `BASE ... adding`, no `base cooldown` skips for human bases, and the boss count per base is 1 or 2, never 3.", "elite",
   note="Bases roll 100 %, EliteBaseMin 1 / EliteBaseMax 2, base cooldown waived for bases with 2+ humans.")

# ---- enemy DEFLECT probe (2026-12-05; replaces the Jubei research: Jubei does NOT deflect, he uses the DLC hoko + shield guard points) ----------------------
# What the PLAYER's deflect is (from the logged deflects): guard raise 2080-2083 -> held guard 2061 -> within ~15 ms a 116x act (motions 1160-1163) -> dodge / other.
# The probe forces ONE katana through the same chain with ids from its own move file and logs what it really did. Order: TD1 (setup) -> TD2 ... TD6 -> TD7 (off).
TD_BASE = BASE_OFF + ["ec 0", "pr on 0", "pr log 1", "pr tracecm 800", "pr hitlog 1", "plog 1"]
sc("TD1", G6, "Deflect probe SETUP: 1 katana 5 m ahead, move trace + player log on", TD_BASE + spawn("katana", dist=500),
   "One katana should stand ~5 m ahead and stay idle-ish. The move trace is on (every move change of you and of enemies within 8 m). Do NOT click anything but TD2 ... TD6 and TD7 from now on: TD1 is the only entry that spawns, and TD7 removes it. "
   "If it attacks you, just keep out of reach or kill it and click TD1 again.",
   "`PRESSURE trace on` and `PRESSURE trace: enemy` lines (the katana spawned).", "deflect")
sc("TD2", G6, "Deflect probe A: forced guard -> deflect, set 0 (its own file), 300 ms", ["df auto 0 0 300"],
   "Stand ~3 m from the katana facing it. Click, then 1.5 s later hit it once or twice (light attack). Watch what the katana does: does it raise a guard? does it flash / spark / recoil? "
   "Tell me in words what you saw and whether your hit did damage. Repeat 3 times (click again each time).",
   "`DEFLECT probe: guard act 0x.. forced`, then `DEFLECT probe: deflect act 0x.. forced`, then `enemy act ... motion 1160..1163`. A hit during it: `PRESSURE hitlog` with `dmg 0 NULLIFIED` or a reaction.", "deflect")
sc("TD3", G6, "Deflect probe B: set 1, 300 ms", ["df auto 1 0 300"], "Same as TD2 with the second id set (another stance of the same file). Only needed if TD2 shows no `enemy act` change.", "Same lines as TD2.", "deflect")
sc("TD4", G6, "Deflect probe C: set 2 (the numbers you used yourself), 300 ms", ["df auto 2 0 300"], "Same as TD2 with the third id set. Only needed if TD2 and TD3 showed no change.", "Same lines as TD2.", "deflect")
sc("TD5", G6, "Deflect probe D: guard only, hold, set 0 (hit it while it guards)", ["df autohold 0"],
   "Click, then hit it with a light attack within 1 s, then a heavy. Does it block? Does it lose Ki? Does it recoil? Does your weapon bounce?",
   "`DEFLECT probe: guard act ... forced`, `enemy act ... motion 2061..`, `PRESSURE hitlog ... motion .. (GUARD)` and the enemy Ki value.", "deflect")
sc("TD6", G6, "Deflect probe E: ids typed by hand (the player's own numbers 0x623F -> 0x6244)", ["df run 0x623F 0x6244 300"],
   "Only if TD2-TD4 showed `no deflect set` for the katana's file or changed nothing. Same observation as TD2.", "Same lines as TD2.", "deflect")
sc("TD8", G6, "Capture YOUR deflect: let the katana attack, deflect it 3 times", ["pr hitlog 1", "plog 1", "pr tracecm 800"],
   "After TD1 (one katana, trace on). Do NOT hit it first: wait for it to attack you and DEFLECT its attack the way you normally deflect (the move that sparks and staggers it), 3 times. Also do one plain BLOCK (hold guard, take the hit) so the two can be told apart. "
   "Write which button / skill you used for the deflect and whether each one worked (spark + stagger) or failed. Then TD7.",
   "`PRESSURE trace: PLAYER act ... motion ...` lines around each attack; I look for the move that only appears on a successful deflect.", "deflect")
DFX_BASE = BASE_OFF + ["ec 0", "pr hitlog 1", "pr tracecm 800", "plog 1", "da reset 1", "da cd 1500", "da raise 0"]
sc("TDF1", G6, "Enemy deflect ON 100%: human boss (katana deflect moves), lead 4 frames", DFX_BASE + ["da chance 100", "da lead 4", "da on 1", "elite 84323 500 0 300"],
   "A barless human boss (Yagyu Jubei as a plain enemy, 300% HP) appears ~5 m ahead. Let him come to you. Attack him with SINGLE light attacks, about 2 s apart, 6-8 times (no combos). "
   "Before each of your hits lands the mod forces his guard-raise. WATCH: does he deflect you (spark, YOU recoil / stagger, your Ki drops) or just block, or take the hit? Write it per attack if you can.",
   "`DEFLECT ai: player attack act ...`, `FORCE raise ...`, then `SUCCESS` (deflect motion 2090-2094) or `no deflect` with what he did instead.", "deflect")
sc("TDF2", G6, "Enemy deflect: raise LATER (lead 2 frames)", ["da lead 2"],
   "Same boss, same single light attacks 5-6 times. Only needed if TDF1 showed no deflect.", "`CMD da lead 2`, FORCE / SUCCESS / no deflect lines.", "deflect")
sc("TDF3", G6, "Enemy deflect: raise EARLIER (lead 7 frames)", ["da lead 7"],
   "Same, 5-6 single light attacks. Only needed if TDF1 and TDF2 showed no deflect.", "`CMD da lead 7`, FORCE / SUCCESS / no deflect lines.", "deflect")
sc("TDF4", G6, "Enemy deflect: other raise variant (motion 2084), lead 4", ["da raise 4", "da lead 4"],
   "Same, 5-6 single light attacks. Only needed if TDF1-TDF3 showed no deflect.", "`CMD da raise 4`, FORCE raise 0x639E lines.", "deflect")
sc("TDF5", G6, "Enemy deflect FEEL: 50% chance, normal attacks and combos", ["da raise 0", "da lead 4", "da chance 50", "da cd 2500", "da fake 1"],
   "After TDG1 (boss still there). Fight him normally (combos are fine). About half of the eligible hits should get deflected, at most one every 2.5 s. Too often / too rare / unfair?", "`CMD da chance 50`; mix of `roll failed` and `FORCE raise` lines.", "deflect")
sc("TDG1", G6, "Enemy deflect FAKE 100%: forced raise + the block turned into a deflect (recoil on you)", DFX_BASE + ["da chance 100", "da lead 4", "da fake 1", "da kidmg 250", "da recoil 0x2723", "da on 1", "elite 84323 500 0 300"],
   "The same barless human boss appears ~5 m ahead (TDF1-TDF4 proved a forced raise alone only BLOCKS). Now when your hit lands on his forced raise, the mod plays HIS deflect move, gives his Ki back, takes 250 Ki from YOU and forces YOUR recoil (a guessed move id). "
   "Single light attacks ~2 s apart, 6-8 times. WATCH: does it look like a deflect (spark? his deflect animation?), do YOU recoil, does your Ki bar drop? Anything broken (T-pose, stuck, wrong animation, crash)?",
   "`DEFLECT ai: FAKE deflect ... enemy forced deflect act 0x639F ... player Ki A -> B ... player recoil 0x2723 forced`.", "deflect")
sc("TDG2", G6, "Enemy deflect FAKE without forcing YOUR recoil", ["da recoil 0"],
   "Only if TDG1 made your character do something wrong. Same single light attacks 5-6 times.", "`CMD da recoil 0`, FAKE lines with `player recoil 0x0 (off)`.", "deflect")
sc("TDS1", G6, "Native deflect hunt: memory snapshots of YOUR guard tap vs HIS forced guard raise", DFX_BASE + ["da chance 100", "da lead 4", "da fake 0", "da recoil 0", "da on 1", "ds on", "elite 84323 500 0 300"],
   "Same barless boss appears ~5 m ahead. FIRST, before he reaches you: TAP guard 3 times, about 1 s apart (quick taps, do not hold). "
   "THEN hit him with 3 SINGLE light attacks about 2 s apart (normal stance attacks only, NO martial arts). He will only block this time (fake is off): that is expected. Then click TDS9.",
   "24 lines `DSNAP: saved ...Nioh3DeflectSnap_P0_0.bin` ... `_P2_3.bin` (your 3 guard taps) and `_E0_0.bin` ... `_E2_3.bin` (his 3 forced raises).", "deflect")
sc("TDP1", G6, "REAL deflect test: give his forced raise the game's own deflect window (ctrl+0xEC0 = 1, +0xEC4 = 19)", DFX_BASE + ["da chance 100", "da lead 4", "da fake 0", "da recoil 0", "da on 1", "dp 2 0xEC0 8 0x419800003F800000 0", "elite 84323 500 0 300"],
   "Same boss. The snapshot diff found the game's deflect window on YOUR controller: two numbers that start when you tap guard (frames since the tap / frames left, 1 and 19) and are never set on him. Now the mod writes them on him right after his forced raise, NO fake. "
   "Hit him with 5-6 SINGLE light attacks ~2 s apart (stance attacks only). WATCH: a REAL deflect (spark, you recoil) or just a block?",
   "`DPOKE: enemy ... region 2 +0xEC0`, then `DEFLECT ai: SUCCESS` (= the game deflected by itself) or `no deflect`.", "deflect")
sc("TDP2", G6, "REAL deflect test 2: same window, held for 200 ms", ["dp 2 0xEC0 8 0x419800003F800000 200"],
   "Only if TDP1 only blocked. Same boss, 5-6 single light attacks.", "`CMD dp: ... hold 200 ms`, SUCCESS or no deflect.", "deflect")
RD_BASE = DFX_BASE + ["da reset 1", "da chance 100", "da lead 4", "da native 1", "da fake 0", "da read 1", "da boss 0", "da rep 3", "da repwin 7000", "da rotwin 10000", "da cycle 5", "da mmin 2000", "da mmax 4999", "da follow 2000", "da cd 0", "da intr 1", "da on 1"]   # cd 0 / intr 1 LAST: DFX_BASE sets cd 1500, which silently overrode CooldownMs=0 in the 14:xx test
sc("TDR1", G6, "Boss deflect by PATTERN READ: repeats (and varied offence = no deflects)", RD_BASE + ["elite 84323 500 0 300"],
   "The barless human boss appears ~5 m ahead. PART A (about 15 s): fight him with VARIED attacks, never the same one 3 times, different stances, light and heavy mixed. He should NOT deflect. "
   "PART B: then use the SAME single attack again and again (pause a moment between presses so it does not chain into a combo), 5-6 times within a few seconds. From about the 4th one he should deflect it. Note what you saw in A and B, and what HE does right after each deflect (counter-attack? back off? idle?).",
   "`DEFLECT ai: PATTERN READ ... REPEAT: act 0x.. started 3 times in the last N s`, `deflecting on the read`, `SUCCESS`, `evidence cleared`; no PATTERN READ lines during part A.", "deflect")
sc("TDH1", G6, "Deflect on a NON-boss human (one katana soldier): spam = deflected, varied = not", RD_BASE + spawn("katana", dist=500),
   "One ordinary katana soldier appears ~5 m ahead (no boss bar). PART A (15 s): fight with VARIED attacks, never the same one 3 times. He should NOT deflect. "
   "PART B: use the SAME single attack 5-6 times (pause between presses). From about the 4th he should raise his guard at exactly the right moment (he has no deflect animation, so you get BOUNCED BACK with a Ki loss instead) and keep doing so while you repeat it. Then stop for 7+ s and repeat it again: it should take 3 presses to be read again. Also note whether he feels MORE defensive/aggressive when you spam (we have not built that yet).",
   "`DEFLECT ai: PATTERN READ ...`, then `FORCE SOFT (guard start, fake deflect) raise 0x4E3B ...` and `FAKE deflect at +.. ms`; no reads during part A.", "deflect")
sc("TDR2", G6, "Boss deflect by PATTERN READ: rotation loops", RD_BASE + ["elite 84323 500 0 300"],
   # 2026-12-07 fix: was just ["da reset 1"] and relied on TDR1's boss surviving. The shared per-scenario
   # BASE_OFF reset (every scenario's preamble, "da on 0" among others) always turns the hook off before a
   # scenario's own cmds run, so with no "da on 1" here the hook stayed off for the whole test no matter what
   # the boss did. Now rebuilt from RD_BASE (same re-enable + config as TDR1) with its own independent boss spawn.
   "A fresh barless human boss appears ~5 m ahead (independent of TDR1's). Pick 3 or 4 DIFFERENT attacks (e.g. high light, mid heavy, low light, mid light) and do them in the same order as a loop: loop 1, loop 2, then start loop 3. The FIRST move of loop 3 should be deflected. Then try the same 3-hit combo string twice in a row and start it a third time. Again note what he does right after each deflect.",
   "`PATTERN READ ... ROTATION of 3/4: [0x.. 0x.. ...] seen twice in N s`, then FORCE / SUCCESS.", "deflect")
sc("TDR3", G6, "OPTIONAL edge cases: martial arts, ninjutsu, arts gauge (SAVE FIRST: a martial art crashed the game once)", RD_BASE + ["da mmax 5999", "elite 84323 500 0 300"],
   # 2026-12-07 fix: same cause/fix as TDR2 above - rebuilt from RD_BASE with its own boss spawn instead of
   # ["da reset 1", "da mmax 5999"] alone, which left the hook off and depended on TDR1's boss still being alive.
   "A fresh barless human boss appears ~5 m ahead (independent of TDR1's / TDR2's). ONLY if you accept a possible crash (13:53 a martial art crashed the game when the old hook answered it; now the game's own deflect window is used, which may behave differently). "
   "1) Use the SAME martial art 4 times within ~7 s: the 4th may be deflected. 2) Throw the same ninjutsu / shuriken at him 4 times: expected NO deflect (not a melee attack). 3) After any deflect, look at your arts gauge: did it change?",
   "`PATTERN READ ... act 0x63..` with motion 5xxx and FORCE / SUCCESS for the martial art; no PATTERN READ for ninjutsu throws.", "deflect")
sc("TEV1", G6, "Boss PERFECT EVADE (ninja weapons): Blood-Spurting Ogin (claws), her own dodges learned live", RD_BASE + ["da ev 1", "da evtest 0", "da evlearn 1", "da evlead 6", "da evback 60", "elite 314396 500 0 300"],
   "2026-12-08 user design: bosses with NINJA weapons (ninja sword, dual ninja swords, hatchets, talons, kusarigama, splitstaves, tonfas) do not deflect, they PERFECT-EVADE: a dodge at the last possible moment (no Ki), triggered by the same pattern read as the deflect. "
   "Test boss: Blood-Spurting Ogin (claws), ~5 m ahead. Her move file is not in the move sheet, so the mod LEARNS her dodge acts from the dodges she makes by herself: PART 0 (until the log shows `evade learn` lines, usually 10-30 s): just fight her normally and let her dodge a few times. "
   "PART A (15 s): varied attacks, never the same one 3 times: she must NOT evade. "
   "PART B: the SAME single attack 5-6 times (pause between presses so it does not chain): from about the 4th she should dodge away (or sideways) just before your hit lands, with no damage and no Ki loss. WATCH: does the dodge start at the right moment (not too early, not after the hit), "
   "does your hit pass through her, does she counter or stand still afterwards, any T-pose / stuck / wrong animation?",
   "`DEFLECT ai: boss .. runs move file XXXXXXXX` (HER FILE KEY), `evade learn: ... own dodge act`, `PATTERN READ ...`, `evading on the read`, `FORCE EVADE dodge 0x.. on enemy ...`, `EVADE: enemy ... is dodging (act .. motion 109x)`, then `after evade +.. ms` lines; `no evade` lines say the dodge act never started.", "deflect")
sc("TEV2", G6, "Perfect-evade WINDOW hunt on Ogin: memory snapshots of YOUR dodges (plain vs perfect evade) and HER forced dodges", RD_BASE + ["da ev 1", "da evtest 0", "da evlearn 1", "da evlead 6", "ds evade", "elite 314396 500 0 300"],
   "The deflect worked by writing two numbers in the controller (the first ~20 frames of a guard); the perfect evade has the same kind of window in the first ~15 frames of a dodge. This captures it. Switch to NINJA style with a ninja weapon. Blood-Spurting Ogin appears ~5 m ahead. "
   "FIRST (while she is far / not attacking, or between her attacks): do 3 plain dodges (directional, about 2 s apart). THEN let her attack and do 3 dodges timed at the last moment so the game gives you the PERFECT EVADE (the 'Perfect Evade!' award). "
   "Then, once the log has shown `evade learn` lines, hit her 3 times with single light attacks about 2 s apart so her forced dodges are captured too (the same hook as TEV1). Then click TEV9.",
   "`CMD ds evade -> snapshots ARMED (player dodges ...)`, `DSNAP: saved ...Nioh3DeflectSnap_P0_0.bin` ... `_P5_3.bin` (your 6 dodges) and `_E0_0.bin` ... `_E2_3.bin` (her 3 forced dodges). I diff them offline with tools_ce/diff_evade_snaps.py.", "deflect")
sc("TEV9", G6, "Perfect-evade tests OFF (hook off, probe off, learn off)", BASE_OFF + ["ds off", "dp off", "da evtest 0", "da evlearn 0", "da on 0", "pr hitlog 0", "plog 0"], "Click when done.", "`CMD ds off`, `CMD da evlearn 0`.", "deflect")
sc("TDS9", G6, "Deflect tests OFF (hook off, martial arts excluded again, trace off)", BASE_OFF + ["ds off", "dp off", "da mmax 4999", "da on 0", "pr hitlog 0", "plog 0"], "Click when done.", "`CMD ds off`.", "deflect")
sc("TDF9", G6, "Enemy deflect OFF (and trace / player log off)", BASE_OFF + ["da on 0", "pr hitlog 0", "plog 0"], "Click when done.", "`CMD da on 0`.", "deflect")
sc("TD7", G6, "Deflect probe OFF (trace + player log off, test enemies removed)", BASE_OFF + ["df off", "pr hitlog 0", "plog 0"],
   "Click when done.", "Log `CMD df off`, `CMD pr hitlog 0` and `CMD plog 0`.", "deflect")

sc("TE1", G6, "Base elites DRY RUN (2-3 bosses + reinforcements at every enemy base)", BASE_OFF + ["ep 0 1 2 3", "ec 1 1 100 100"],
   "Go to the Ikeda Ferry base (NE of the Mezuki field boss, the one with the kodama and the 7/7). Stop ~100 m away for 20 s, then walk in. Nothing spawns.",
   "`ELITE camp N (..., BASE) ... would add 1/3 ...` lines: 2 or 3 DIFFERENT bosses, plus a `reinforcements` count line (about half the live enemies, max 6).", "elite base")
sc("TE2", G6, "Base elites LIVE: 2-3 bosses + extra soldiers (BaseHold OFF)", BASE_OFF + GA_ON + ["ep 1 1 2 3 30 25 20 10", "ec 1 0 100 100", "eb 50 6 0"],
   "Same base. 2-3 bosses on the far side, fanned out, no bars, PLUS a handful of plain soldiers behind them. Fight what you like. Note: how crowded does it feel (too many? readable?) and does the base counter reach 0/7 when YOU kill the stock 7 (the extras may still stand).",
   "`ELITE camp ... adding 1/3`, `-> 0x... owner` per boss; reinforcement spawn lines; `ELITE pocket N` lines. Tell me: loot plain? stuck spawns? did the base counter change / did the base fall early?", "elite base")
sc("TE4", G6, "Base conquest HOLD probe (BaseHold ON): does the base wait for the extras?", BASE_OFF + GA_ON + ["ep 1 1 2 3 0 0 0 0", "ec 1 0 100 100", "eb 50 6 1"],
   "Same base. Kill ONLY the stock soldiers first and leave at least one extra (boss or soldier) alive. Look at the base counter / banner: the base must NOT be conquered while an extra lives. Then kill the extras: it should fall within ~1 s. If it falls early, or never falls after everything is dead, say which.",
   "`base group candidate id`, `BaseHold: camp N local group id(s)`, `BaseHold: camp N extras alive` then `all dead`. The ids tell me whether the group guess was right.", "elite base")
sc("TE3", G6, "Elites OFF", BASE_OFF + ["ec 0", "ep 0 1 2 3", "eb 50 6 0"], "Click after TE1 / TE2 / TE4.", "Log `CMD ec` and `CMD ep`.", "elite base")
sc("TA1", G6, "Adds tweak: chance 100%, count 200%", BASE_OFF + GA_ON + ["ad 1 1 100 200"],
   "Dry run: walk toward a lone yokai or small yokai group in the field. Check the logged number of adds is doubled (max 4). Then click again with live (edit not needed: use TA2).", "`ADDS pocket ... would add N add(s) (proposal M, count 200%)`.", "adds")
sc("TA2", G6, "Adds live, chance 50%, count 100%", BASE_OFF + GA_ON + ["ad 1 0 50 100"],
   "Live: walk to several lone yokai. Roughly half of them should get company.", "Mix of `adding` and `tweak chance 50% -> no adds this visit` lines.", "adds")
sc("TAD1", G6, "All-groups adds LIVE: open world + main / side scrolls (25 / 33 / 50 % of 1 / 2 / 3+ groups)", BASE_OFF + GA_ON + ["ad 1 0 100 100"],
   "WALK or JOG up to groups (running past at 70 m shows nothing: adds spawn at the far edge of the group, which streams in at ~70 m). Walk the open world (or run a main / side mission) and approach groups of enemies from 30-60 m. About a quarter of single enemies, a third of pairs and half of bigger groups should get 1-3 extra enemies of THE SAME TYPE beside them, standing on the far side from you (no pop-in in front of you). Humans get human adds, yokai get yokai adds. Walk past 8-10 groups and write how many got company and anything odd (adds in walls, wrong types, boss bars).",
   "`ADDS pocket N (solo|pair|group): anchor ... -> adding K add(s)` then `ADDS pocket N add k char C -> 0x... owner O`; no boss bar on the adds; they fight like normal enemies.", "adds")
sc("TAD2", G6, "Shrine rest: the world refreshes AND the adds roll again", BASE_OFF + GA_ON + ["ad 1 0 100 100"],
   "1) Approach a group until you see it got adds (TAD1). 2) Walk to a shrine and REST. 3) Watch the log: `ADDS LOAD COVER up ...` appears when the load starts. 4) Walk back to the same group from 30+ m: the natives are back and it rolls again (it may or may not get adds this time: repeat with 3-4 groups; some must get them again). Also die once near a group and check the same log line.",
   "`ADDS LOAD COVER up (rest / death / warp / reload): N pocket state(s) cleared` on every rest and death, then new `ADDS pocket ... adding` lines for groups you visit again; no leftover adds standing from before the rest.", "adds")
sc("TAD3", G6, "Forced rules: Mikoshi Nyudo gets lesser yokai, Gaki Chief gets gaki only", BASE_OFF + GA_ON + ["ad 1 0 100 100"],
   "In the OPEN FIELD find a Mikoshi Nyudo (Bakumatsu / Heian / Edo fields; 8 pockets) and walk up from 30-60 m. It must ALWAYS get 2 extras: gaki or skeleton warriors that live nearby (never anything else). A Gaki Chief (Edo ruins camp, 2 pockets) must always get 2 GAKI and nothing else. Lesser crucibles are excluded. Write what you found.",
   "`ADDS pocket N (forced Mikoshi (lesser yokai))` / `(forced Gaki Chief (gaki only))` followed by `adding 2 add(s)` and the spawned chars; Mikoshi adds are Gaki / Thorned Gaki / Skeleton (Warrior), Chief adds are Gaki / Thorned Gaki.", "adds")
sc("TF1", G6, "Flanking: plan log only (3 katana)", BASE_OFF + GA_ON + ["fk log 1", "fk move 0", "fk on 1"] + _fight,
   "Fight the three katana for ~40 s. Nothing moves; the mod only logs where it WOULD send idle enemies.", "`FLANK plan: enemy ... slot ...` lines. Do the slots look sensible (spread evenly round you)?", "flank")
sc("TF4", G6, "Flank probe: game's own 'go to position' on a PLACED enemy (the all-enemy mover)", BASE_OFF + ["fk on 0", "fk log 1", "fk goto"],
   "SAVE FIRST. Stand 4-9 m from a normal field enemy that has NOT noticed you yet (placed in the world, not spawned by us), ideally a lone one, in the open. Click once. After the click it is told to walk to a point 60 degrees round you. WATCH 5 s: does it walk there? does it ignore it and attack? does it freeze?",
   "`CMD fk goto: enemy ... (entry ...)`, then four `FLANK goto probe +500/1500/3000/5000 ms` lines: the distance to the point should FALL if it walked. Tell me what you saw.", "flank")
sc("TF2s", G6, "Flank probe setup: one lone katana 9 m away (spawned)", BASE_OFF + ["fk on 0"] + spawn("katana", dist=900),
   "Click this first and wait until the katana has appeared (~3 s). Then click TF2a, TF2b, TF2c, TF2d (respawn with TF2s if it dies or stays busy). These are the real directional steps (motions 1080-1083).", "A katana stands ahead.", "flank")
for _id, _hx, _m in (("TF2a", "0x4E54", 1080), ("TF2b", "0x4E55", 1081), ("TF2c", "0x4E56", 1082), ("TF2d", "0x4E57", 1083)):
    sc(_id, G6, f"Flank step probe: {_hx} (motion {_m})", ["fk on 0", f"fk try {_hx}"],
       f"The lone katana from TF2s. It is turned toward a point round you and forced to play {_hx}. WATCH: does it step, and in WHICH direction relative to the point (toward it, away, left, right)? Write that down.", f"`CMD fk try {_hx}`. Tell me the direction it moved.", "flank")
sc("TF3", G6, "Flanking LIVE with a forced step (front -> sides -> back)", BASE_OFF + GA_ON + ["fk move 0x4E54", "fk on 1"] + _fight,
   "Only after TF2 found which id steps TOWARD the slot (the entry uses 0x4E54; edit it if another id was right). Fight 3 katana; the idle ones should take your sides, then get behind you, while one attacks from the front.", "`FLANK move:` lines; enemies visibly end up on different sides.", "flank")
sc("TP4", G6, "Pressure OFF", BASE_OFF + PR_DEFAULTS + ["pr on 0", "pr hitlog 0", "pr reset 1"], "Click after the pressure tests.", "Log `CMD pr`.", "pressure")
sc("TP5", G6, "1v1 baseline, heat OFF (one katana)", PR_BASE + PR_DEFAULTS + ["pr on 0"] + spawn("katana", dist=600),
   "Fight ONE katana for 2-3 min the way you normally would: combos, pauses, dodges. Heat is off, so this is the stock feel.",
   "Just play. Tell me: how often does it attack on its own, does it ever stand there doing nothing?", "pressure")
sc("TP6", G6, "1v1 heat ON, defaults (one katana)", PR_BASE + PR_DEFAULTS + ["pr on 1", "pr hitlog 0"] + spawn("katana", dist=600),
   "Same fight as TP5. Chain 5+ hits, pause, chain again. Judge: does it get MORE aggressive as you chain (tighter pokes, faster follow-ups) without feeling like it reads your buttons?",
   "`PRESSURE ... heat` lines, `STEP OUT` / `REVERSAL`. Tell me: better, same or worse than TP5, and any moment that felt cheap.", "pressure")
sc("TP7", G6, "1v1 heat STRONG (agg 50/heat, escape 40%+20/heat, aggmax 400)", PR_BASE + PR_STRONG + ["pr on 1"] + spawn("katana", dist=600),
   "Same fight, harsher numbers. Find where it tips from sharp to unfair.", "More STEP OUT / REVERSAL than TP6. Tell me the heat level (1-6) where it started to feel cheap - heat 5 and 6 are no longer identical (aggmax raised to 400 for this preset, 2026-12-07).", "pressure")
sc("TPG1", G6, "GROUP heat ON (3 katanas, strong preset)", PR_BASE + PR_STRONG + ["pr on 1", "pr grp 1", "pr capplus 0", "pr guar 0"] + spawn("katana", "katana", "katana", dist=700),
   "3 katanas. Chain one of them for 6+ hits (heat 3+), then step back or keep fighting. Judge: do the OTHER two now come at you faster / more often than before the combo? Fight about 2 minutes, chaining now and then.",
   "`CMD pr grp 1`, `PRESSURE` heat lines, GROUPAI log: aggression % applied to un-hit enemies. Tell me: did the unhit ones get noticeably busier?", "pressure")
sc("TPG2", G6, "GROUP heat OFF, same fight (A/B baseline)", PR_BASE + PR_STRONG + ["pr on 1", "pr grp 0", "pr capplus 0", "pr guar 0"] + spawn("katana", "katana", "katana", dist=700),
   "Same fight as TPG1 with group heat off (old behaviour: only the one you hit is sped up). Compare the feel with TPG1.", "`CMD pr grp 0`. Tell me: TPG1 vs TPG2, any difference?", "pressure")
sc("TPH1", G6, "HEAT EXTRAS (3 katanas, strong preset, group heat, +1 attacker at heat 3, guaranteed reversal at heat 4)", PR_BASE + PR_STRONG + ["pr on 1", "pr grp 1", "pr capheat 3", "pr capplus 1", "pr guar 4", "pr guarcd 1200"] + spawn("katana", "katana", "katana", dist=700),
   "Same fight as TPG1 plus the heat extras. Chain one enemy to heat 3+ (about 5 hits), then disengage / keep fighting.", "At heat 3+ up to 3 enemies may attack at once (cap 2+1); at heat 4+ every stagger exit is followed by a STEP OUT / REVERSAL (1.2 s cooldown). Tell me: does it finally feel hotter than TPG1?", "pressure")

GT_BASE = BASE_OFF + sq_roles_only() + ["gt 1000 380 5000"]
_tg_how = ("RANDOM enemy (the table picks one that is not used yet; CE shows its name). It appears ~3.5 m ahead. Stand still and HOLD GUARD for 1 full second and keep holding. "
           "It should now start its CATCH move (RE-RUN 2026-12-07 19:10: the first run forced the bare throw = partial animation; now the catch that leads into the throw is forced) and, if the catch connects, the full grab plays (you may be grabbed: that is the test). Watch: does it start a grab at all, does it reach you, does the grab connect. Then release guard, wait 6 s, hold again once more. Write the enemy name and what you saw.")
_tg_ok = "`GRABTEST: guard held ... forcing 0x.. (INITIATOR / catch-like / NO INITIATOR DATA ...) FORCED`, then `GRABTEST +250/+1000/+2200 ms` lines and a final `GRABTEST RESULT ... REACHED / NOT reached` line. Tell me for each: started / reached you / connected (a full animation with a hitbox = real)."
for _i in range(1, 5): sc(f"TGY{_i}", G6, f"Turtle grab: random YOKAI #{_i}", GT_BASE, _tg_how, _tg_ok, "grab", rand="y")
for _i in range(1, 5): sc(f"TGH{_i}", G6, f"Turtle grab: random HUMAN #{_i}", GT_BASE, _tg_how, _tg_ok, "grab", rand="h")
sc("TGC1", G6, "GRAB CAP: three grab-capable yokai, only one may grab at a time", BASE_OFF + GA_ON + sq_only(5, 100, 2500) + spawn("jailer_big", "jailer_small", "yoki", dist=350),
   "Three yokai with grabs stand ~3.5 m away. HOLD GUARD for 2+ seconds and keep holding (let them come). The anti-turtle rule now tries to send grabbers at 100% chance; only ONE grab may be running at a time. Write down: did two ever grab you together? Then release and repeat once.",
   "`SQUAD R17 ... forced` lines no closer together than the grab lasts, and `grab refused (grab cap 1: another enemy is already grabbing)` when a second one tried. Tell me if two grabs ever overlapped.", "grab")
sc("TGX", G6, "Turtle grab test OFF", ["gt 0", "sq 0 0", "despawn all"], "Click after the grab tests.", "`CMD gt: grab test off`.", "grab")

sc("TP8", G6, "1v1 human boss, heat ON (field boss class)", PR_BASE + PR_DEFAULTS + ["pr on 1", "pr boss 1", "elite 1 700 0 100"],
   "Fight one boss alone for 3-5 min. Chain him, back off, bait him. Judge: attack rate, how fast he re-engages after you stop, whether he ever idles.",
   "`PRESSURE ... heat` lines for the boss. Tell me: was he as aggressive in the second half as the first? Any dead time?", "pressure")
sc("TP9", G6, "1v1 attack-rate observation (3 min, no heat, no tricks)", PR_BASE + PR_DEFAULTS + ["pr on 0", "sq 0 1", "sq 1 1"] + spawn("katana", dist=600),
   "Stand your ground and only guard / dodge for 60 s, then attack for 60 s, then run around for 60 s. I count its attacks per phase from the log.",
   "Attack-rate lines in the log. Tell me whether it ever hesitates when you are facing away or out of view (it must not).", "pressure")


# ---- automatic log checks (evaluated by the CE table on the log segment of one scenario) ----------------------------------------------
# (label, Lua pattern, min count, kind): must = needs >= min matching lines, forbid = must have none, info = just count, distinct = needs >= min DIFFERENT
# values of the pattern's first capture. Patterns are Lua patterns: lp() escapes a literal.
import re
def lp(t): return re.sub(r"([%^$()%.\[\]*+\-?])", r"%\1", t)
M, F, I, D = "must", "forbid", "info", "distinct"
EXP, EXP_SESSION = {}, set()
def ex(id_, *checks, session=False):
    EXP[id_] = list(checks)
    if session: EXP_SESSION.add(id_)
for i_ in _AGX: ex(i_, ("meter on", "CMD am on", 1, M), ("window lines", "AGG window", 1, M), ("no FAULTED", "FAULTED", 0, F))
GAC = ("group turns counter lines (GROUPAI checks ...)", "GROUPAI checks", 1, I)
ex("T00", ("Training loaded", "Nioh3Training probe loaded", 1, M), ("GROUPAI ini line", "GROUPAI ini", 1, M), ("REACT ini line", "REACT ini", 1, M),
   ("SQUAD ini line", "SQUAD ini", 1, M), ("ENCOUNTER ini line", "ENCOUNTER ini", 1, M), ("ADDS ini line", "ADDS ini", 1, M),
   ("no 'prologue mismatch' (a hook refused on this game build)", "prologue mismatch", 0, F), session=True)
ex("T02", ("3 spawn requests", "SPAWNQ start", 3, M), ("3 actors appeared in the actor table", "SPAWN actor #%d+ appeared in table", 3, M),
   ("3 DIFFERENT CreateDynamic owners", "CreateDynamic%(owner (%d+)%)", 3, D), ("no 'SPAWNQ WARNING owner' (one actor per owner)", "SPAWNQ WARNING owner", 0, F),
   ("enemies made aware of you (SetAwareFlg)", "SetAwareFlg applied", 3, I), GAC)
for i in ("T03", "T04", "T05", "T06", "T10", "T11", "T12", "T14", "T15"): ex(i, GAC)
ex("T05", ("3 spawn requests", "SPAWNQ start", 3, M), GAC)
for i in ("T20", "T21", "T22", "T23", "T24"): ex(i, ("punish lines (REACT ... forced 0x..)", "REACT .*forced 0x", 1, M), ("no 'no move' storm", "REACT .*no move", 0, I))
ex("T3A", ("squad rule lines", "SQUAD R%d+ ", 1, I), ("punish lines", "REACT .*forced 0x", 1, I), GAC)
ex("TBR1", ("shrine-rest load-cover edge", "ADDS LOAD COVER up", 1, I), ("camp members appearing after it", "CAMP %+ placement", 1, I), session=True)
ex("THC1", ("BXPROBE query lines (change-only logging)", "BXPROBE group%-dead query", 1, M), ("BaseHold group answers held / released", "BaseHold: camp", 1, I), ("base reinforcements added", "reinforcement%(s%) of the base", 1, I), session=True)
ex("TRX1", ("punish line", "REACT .*forced 0x", 1, M))
ex("TEB1", ("distinct field-spawn ids evaluated (approximate - I do the real tally by hand)", "camp (%d+)", 1, D), session=True)
ex("TEB3", ("field human bosses added", "adding %d+/%d+", 1, I), ("deferrals (waiting for humans to load in)", "waiting %(humans still loading in", 1, I), ("remaining human-gate skips", "only %d+ human%(s%)", 1, I), session=True)
sc("TNP1", G9, "Friendly NPC probe v2 (Bakumatsu hub) + Eternal Rift exemption", BASE_OFF,
   "PART 1 (about 3 min): fast travel to the Bakumatsu hub (the town with the friendly NPCs: Ine, Oryo, Takasugi, Glover...). Walk slowly past EVERY NPC you can find, then stand still near a group of them for 30 s. "
   "PART 2: do the same in one NPC area of Warring States. PART 3 (2 min): the Eternal Rift - walk around / fight a bit.",
   "Tell me if ANY elite or add spawned in the Rift (should be none) and whether anything spawned next to NPCs. I read the `ELITE seen actor` lines (one per distinct enemy with its TEAM, move file and flags) to find what separates friendly NPCs from enemies, and the `Eternal Rift (Hazama)` line.", "elite",
   note="Last run's probe read the wrong field (actor+0x2B8 is a drifting number, not a char id) and filled its 300-line cap in the first area, so no hub data was captured. This version logs per actor with its team and has room for 600. NPCs are still counted as humans in this build.")
G10 = "10 HUD N/N counter finder (memory search + hardware watch)"
sc("THB1", G10, "BaseHold proof: base must NOT complete while an add of ours lives", BR_BASE + ["eb 50 6 1"],
   "Restart the game first (NEW asi v12). Last run the conquest was held correctly but never released after you killed the adds; this build logs the state of every add every 5 s and has a fail-safe, so the log will tell me why. Go to a FRESH base with the N/N counter (rest at a shrine first if you touched it). Click this entry BEFORE you get within ~80 m. "
   "Fight until our reinforcements have appeared (counter goes above 7, e.g. 0 / 9 is fine, or you see extras of ours). Then kill EVERY native defender but leave at least ONE extra of ours alive and stay near it for about 30 seconds without killing it. "
   "Look: the base must NOT show as conquered (no completion jingle / reward / label change). After 30 s kill the last extra, then wait up to ~2 minutes near the base. It should complete about 2 s after the last add dies; if nothing happens, wait the 2 minutes (the fail-safe releases it) and tell me what you saw.",
   "Tell me: (1) did the base complete while an extra was still alive (yes/no, and what you saw), (2) did it complete after the last extra died. I check the log for `HELD` and the held-answer counter.", "hud",
   note="Why: the 14:47 run showed the base cleared with an add alive and the old group-dead hook never saw a flip. The new hook watches the EnemyArea clear flag (+30A760); the log line `EAPROBE` shows when the area flips and `BaseHold: area N just became CLEAR ... HELD` when we veto it. `AREADONE vetoed` = we blocked the conquer, `AREADONE extras dead` = it was performed once the adds were gone.")
ex("THB1", ("area-clear hook installed", "area%-clear hook installed", 1, M), ("conquer vetoed while an add lived", "AREADONE vetoed", 1, M), ("conquer performed after the last add died", "AREADONE extras dead", 1, M), ("extras all dead -> released", "extras all dead: conquest released", 1, M), session=True)
ex("TNP1", ("NPC probe: seen actor lines", "ELITE seen actor", 5, M), ("Eternal Rift exemption line", "Eternal Rift %(Hazama%)", 1, M), session=True)
sc("TNP2", G9, "Confirm: NPC areas stay quiet, mage / ninja groups count as humans", BASE_OFF,
   "PART 1 (3 min): the Bakumatsu hub: walk through the NPCs again and stand among them for 30 s. Nothing should spawn (no boss, no adds). "
   "PART 2 (15-25 min): play open field in an area with Onmyo Mages or Ninjas (Heian / Edo for mages, Bakumatsu / Edo for ninjas): fight mage-only and ninja-only groups of 2+ and mixed groups with mages or ninjas.",
   "Tell me: did ANYTHING spawn next to the hub NPCs (should be no)? How many mage / ninja groups did you fight and did human bosses show up in them (about half should)? I read the `hum` counts per camp and the `waiting` / `adding` lines.", "elite",
   note="Adds and the elite gate now ignore friendly NPCs (player team / neutral team). Mages and ninjas are flagged human in the squad-rule data, so every human-only rule sees them too.")
ex("TNP2", ("elite / add decisions logged", "ELITE camp", 1, I), ("adds from NPC anchors (should be none near hub NPCs)", "ADDS pocket", 0, I), session=True)
G11 = "11 Sign-off pass 2026-12-08 (ini now has squad rules, reactions levers, pressure ON)"
sc("TSQ1", G11, "Squad-rule soak: 16 squad rules + stronger reactions + combo pressure", ["sq 0 1", "sq 1 1"],
   "Open it only when you want the squad rules tested. Restart the game first (asi v15b). Click this entry: it switches `[SquadRules]` ON for this session (master + log; the 16 rule switches are already 1 in the ini; no ini edit needed). Then play normally 20-30 min in the open world with groups of 2-5 humans and some yokai. Heal / use an item / switch weapon in front of enemies a few times.",
   "Tell me how it FEELS: more aggressive but readable? Anything cheap, repetitive or scripted-looking (a rule firing too often)? Any freeze or crash? I read the `SQUAD R<n>` lines (Log is on), `REACT` and `PRESSURE` lines and count what fired per rule.", "feel",
   note="The 16 live rules: 2 DontEatCharge, 9 WhiffPunish, 12 LandingPunish, 13 ReadTheRoll, 16 BreakTheLoop, 17 AntiTurtle, 18 PokeToHeavy, 20 BlockAndGrab, 22 ProtectArcher, 23 TagOut, 24 FeintAndGrab, 27 OffAngle, 28 WoundedRetreat, 33 UseTheBeast, 36 MageBehindWall, 49 HealGrab. Reactions in the ini: Solo 65 / Duo 50 / Group 45, enemy cooldown 4 s, squad cooldown 1.5 s, delay 200 ms, Guard 2, wait 900 ms (also first seen here). Rules deleted 2026-12-08 do not exist any more.")
ex("TSQ1", ("squad rule lines", "SQUAD R%d+ ", 5, I), ("punish lines", "REACT .*forced 0x", 3, I), ("no crash / fault", "FAULTED", 0, M), session=True)
sc("TBA1", G11, "Composition-aware base reinforcements (approach A)", [],
   "Restart first (NEW asi v15b). Rest at a shrine, go to a FRESH base with the N/N counter and approach to about 60 m so reinforcements spawn. Look at what they are: never more than 2 of the same type, and a ranged / skirmisher type should be mixed in when the base has one. Then do it again at a second base if you can.",
   "Tell me what types you saw among the extras (e.g. 2 axe, 1 ninja, 1 mage). I read the `add k/n = type ..., role class ...` lines and the cap line.", "elite",
   note="Selection: never more than 2 of one type per add event; each pick takes the role class (melee / skirmisher / ranged) least represented so far in that event. Role classes come from type names (tools_ce/gen_base_roles.py), so a wrong class is a data fix, not a code fix.")
ex("TBA1", ("add lines with role class", "add %d+/%d+ = type", 2, M), ("no 3rd of one type (cap)", "add %d+/%d+ skipped", 0, I), session=True)
ex("TBO1", ("base bosses added", "BASE%): .-adding", 1, I), ("base cooldown skips (should be none for human bases)", "no boss this visit %(base cooldown", 1, I), ("no 3rd boss on a base", "adding 3/3", 0, F), ("deferrals", "waiting %(humans still loading in", 1, I), session=True)
ex("TEB2", ("distinct field-spawn ids evaluated (approximate - I do the real tally by hand)", "camp (%d+)", 1, D), session=True)
ex("T51", ("Observe switched on", "OBSERVE menu: Enable = 1", 1, M), ("group make-up lines", "OBS group", 1, I), ("player reaction ids", "OBS player reaction", 1, I))
ex("T52", ("player log switched on", "CMD plog 1", 1, M), ("player log lines", "PLAYERLOG", 1, I))
ex("T53", ("roles line for 4 enemies", "SQUAD roles 4 %(", 1, M), ("roles line after a kill (3)", "SQUAD roles 3 %(", 1, I))
ex("T54", ("SwarmerPairs switched on", "CMD ga 9 1 %-> 1", 1, M), ("cap 2", "CMD ga 1 2 %-> 2", 1, M), GAC)
ex("T54b", ("SwarmerPairs switched off", "CMD ga 9 0 %-> 0", 1, M), GAC)
ex("T55", ("human cap 4", "CMD ga 10 4 %-> 4", 1, M), GAC)
ex("T55b", ("human cap 4", "CMD ga 10 4 %-> 4", 1, M), GAC)
ex("T56", ("roles line, 1 enemy, lean 0%", "SQUAD roles 1 %(lean 0%%%)", 1, M), ("rule lines (17 / 20 / 39 / 41)", "SQUAD R%d+ ", 1, I))
ex("T56b", ("roles line, 4 enemies, lean 70%", "SQUAD roles 4 %(lean 70%%%)", 1, M), ("roles line after the kill, 3 enemies", "SQUAD roles 3 %(lean 70%%%)", 1, M),
   ("rule lines (17 / 20 / 39 / 41)", "SQUAD R%d+ ", 1, I))
ex("T56c", ("3 members counted (lean 70%)", "SQUAD roles 3 %(lean 70%%%)", 1, M), ("2 members after the kill (lean 35%)", "SQUAD roles 2 %(lean 35%%%)", 1, M),
   ("aware flag 'a' seen (the game's own check +27E788 works)", "/Ea", 1, I), ("hold /H or linked /L seen", "/[LH]", 1, I))
ex("T57", ("2 spawn requests", "SPAWNQ start", 2, M), GAC)
ex("T58", ("camp watch on", "CMD campwatch 1", 1, M), ("camp members appearing (CAMP + placement)", "CAMP %+ placement", 1, M), ("camp members gone (CAMP -)", "CAMP %- placement", 1, I))
ex("T58b", ("camp snapshot block", "CAMP scan", 1, M))
ex("T59", ("roles lines", "SQUAD roles", 1, M), ("camp members appearing", "CAMP %+ placement", 1, I), ("linked /L members", "/L", 1, I), ("held /H members", "/H", 1, I))
ex("T60", ("ENCOUNTER ini line", "ENCOUNTER ini", 1, M), ("ADDS ini line", "ADDS ini", 1, M), session=True)
ex("T61", ("adds on (dry)", "CMD ad: CompositionAdds 1, DryRun 1", 1, M), ("dry-run lines", "ADDS pocket .*DRY RUN", 1, M), ("nothing spawned (no 'adding')", "ADDS pocket .*%-> adding", 0, F),
   ("'skipped this visit' (you started closer than 25 m)", "no pop%-in", 1, I))
ex("T62", ("adds on (live)", "CMD ad: CompositionAdds 1, DryRun 0", 1, M), ("adding lines", "ADDS pocket .*%-> adding", 1, M), ("spawned adds (pocket N add k char C)", "ADDS pocket %d+ add %d+ char", 1, M),
   ("none refused", "refused / gave up", 0, F), ("roles lines list them", "SQUAD roles", 1, I))
ex("T7Z", ("new build: deflect PatternRead", "PatternRead", 1, M), ("new build: DEFLECT ai ini (enemy deflect hook)", "DEFLECT ai ini", 1, M), ("new build: ELITE rules line (bases + pockets)", "ELITE rules", 1, M), ("new build: FLANK ini", "FLANK ini", 1, M), ("new build: PRESSURE ini", "PRESSURE ini", 1, M), ("new build: ELITE ini line incl. count radius 30 m", "ELITE ini:.-count radius 30 m", 1, M), ("new build: GROUPAI ini class percents", "All/Human/Yokai", 1, M), session=True)
ex("T70", GAC, ("no sped-up ticks", "sped%-up ticks 0", 0, I))
for i in ("T71", "T72", "T73", "T75"): ex(i, GAC, ("sped-up ticks recorded", "GROUPAI checks", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("T74", ("aggr command", "CMD aggr 60", 1, M), ("no prologue mismatch", "prologue mismatch", 0, F))
ex("T76", ("elite queued", "CMD elite", 1, M), ("HP scaled (only logged when HP% is not 100)", "ELITE .*HP %d+ %-> %d+", 1, I), ("not refused", "refused / gave up", 0, F), ("no FAULTED", "FAULTED", 0, F))
ex("T77", ("elite queued", "CMD elite", 1, M), ("HP scaled", "ELITE .*HP %d+ %-> %d+", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("T78", ("HP scaled 50%", "%(50%%%)", 1, M))
ex("TD1", ("move trace on", "PRESSURE trace on", 1, M), ("katana moves traced", "PRESSURE trace: enemy", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TD2", ("probe started", "CMD df auto", 1, M), ("guard forced", "DEFLECT probe: guard act", 1, M), ("deflect forced", "DEFLECT probe: deflect act", 1, M), ("enemy act changes seen", "DEFLECT probe: %+%d+ ms enemy act", 1, M), ("no set in table", "has no deflect set", 0, F), ("no FAULTED", "FAULTED", 0, F))
ex("TD3", ("guard forced", "DEFLECT probe: guard act", 1, M), ("enemy act changes seen", "DEFLECT probe: %+%d+ ms enemy act", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TD4", ("guard forced", "DEFLECT probe: guard act", 1, M), ("enemy act changes seen", "DEFLECT probe: %+%d+ ms enemy act", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TD5", ("guard forced", "DEFLECT probe: guard act", 1, M), ("hitlog lines", "PRESSURE hitlog", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TD6", ("guard forced", "DEFLECT probe: guard act", 1, M), ("enemy act changes seen", "DEFLECT probe: %+%d+ ms enemy act", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TDF1", ("hook on", "CMD da on 1", 1, M), ("boss spawned", "CMD elite", 1, M), ("your attacks timed", "DEFLECT ai: player attack act", 1, M), ("raise forced", "DEFLECT ai: FORCE raise", 1, M), ("a deflect happened", "DEFLECT ai: SUCCESS", 1, I), ("no FAULTED", "FAULTED", 0, F))
for i_ in ("TDF2", "TDF3", "TDF4"): ex(i_, ("raise forced", "DEFLECT ai: FORCE raise", 1, M), ("a deflect happened", "DEFLECT ai: SUCCESS", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TDF5", ("chance 50", "CMD da chance 50", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TDG1", ("hook on", "CMD da on 1", 1, M), ("boss spawned", "CMD elite", 1, M), ("raise forced", "DEFLECT ai: FORCE raise", 1, M), ("fake deflect", "DEFLECT ai: FAKE deflect", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TDG2", ("recoil off", "CMD da recoil 0", 1, M), ("fake deflect", "DEFLECT ai: FAKE deflect", 1, I))
ex("TDS1", ("probe armed", "CMD ds on", 1, M), ("boss spawned", "CMD elite", 1, M), ("your guard snapshots", "Nioh3DeflectSnap_P", 4, M), ("his raise snapshots", "Nioh3DeflectSnap_E", 4, M), ("no FAULTED", "FAULTED", 0, F))
ex("TDP1", ("poke set", "CMD dp: region 2", 1, M), ("poked on his raise", "DPOKE: enemy", 1, M), ("REAL deflect", "DEFLECT ai: SUCCESS", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TDP2", ("poke held", "hold 200 ms", 1, M), ("REAL deflect", "DEFLECT ai: SUCCESS", 1, I))
ex("TDR1", ("read on", "CMD da on 1", 1, M), ("boss spawned", "CMD elite", 1, M), ("repeat read", "REPEAT: act", 1, M), ("real deflect", "DEFLECT ai: SUCCESS", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TDR2", ("rotation read", "ROTATION of", 1, M), ("real deflect", "DEFLECT ai: SUCCESS", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TDR3", ("martial arts allowed", "CMD da mmax 5999", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TDS9", ("probe off", "CMD ds off", 1, M))
ex("TEV1", ("hook on", "CMD da on 1", 1, M), ("boss spawned", "CMD elite", 1, M), ("her file logged", "runs move file", 1, M), ("dodges learned", "evade learn:", 1, M), ("evade forced", "DEFLECT ai: FORCE EVADE dodge", 1, M), ("she dodged", "EVADE: enemy", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TEV2", ("probe armed", "CMD ds evade", 1, M), ("your dodge snapshots", "Nioh3DeflectSnap_P", 4, M), ("his dodge snapshots", "Nioh3DeflectSnap_E", 4, I), ("no FAULTED", "FAULTED", 0, F))
ex("TEV9", ("probe off", "CMD ds off", 1, M), ("learn off", "CMD da evlearn 0", 1, M))
ex("TDF9", ("hook off", "CMD da on 0", 1, M))
ex("TD8", ("trace on", "CMD pr hitlog 1", 1, M), ("your moves traced", "PRESSURE trace: PLAYER", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TD7", ("df off", "CMD df off", 1, M), ("trace off", "CMD pr hitlog 0", 1, M), ("player log off", "CMD plog 0", 1, M))
ex("TE1", ("camp heartbeat", "ELITE heartbeat", 1, M), ("base elites would add", "BASE%)?: .*would add", 1, M), ("nothing spawned", "ELITE camp %d+ .* %-> 0x", 0, F))
ex("TE2", ("bases on", "CMD ep: pockets 1, bases 1", 1, M), ("elites added", "ELITE camp .*%-> 0x", 1, M), ("no FAULTED", "FAULTED", 0, F), ("pocket lines", "ELITE pocket", 1, I))
ex("TA1", ("tweak applied", "count 200%%", 1, M), ("would add", "ADDS pocket .*DRY RUN", 1, I))
ex("TA2", ("tweak applied", "chance 50%%", 1, M), ("adds or skips", "ADDS pocket", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TAD1", ("adding lines", "ADDS pocket .*%-> adding", 1, M), ("spawned adds", "ADDS pocket %d+ add %d+ char", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TAD2", ("load cover reset", "ADDS LOAD COVER up", 1, M), ("adding lines", "ADDS pocket .*%-> adding", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TAD3", ("forced Mikoshi rule", "forced Mikoshi", 1, M), ("forced Gaki Chief rule", "forced Gaki Chief", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TF1", ("flank on", "CMD fk on 1", 1, M), ("plan lines", "FLANK plan", 1, M), ("no FAULTED", "FAULTED", 0, F))
for i_ in ("TF2a", "TF2b", "TF2c", "TF2d"): ex(i_, ("try command ran", "CMD fk try", 1, M), ("not faulted", "FAULTED", 0, F))
ex("TF4", ("goto sent", "CMD fk goto: enemy", 1, M), ("probe lines", "FLANK goto probe", 1, I), ("not faulted", "FAULTED", 0, F))
ex("TF3", ("move lines", "FLANK move", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TP1", ("pressure on", "CMD pr on 1", 1, M), ("heat lines", "PRESSURE enemy .* heat %d+ %-> %d+", 1, M), ("escape lines", "PRESSURE enemy .* (STEP OUT)", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TP2", ("pressure on", "CMD pr agg 50", 1, M), ("no FAULTED", "FAULTED", 0, F))
for i_ in ("TB1","TB2","TB3","TB4","TB5","TB6","TB7","TB8"): ex(i_, ("no FAULTED", "FAULTED", 0, F), ("all forcers on", "CMD sq", 1, M))
GU_BASE = BASE_OFF + sq_roles_only() + ["gt 0 380 5000", "gtu 1"]
_gu_how = ("RANDOM enemy from the list of enemies whose grab the data could not link (CE shows its name) ~3.5 m ahead. Stand still and HOLD GUARD 1+ s: the mod tries ONE of its grab moves. "
           "If you get grabbed / thrown (full animation) the mod saves it as that enemy's DEFAULT grab and never tries that enemy again. If it was a half animation / nothing, release guard, wait 5 s, hold guard again: it tries the next move of that enemy. "
           "Keep going until the log says SAVED (or you run out of moves), then press this scenario again for the next enemy. Write the name of any enemy that never produced a real grab.")
_gu_ok = "`GTU: enemy .. forcing UNKNOWN throw 0x.. FORCED`, `GTU RESULT: file .. 0x..: WORKS ... saved` + `GRABS learned default: file .. -> 0x.. (saved)` or `NO EFFECT ... trying the next one`. The saved defaults go to Nioh3Training_grabs_learned.tsv and are used at once by the guard-grab rules."
for _i in range(1, 7): sc(f"TGU{_i}", G6, f"Default grab finder: random enemy #{_i}", GU_BASE, _gu_how, _gu_ok, "grab", rand="u")
for _i in [f"TGY{k}" for k in range(1, 5)] + [f"TGH{k}" for k in range(1, 5)]: ex(_i, ("test on", "CMD gt: grab test ON", 1, M), ("grab forced", "GRABTEST: guard held", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TGC1", ("rule on", "CMD sq", 1, M), ("a forced grab", "SQUAD R17 .*forced", 1, M), ("cap refusals (expected when 2+ try)", "grab refused %(grab cap", 1, I), ("no FAULTED", "FAULTED", 0, F))
ex("TGX", ("test off", "CMD gt: grab test off", 1, M))
ex("TP6", ("pressure on", "CMD pr on 1", 1, M), ("heat lines", "PRESSURE enemy .* heat", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TP7", ("agg 50", "CMD pr agg 50", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TP8", ("elite queued", "CMD elite", 1, M), ("heat lines", "PRESSURE enemy .* heat", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TE4", ("hold on", "CMD eb", 1, M), ("group id logged", "BaseHold: camp", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("TP3", ("elite queued", "CMD elite", 1, M), ("heat lines", "PRESSURE enemy .* heat", 1, M), ("no FAULTED", "FAULTED", 0, F))
ex("T79", ("heartbeat lines (position + nearest camp)", "ELITE heartbeat", 1, M), ("would add", "ELITE camp .*would add", 1, I), ("nothing spawned", "ELITE camp %d+ .* %-> 0x", 0, F))
ex("T7A", ("heartbeat lines", "ELITE heartbeat", 1, M), ("elite spawned", "ELITE camp %d+ .* %-> 0x", 1, I), ("not refused", "refused / gave up", 0, F))


ex("T63", ("adds off", "CMD ad: CompositionAdds 0", 1, M))
for i in range(6): ex(f"T4{i + 1}", ("player log switched on", "CMD plog 1", 1, M))
ex("T40", ("player log switched on", "CMD plog 1", 1, M))
for i in ("T47", "T48", "T49"): ex(i, ("Observe switched on", "OBSERVE menu: Enable = 1", 1, M), ("char id changes", "OBS char change", 1, I), ("state lines", "SQUAD state chr", 1, I))
for i, key in enumerate(SQ):
    t = f"T3{i:02d}"; n = SQNO[i]
    ex(t, (f"rule {n} {key} fired (SQUAD R{n} ...)", f"SQUAD R{n} ", 1, M), ("no FAULTED", "FAULTED", 0, F))
GLOBAL_WARN = [("lines that mention an exception (send me this file)", "exception"), ("lines that mention FAULTED", "FAULTED"), ("lines that mention 'faulted'", "%f[%a]faulted")]

CT_LUA_HEAD = r'''-- Nioh3_Test_v1.ct: test scenarios for the Nioh 3 AI mod (generated by Nioh3-Modding-Local/tools_ce/make_test_ct.py; see TEST_RUNBOOK.html / TEST.md).
-- Every entry only writes lines to the Training mod's command file next to Nioh3.exe (no memory edits). Clicking an entry ALSO saves the log of the
-- scenario you ran before it: Nioh3Run_<id>_<time>.log in the game folder (+ Nioh3Run_LAST.txt = the automatic checks of the last one).
N3T = N3T or {}
N3T.TAGS = {'MARK', 'exec:', 'CMD', 'SPAWN', 'AWARE', 'GROUPAI', 'REACT', 'SQUAD', 'ADDS', 'CAMP', 'ELITE', 'OBS', 'ENCOUNTER', 'PLAYERLOG', 'WARN',
            'xception', 'FAULT', 'fault', 'hook', 'ERROR', 'failed', 'mismatch', 'probe loaded'}
-- 2026-12-08: added 'ELITE' - elite.h's ElLog() prefixes every field-spawn/base-boss roll, skip and add line with "ELITE ", but
-- that whole category was silently stripped from every saved Nioh3Run_<id>_<time>.log (the automatic distinct-count check still
-- saw them fine, since it scans the unfiltered segment, but the body text written to disk had nothing in it) - 'CAMP' only matches
-- an uppercase literal (campwatch's own "CAMP + placement" debug lines), never elite.h's lowercase "ELITE camp N (...)" text.
function N3T.dir()
  if not getOpenedProcessID or getOpenedProcessID() == 0 then return nil end
  for _, m in ipairs(enumModules() or {}) do
    if m.Name and m.Name:lower() == 'nioh3.exe' then return extractFilePath(m.PathToFile) end
  end
  return nil
end
function N3T.readTail(path, maxBytes)
  local f = io.open(path, 'rb'); if not f then return nil end
  local sz = f:seek('end'); f:seek('set', sz > maxBytes and (sz - maxBytes) or 0)
  local t = f:read('a'); f:close(); return t
end
-- log of the scenario clicked last (from its MARK line to the end of the log), filtered to our tags, with the automatic checks on top
function N3T.save(why, force)
  local d = N3T.dir(); if not d then return nil end
  local txt = N3T.readTail(d .. 'Nioh3Training.log', 8000000); if not txt then return nil end
  local lines = {}
  for l in txt:gmatch('[^\r\n]+') do lines[#lines + 1] = l end
  local mi, id
  for i = #lines, 1, -1 do
    local l = lines[i]
    if l:find('MARK ', 1, true) and not l:find('exec:', 1, true) then
      local m = l:match('MARK (T%w+)%s*$')
      if m then mi = i; id = m; break end
    end
  end
  if not mi or not id then return nil end
  if N3T.savedKey == lines[mi] and not force then return nil end
  N3T.savedKey = lines[mi]
  local e = N3T.EXPECT[id] or {}
  local first = mi
  if e.session then for i = mi, 1, -1 do if lines[i]:find('probe loaded', 1, true) then first = i; break end end end
  local seg = {}
  for i = first, #lines do seg[#seg + 1] = lines[i] end
  local function count(pat) local n = 0; for _, l in ipairs(seg) do if l:find(pat) then n = n + 1 end end; return n end
  local function sample(pat) for _, l in ipairs(seg) do if l:find(pat) then return l end end end
  local function distinct(pat) local seen, n = {}, 0
    for _, l in ipairs(seg) do local c = l:match(pat); if c and not seen[c] then seen[c] = true; n = n + 1 end end; return n end
  local head = {'== ' .. id .. ' ' .. (e.title or '') .. ' ==',
                'saved ' .. os.date('%Y-%m-%d %H:%M:%S') .. ' (' .. why .. '); ' .. #seg .. ' log lines' .. (e.session and ' (whole game session)' or '') .. ' | the file below has the same lines'}
  local bad = 0
  for _, c in ipairs(e.checks or {}) do
    local label, pat, min, kind = c[1], c[2], c[3], c[4]
    local n = (kind == 'distinct') and distinct(pat) or count(pat)
    local tag
    if kind == 'must' or kind == 'distinct' then tag = (n >= min) and '[ok]     ' or '[MISSING]'
    elseif kind == 'forbid' then tag = (n == 0) and '[ok]     ' or '[BAD]    '
    else tag = '[info]   ' end
    if tag == '[MISSING]' or tag == '[BAD]    ' then bad = bad + 1 end
    head[#head + 1] = tag .. ' ' .. label .. ' (found ' .. n .. ((kind == 'must' or kind == 'distinct') and (', need ' .. min) or '') .. ')'
    if kind == 'must' and n > 0 then local s = sample(pat); if s then head[#head + 1] = '           e.g. ' .. s:sub(1, 220) end end
  end
  for _, w in ipairs(N3T.WARN) do local n = count(w[2]); if n > 0 then head[#head + 1] = '[CHECK]   ' .. n .. ' ' .. w[1] end end
  head[#head + 1] = (bad == 0) and 'AUTOMATIC CHECKS: nothing missing (the in-game observations are still yours to judge)' or ('AUTOMATIC CHECKS: ' .. bad .. ' problem(s) above')
  local body = {}
  for _, l in ipairs(seg) do
    for _, t in ipairs(N3T.TAGS) do if l:find(t, 1, true) then body[#body + 1] = l; break end end
  end
  if #body > 4000 then local b2 = {}; for i = 1, 1500 do b2[#b2 + 1] = body[i] end; b2[#b2 + 1] = '... ' .. (#body - 4000) .. ' lines left out ...'
    for i = #body - 2499, #body do b2[#b2 + 1] = body[i] end; body = b2 end
  local fn = 'Nioh3Run_' .. id .. '_' .. os.date('%H%M%S') .. '.log'
  local f = io.open(d .. fn, 'wb')
  if f then f:write(table.concat(head, '\r\n') .. '\r\n----\r\n' .. table.concat(body, '\r\n') .. '\r\n'); f:close() end
  local g = io.open(d .. 'Nioh3Run_LAST.txt', 'wb')
  if g then g:write(table.concat(head, '\r\n') .. '\r\n(full log: ' .. fn .. ')\r\n'); g:close() end
  return fn
end
function N3T.run(id, lines)
  local d = N3T.dir()
  if not d then showMessage('Attach Cheat Engine to Nioh3.exe first') return end
  pcall(N3T.save, 'when you clicked the next entry')
  local f = io.open(d .. 'Nioh3Training.cmd', 'a')
  if not f then showMessage('Cannot write ' .. d .. 'Nioh3Training.cmd') return end
  f:write(table.concat(lines, '\n') .. '\n'); f:close()
end
function N3T.saveNow()
  local d = N3T.dir(); if not d then showMessage('Attach Cheat Engine to Nioh3.exe first') return end
  local ok, r = pcall(N3T.save, 'saved by hand', true)
  if not ok then showMessage('Save failed: ' .. tostring(r)) return end
  shellExecute(d .. 'Nioh3Run_LAST.txt')
end
function N3T.open(name)
  local d = N3T.dir(); if d then shellExecute(d .. name) else showMessage('Attach Cheat Engine to Nioh3.exe first') end
end
'''


def lua_list(cmds):
    return "{" + ", ".join("'" + c + "'" for c in cmds) + "}"


def lua_expect():
    out = ["N3T.WARN = {"]
    out += ["  {[==[%s]==], [==[%s]==]}," % (a, b) for a, b in GLOBAL_WARN]
    out.append("}\nN3T.EXPECT = {")
    titles = {s[0]: s[2] for s in S}
    for id_ in titles:
        ck = EXP.get(id_, [])
        items = ", ".join("{[==[%s]==], [==[%s]==], %d, '%s'}" % (l, pat, mn, kd) for (l, pat, mn, kd) in ck)
        out.append("  ['%s'] = {title = [==[%s]==], session = %s, checks = {%s}}," % (id_, titles[id_], "true" if id_ in EXP_SESSION else "false", items))
    out.append("}\n")
    return "\n".join(out)


def entry(i, desc, body):
    return (f"    <CheatEntry>\n      <ID>{i}</ID>\n      <Description>\"{escape(desc)}\"</Description>\n"
            f"      <VariableType>Auto Assembler Script</VariableType>\n      <AssemblerScript>{escape(body)}</AssemblerScript>\n    </CheatEntry>\n")


def script(call):
    return "{$lua}\nif syntaxcheck then return end\n[ENABLE]\n" + call + "\n[DISABLE]\n" + call + "\n"


def ce_label(sc_):
    return f"{sc_[0]} {sc_[2]}"



GT_POOLS = {"y": ['yasha', 'gozuki', 'yoki', 'ninjayoki', 'karasu', 'enki', 'kyokotsu', 'itsumade', 'gakichief', 'jailer_small', 'jailer_big', 'gaki', 'mermaid', 'dweller', 'spider', 'yamabiko', 'ubume', 'nuppeppo', 'redkappa', 'nureonna', 'mikoshi'], "h": ['katana', 'spear', 'axe', 'tachi'], "u": ['yasha', 'yoki', 'itsumade', 'jailer_small', 'jailer_big', 'oneeyedoni', 'mermaid', 'spider', 'mikoshi', 'imp', 'mage', 'axe']}
def lua_rand():
    out = ["N3T.POOL = {"]
    for k, names in GT_POOLS.items(): out.append("  %s = {%s}," % (k, ", ".join("{'%s', %d}" % (n, C[n]) for n in names)))
    out.append("}")
    out.append("""N3T.usedPick = N3T.usedPick or {}
function N3T.addRand(lines, p)
  local pool = N3T.POOL[p]; local used = N3T.usedPick[p] or {}
  local free = {}
  for _, e in ipairs(pool) do if not used[e[1]] then free[#free + 1] = e end end
  if #free == 0 then used = {}; for _, e in ipairs(pool) do free[#free + 1] = e end end
  math.randomseed(os.time() + math.floor(os.clock() * 1000))
  local e = free[math.random(#free)]; used[e[1]] = true; N3T.usedPick[p] = used
  local out = {}; for _, l in ipairs(lines) do out[#out + 1] = l end
  out[#out + 1] = 'spawnq ' .. e[2] .. ' 350 0'
  showMessage('Spawned for this test: ' .. e[1] .. ' (' .. (#pool - #free + 1) .. ' of the pool used so far)')
  return out
end
""")
    return "\n".join(out)

def main(modlocal):
    nid = 1
    groups = {}
    LIVE = {"T01", "TSQ1", "TEV1", "TEV2", "TEV9"}   # 2026-12-07 21:25: the CE table holds ONLY what is still to be tested (+ T01 all-off); the old scenarios stay in TEST.md
            # 2026-12-08 10:24: TAM1-3/TPG1-2/TPH1/T3A (all PASS 2026-12-08 09:59) and TBR1/TBR2/TBR3/THC1/TRX1 (TBR1+TRX1 confirmed; TBR2/TBR3 have
            # no confirmed signal but need code investigation, not a replayed test; THC1 blocked on the BXPROBE cap, see TODO C2) are all DONE - removed.
            # 2026-12-08 21:32: T7Z/TNP2/TBA1 all PASSED this session (runbook_notes_2026-12-08-21-28.txt) - removed, no new asi since. TSQ1 stays:
            # user called it FEEL ("could be more aggressive"), open question about the group-attacker cap, worth another look once that's settled.
    for s_ in S:
        if s_[0] in LIVE: groups.setdefault(s_[1], []).append(s_)
    xml = ['<?xml version="1.0" encoding="utf-8"?>\n<CheatTable CheatEngineTableVersion="45">\n  <CheatEntries>\n']
    for desc, call in (("SAVE + OPEN the log check of the last scenario (Nioh3Run_LAST.txt)", "N3T.saveNow()"), ("Open Nioh3Training.log", "N3T.open('Nioh3Training.log')"),
                       ("Open Nioh3PlayerLog.txt", "N3T.open('Nioh3PlayerLog.txt')")):
        xml.append(entry(nid, desc, script(call))); nid += 1
    for g, items in groups.items():
        xml.append(f"    <CheatEntry>\n      <ID>{nid}</ID>\n      <Description>\"{escape(g)}\"</Description>\n      <Options moHideChildren=\"0\"/>\n"
                   "      <GroupHeader>1</GroupHeader>\n      <CheatEntries>\n"); nid += 1
        for sc_ in items:
            cmds = [f"mark {sc_[0]}"] + (sc_[3] or ["pos"])
            assert sum(len(c) + 1 for c in cmds) < 3900, (sc_[0], "command file buffer is 4095 bytes")
            xml.append(entry(nid, ce_label(sc_), script((f"N3T.run('{sc_[0]}', N3T.addRand(" + lua_list(cmds) + f", '{EX[sc_[0]]['rand']}'))") if EX.get(sc_[0], {}).get("rand") else (f"N3T.run('{sc_[0]}', " + lua_list(cmds) + ")"))).replace("\n    ", "\n        ").replace("    <CheatEntry>", "        <CheatEntry>", 1)); nid += 1
        xml.append("      </CheatEntries>\n    </CheatEntry>\n")
    lua = CT_LUA_HEAD.replace("N3T = N3T or {}\n", "N3T = N3T or {}\n" + lua_expect() + lua_rand() + "\n", 1)
    xml.append("  </CheatEntries>\n  <LuaScript>" + escape(lua) + "</LuaScript>\n</CheatTable>\n")
    ct = os.path.join(modlocal, "ce_tables", "Nioh3_Test_v1.ct")
    open(ct, "w", encoding="utf-8", newline="\r\n").write("".join(xml))
    open(os.path.join(modlocal, "TEST.md"), "w", encoding="utf-8", newline="\n").write(render_md())
    open(os.path.join(modlocal, "TEST_RUNBOOK.html"), "w", encoding="utf-8", newline="\n").write(render_html())
    print(f"{ct}: {len(S)} scenarios; TEST.md and TEST_RUNBOOK.html written (single runbook, no separate queued file)")


import html as _html, json, re

PLAN = [  # (block, minutes, ids, what it is for)
    ("0  Start up", "5 min", ["T00", "T01", "T02"], "Is our build loaded, does the spawn path work? T02 is the GATE: if spawned enemies do not fight you, stop and send me the log."),
    ("1  Camp probe (only if you are near an enemy camp; Edo02 first)", "15 min", ["T58", "T58b", "T58c", "T59"], "Log only. Press T58 BEFORE you walk into the camp and write down the on-screen 0/N."),
    ("2  Facing and data", "15 min", ["T317", "T52", "T51", "T0P"], "Rule 42 facing floats (decides rules 34 / 42), burst counter probe, observe mode."),
    ("3  New code: roles, lean, lanes", "25 min", ["T53", "T56", "T56b", "T56c", "T54", "T54b", "T55", "T55b", "T57"], "Role lines, role lean, fight membership, swarmer pairs, human cap, one manual add probe."),
    ("4  Composition adds (travel; Warring States SENGOKU04 or Edo02)", "10-20 min", ["T61", "T62", "T63"], "Dry run first. Only run T62 (live) if T61 and T57 passed."),
    ("5  Existing blocks", "30 min", ["T03", "T04", "T05", "T06", "T06b", "T20", "T21", "T22", "T23", "T24", "T10", "T11", "T12", "T14", "T15", "T47", "T48", "T49"],
     "Group turns, exclusions, reactions, Yasha aggression, variants. Skip what you tested on 2 Dec."),
    ("6  Squad rules, one at a time", "45 min", ["T305", "T307", "T308", "T310", "T311", "T322", "T318", "T319", "T320", "T323", "T324", "T325", "T326", "T327", "T328", "T300", "T301", "T302",
                                                  "T303", "T304", "T306", "T309", "T312", "T313", "T314", "T315", "T316", "T321", "T3K"], "Each entry turns ONE rule on at 100% chance, 3 s cooldown. Order = value."),
    ("6b New: attack rate + elites (offline build)", "30 min", ["T70", "T71", "T72", "T73", "T74", "T75", "T76", "T77", "T78", "T79", "T7A", "T7B"], "Attack rate levers, then barless human bosses (single, with group, half HP, camp dry run / live)."),
    ("7  Feel", "10 min", ["T3A", "T01"], "All rules on with four humans; then T01 and the same fight stock for comparison."),
    ("8  Wrap up", "1 min", ["T0H", "T40", "T41", "T42", "T43", "T44", "T45", "T46"], "T40-T46 are optional player-log captures. Click T01 last, then tell me you are done: I read the Nioh3Run_*.log files myself."),
]


def _e(t):
    t = _html.escape(t)
    return re.sub(r"`([^`]+)`", r"<code>\1</code>", t)


def _steps(how):
    parts = re.split(r"(?<=[.!?])\s+(?=[A-Z(`0-9])", how.strip())
    return [p for p in parts if p]


def _card(sc_):
    id_, grp, title, cmds, how, ok, refs = sc_
    e = EX.get(id_, {})
    chk = EXP.get(id_, [])
    icon = {"must": "✔ needs", "distinct": "✔ needs", "forbid": "✘ must not", "info": "i counts"}
    chk_html = "".join(f"<li><b>{icon[k]}</b> {_html.escape(l)}" + (f" (≥ {mn})" if k in ("must", "distinct") and mn > 1 else "") + "</li>" for (l, p, mn, k) in chk)
    note = f'<div class="note">{_e(e["note"])}</div>' if e.get("note") else ""
    sess = " The check reads the whole game session (startup lines)." if id_ in EXP_SESSION else ""
    cmd_txt = "\n".join(["mark " + id_] + (cmds or ["pos"]))
    return f'''<section class="card" id="{id_}" data-id="{id_}">
<header><span class="badge">{id_}</span><h3>{_html.escape(title)}</h3><span class="grp">{_html.escape(grp)}{(" · backlog " + _html.escape(refs)) if refs else ""}</span></header>
<div class="click">In Cheat Engine, group <b>{_html.escape(grp)}</b>, click: <b class="ce">{_html.escape(id_ + " " + title)}</b></div>
<h4>Do</h4><ol>{"".join("<li>" + _e(x) + "</li>" for x in _steps(how))}</ol>
<h4>Pass if</h4><p>{_e(ok)}</p>
{note}
<h4>Automatic log check <small>(shown in Nioh3Run_LAST.txt when you click the next entry or the SAVE + OPEN entry){_html.escape(sess)}</small></h4>
<ul class="chk">{chk_html or "<li>no automatic check (judge it in game)</li>"}</ul>
<div class="res" data-id="{id_}"><button data-v="pass">Pass</button><button data-v="fail">Fail</button><button data-v="feel">Feel / unsure</button><button data-v="skip">Skipped</button>
<input type="text" class="nt" placeholder="what you saw (one line is plenty)"></div>
<details><summary>Command lines this entry writes</summary><pre>{_html.escape(cmd_txt)}</pre></details>
</section>'''


CSS = """
:root{--bg:#14171c;--fg:#e6e8eb;--mut:#9aa3ad;--card:#1c2128;--line:#2c333c;--acc:#6cb6ff;--ok:#3fb950;--bad:#f85149;--feel:#d29922;--skip:#6e7681}
@media(prefers-color-scheme:light){:root{--bg:#f6f8fa;--fg:#1f2328;--mut:#59636e;--card:#fff;--line:#d1d9e0;--acc:#0969da;--ok:#1a7f37;--bad:#cf222e;--feel:#9a6700;--skip:#6e7781}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,Segoe UI,sans-serif}
.top{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line);padding:8px 16px;display:flex;gap:12px;align-items:center;flex-wrap:wrap}
.top input{flex:1;min-width:180px;padding:6px 10px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--fg)}
.top .stat{color:var(--mut);font-size:13px}
main{max-width:980px;margin:0 auto;padding:16px}
h1{font-size:22px;margin:8px 0}h2{font-size:18px;margin:28px 0 6px;border-bottom:1px solid var(--line);padding-bottom:4px}h2 small{color:var(--mut);font-weight:400;font-size:13px}
h3{margin:0;font-size:16px}h4{margin:12px 0 4px;font-size:13px;text-transform:uppercase;letter-spacing:.04em;color:var(--mut)}h4 small{text-transform:none;letter-spacing:0;font-weight:400}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 16px;margin:10px 0}
.card header{display:flex;gap:10px;align-items:baseline;flex-wrap:wrap}.badge{background:var(--acc);color:#fff;border-radius:5px;padding:1px 8px;font-weight:700;font-size:13px}
.grp{color:var(--mut);font-size:12px;margin-left:auto}.click{margin:8px 0;padding:6px 10px;border-left:3px solid var(--acc);background:rgba(108,182,255,.08)}
.ce{user-select:all}code,pre{font:13px Consolas,monospace}code{background:rgba(127,127,127,.18);padding:0 4px;border-radius:3px}pre{background:rgba(127,127,127,.12);padding:8px;border-radius:6px;overflow:auto}
ol,ul{margin:4px 0 4px 22px;padding:0}.chk{list-style:none;margin-left:4px}.chk li{font-size:13px;color:var(--mut)}.chk b{color:var(--fg);display:inline-block;min-width:78px}
.note{margin:8px 0;padding:6px 10px;border-left:3px solid var(--feel);background:rgba(210,153,34,.1);font-size:14px}
.res{display:flex;gap:6px;align-items:center;margin-top:10px;flex-wrap:wrap}.res button{border:1px solid var(--line);background:transparent;color:var(--fg);border-radius:6px;padding:4px 12px;cursor:pointer}
.res button.on[data-v=pass]{background:var(--ok);color:#fff;border-color:var(--ok)}.res button.on[data-v=fail]{background:var(--bad);color:#fff;border-color:var(--bad)}
.res button.on[data-v=feel]{background:var(--feel);color:#fff;border-color:var(--feel)}.res button.on[data-v=skip]{background:var(--skip);color:#fff;border-color:var(--skip)}
.res .nt{flex:1;min-width:200px;padding:5px 8px;border-radius:6px;border:1px solid var(--line);background:transparent;color:var(--fg)}
.pre li,.how li{margin:3px 0}.plan td,.plan th{border-bottom:1px solid var(--line);padding:4px 8px;text-align:left;vertical-align:top;font-size:14px}.plan a{color:var(--acc);text-decoration:none;margin-right:6px}
button.big{background:var(--acc);color:#fff;border:0;border-radius:6px;padding:7px 14px;cursor:pointer;margin:4px 6px 4px 0}textarea{width:100%;min-height:110px;background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:8px;font:13px Consolas,monospace}
.hide{display:none}
"""

JS = """
const K='n3t_runbook_2026-12-04_';
const cards=[...document.querySelectorAll('.card')];
function load(c){const id=c.dataset.id;let d={};try{d=JSON.parse(localStorage.getItem(K+id)||'{}')}catch(e){}return d}
function save(c,d){try{localStorage.setItem(K+c.dataset.id,JSON.stringify(d))}catch(e){}}
function refresh(){let p=0,f=0,fe=0,s=0;cards.forEach(c=>{const d=load(c);c.querySelectorAll('.res button').forEach(b=>b.classList.toggle('on',d.v===b.dataset.v));
  const nt=c.querySelector('.nt');if(document.activeElement!==nt)nt.value=d.n||'';if(d.v==='pass')p++;else if(d.v==='fail')f++;else if(d.v==='feel')fe++;else if(d.v==='skip')s++;});
  document.getElementById('stat').textContent=p+' pass · '+f+' fail · '+fe+' feel · '+s+' skipped · '+(cards.length-p-f-fe-s)+' open'}
cards.forEach(c=>{c.querySelectorAll('.res button').forEach(b=>b.onclick=()=>{const d=load(c);d.v=d.v===b.dataset.v?'':b.dataset.v;save(c,d);refresh()});
  c.querySelector('.nt').oninput=e=>{const d=load(c);d.n=e.target.value;save(c,d);}});
document.getElementById('q').oninput=e=>{const q=e.target.value.toLowerCase();cards.forEach(c=>c.classList.toggle('hide',q&&!c.textContent.toLowerCase().includes(q)))};
function results(){return cards.map(c=>{const d=load(c);return d.v||d.n?c.dataset.id+' '+(d.v||'-').toUpperCase()+(d.n?' - '+d.n:''):null}).filter(Boolean).join('\\n')}
document.getElementById('dl').onclick=()=>{const t=results()||'(no marks or notes yet)';const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([t],{type:'text/plain'}));a.download='runbook_notes_'+new Date().toISOString().slice(0,16).replace(/[:T]/g,'-')+'.txt';a.click()};
document.getElementById('cp').onclick=()=>{const t=results();document.getElementById('out').value=t;try{navigator.clipboard.writeText(t)}catch(e){}};
document.getElementById('reset').onclick=()=>{if(confirm('Clear every pass / fail mark and note?')){cards.forEach(c=>localStorage.removeItem(K+c.dataset.id));refresh()}};
document.querySelectorAll('.pf').forEach(b=>{const k=K+'pf_'+b.dataset.k;b.checked=localStorage.getItem(k)==='1';b.onchange=()=>localStorage.setItem(k,b.checked?'1':'0')});
refresh();
"""


PLAN_NEW = [
    ("0 Perfect evade", "15 min", ["TEV1", "TEV2", "TEV9"], "New 2026-12-08: ninja-weapon bosses answer a pattern read with a last-moment dodge. TEV1 tries the hook, TEV2 captures the game's own perfect-evade window for the offline diff."),
    ("1 Squad-rule soak", "20-30 min", ["TSQ1"], "Everything the squad rules and the stronger reactions add, played normally. Feel + I count the rule firings."),
]


def render_html(ids=("TEV1", "TEV2", "TEV9", "TSQ1"), plan=None):
    # 2026-12-07: narrowed to exactly what this session's fixes need retested (deflect cooldown=0 + TDR2/TDR3 scenario
    # fix, TE2 crowding fix + TE4 BaseHold timing fix, TB6 crash exclusion). Pruned everything with no shipped change
    # since it was last tested/explained from logs this session: TDS9/TE1/TE3 stay only as the off/cleanup steps for
    # the blocks above. TP1-9 (heat - already confirmed escalating correctly from log analysis this session, no new
    # change), TB1-5/7-9 (force-lock fix is from an earlier segment, already covered by this test pass per the user's
    # own notes), TF4/TF2s/TF2a-d/TF3 (flanking - already explained from logs this session: TF2a-c is a combat-timing
    # artifact not a bug, TF4/TF3 are pre-existing open findings with no new code this session) are all out for now -
    # see FINDINGS 2026-12-07 for the full writeups on each.
    byid = {s_[0]: s_ for s_ in S if (s_[1] in (G6, G8, G9, G10, G11) and s_[0] in ids)}
    used = set()
    blocks = []
    plan_rows = []
    for (name, mins, ids_, what) in (plan or PLAN_NEW):
        ids_ = [i for i in ids_ if i in byid and i not in used]
        used.update(ids_)
        if not ids_: continue
        bid = "b" + name.split()[0]
        plan_rows.append(f'<tr><td><a href="#{bid}">{_html.escape(name)}</a><br><small>{mins}</small></td><td>{_e(what)}</td><td>' + "".join(f'<a href="#{i}">{i}</a>' for i in ids_) + "</td></tr>")
        blocks.append(f'<h2 id="{bid}">{_html.escape(name)} <small>{mins}</small></h2><p>{_e(what)}</p>' + "".join(_card(byid[i]) for i in ids_))
    rest = [s_[0] for s_ in S if s_[0] in byid and s_[0] not in used]
    if rest: blocks.append('<h2>Other</h2>' + "".join(_card(byid[i]) for i in rest))
    pre = [
        "Do NOT run <code>Nioh3Updater.exe</code> first: it replaces our <code>Nioh3Training.asi</code> with the stock one. The game folder should hold our build of <code>Nioh3Training.asi</code> and the session <code>Nioh3Training.ini</code> (Claude put both there on 2026-12-04; the stock copies are kept as <code>*.stock-2026-12-04</code>).",
        "Start Nioh 3 and load a save. Stand on open, flat ground near a shrine with no enemies around (test enemies spawn 7-10 m in front of the camera).",
        "Start Cheat Engine, File &rarr; Open <code>Nioh3-Modding-Local\\ce_tables\\Nioh3_Test_v1.ct</code>, allow the Lua script when asked, attach to <code>Nioh3.exe</code>.",
        "Click <b>T7Z</b>, then <b>SAVE + OPEN the log check of the last scenario</b> at the top of the table: it must show no MISSING. Notepad shows the automatic check (all lines should say [ok]).",
        "EngineFix F10 &rarr; AI tab must show ONE row, <b>Enemy AI overhaul</b> (needs the rebuilt <code>Nioh3EngineFix.asi</code>).",
    ]
    how = [
        "Each card is one entry in the Cheat Engine table. Click that entry (on or off, both run it), do what the card says, judge <b>Pass if</b>, press Pass / Fail / Feel / Skipped here and add a short note.",
        "<b>The log saves itself.</b> Clicking any entry first saves the log of the scenario you ran before it as <code>Nioh3Run_&lt;id&gt;_&lt;time&gt;.log</code> in the game folder (only our lines, with the automatic check on top; <code>Nioh3Run_LAST.txt</code> is the check alone). Click <b>T01</b> at the end so the last scenario is saved too.",
        "The automatic check only proves the log lines exist. What you SEE (does it look sharp, readable, fair?) is yours: that is the Pass / Fail / Feel button.",
        "Between scenarios click <b>T01</b> (everything off, test enemies removed, adds off). Rest at the shrine if enemies linger. If the game stutters or crashes: stop, restart, and tell me which entry you had just clicked.",
        "When you are done just tell me. I read the <code>Nioh3Run_*.log</code> files and <code>Nioh3Training.log</code> straight from the game folder, so you do not need to send anything (use <b>Copy results</b> below to paste your pass / fail notes, or just type them).",
        "Marks and notes are saved in this browser only (on this PC, this file). Do not move the file between browsers mid-session.",
    ]
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8"><title>Nioh 3 AI mod - test runbook</title><meta name="viewport" content="width=device-width,initial-scale=1"><style>{CSS}</style></head><body>
<div class="top"><b>Nioh 3 test runbook</b><input id="q" type="search" placeholder="filter: T02, katana, adds, rule 17 ..."><span class="stat" id="stat"></span></div>
<main>
<h1>Nioh 3 AI mod: test runbook</h1>
<p>Generated {_html.escape(__import__("datetime").date.today().isoformat())} by <code>tools_ce/make_test_ct.py</code> from the same list as the Cheat Engine table (<code>ce_tables/Nioh3_Test_v1.ct</code>) and <code>TEST.md</code>. {len(S)} scenarios. Edit the script, not this file.</p>
<h2>Before the first test (5 minutes)</h2><ul class="pre" style="list-style:none;margin-left:0">{"".join(f'<li><label><input type="checkbox" class="pf" data-k="{i}"> {t}</label></li>' for i, t in enumerate(pre))}</ul>
<h2>How a test works</h2><ol class="how">{"".join(f"<li>{t}</li>" for t in how)}</ol>
<h2>Order (every block stands alone, stop any time)</h2><table class="plan"><tr><th>Block</th><th>What for</th><th>Entries</th></tr>{"".join(plan_rows)}</table>
{"".join(blocks)}
<h2>Your results</h2><p><button class="big" id="cp">Copy results</button><button class="big" id="dl">Download notes file</button><button class="big" id="reset" style="background:var(--bad)">Clear all marks</button></p><textarea id="out" placeholder="Press Copy results: one line per scenario you marked (also copied to the clipboard)."></textarea>
</main><script>{JS}</script></body></html>'''

MD_HEAD = """# Nioh 3 AI mod — test plan and session kit (TEST.md)

Generated by `tools_ce/make_test_ct.py` together with `ce_tables/Nioh3_Test_v1.ct` (edit the script, not this file, then re-run:
`py -I tools_ce/make_test_ct.py <Nioh3-Modding-Local>`). Updated 2026-12-04. Nothing in it has been run in game yet.
Companion docs: TODO.md "Test backlog" (B-numbers), FINDINGS.md (facts), DESIGN_VISION.md (rules).

## How a session works (everything is a click)

Open **`TEST_RUNBOOK.html`** (same folder as this file) in a browser next to the game: one card per scenario with the exact Cheat Engine entry to click,
what to do, what to look for, the automatic log check and Pass / Fail buttons. This file is the same list in table form (for Claude).

1. **Deployed for you (2026-12-04)**: our `Nioh3Training.asi` and the session `Nioh3Training.ini` are in the game folder; the stock copies are kept as `*.stock-2026-12-04`.
   Do not run `Nioh3Updater.exe` before the session (it replaces our `.asi`). EngineFix is NOT needed for any scenario (only the optional F10 AI rows need our own MSVC build).
2. **Cheat Engine**: open `ce_tables/Nioh3_Test_v1.ct`, allow its Lua script, attach to `Nioh3.exe`. **Click an entry (on or off, both run it)**: it writes lines to
   `Nioh3Training.cmd` next to `Nioh3.exe` (starting with `mark <id>`); Training reads it every 100 ms and runs them on the game thread. No memory editing.
   Every click also saves the log of the scenario before it as `Nioh3Run_<id>_<time>.log` (our lines only, automatic checks on top); `Nioh3Run_LAST.txt` is the check alone.
   The top entry 'SAVE + OPEN the log check' saves and opens it on demand. Click T01 at the end so the last scenario is saved too.
3. **Where**: open, flat ground near a shrine, no enemies around (enemies spawn 7-10 m in front of the camera, fanned out). Rest at the shrine between scenarios if anything is left over;
   T01 despawns test enemies and switches every mod feature off (live, not saved).
4. **Live switches** (no ini edit, no restart): `ga 9` SwarmerPairs, `ga 10` MaxMeleeAttackersHuman, `sq 86` Observe, `plog <0|1>` player log (this one saves to the ini), `ad <on> <dry>` composition adds, `mark <id>`.
5. **What to send back**: nothing. Say you are done: Claude reads `Nioh3Run_*.log`, `Nioh3Training.log`, `Nioh3Training_observe.tsv` and `Nioh3PlayerLog.txt` from the game folder. Your pass / fail / feel notes: the runbook's Copy results button, or just type them.

## Session 1 plan

The order, with minutes, is at the top of `TEST_RUNBOOK.html` (blocks 0 Start up, 1 Camp probe, 2 Facing and data, 3 New code, 4 Composition adds, 5 Existing blocks, 6 Squad rules, 7 Feel, 8 Wrap up).
Gate: if T02's spawned enemies do not take group turns, stop; everything below spawns enemies.

## Command lines the entries use (Training command file)

| Line | What it does |
|---|---|
| `spawnq <charId> [dist cm] [angle deg]` | queued plain spawn (no boss bar), one after another; angle from the camera direction |
| `summon <charId> [dist]` | Training's boss spawn: boss health bar, boss mode, boss music (for boss-bar tests) |
| `kill last` / `despawn all` / `spawnclear` | kill the last spawned enemy / delete every test enemy / drop queued spawns |
| `ga <what> <value>` | live `[GroupAI]` setting (0 Enable, 1 MaxMeleeAttackers, 4 StaggerMs, 5 LiftRoles, 6 Log, 7 LeaveAlone, 8 AggressionYasha, 9 SwarmerPairs, 10 MaxMeleeAttackersHuman; 21 0 = reset counters) |
| `rx <what> <value>` | live `[Reactions]` setting (0 Enable, 8 Guard, 14 Log, 15 TestKey, 16 Triggers, 17 Bosses; 21 0 = reset) |
| `ad <on> [dry]` | live composition adds (`[Spawns] CompositionAdds` / `AddsDryRun`), clears the per-pocket visit state; not saved |
| `plog <0|1>` / `mark <id>` / `recover` | Player log on / off (saved to the ini) / a MARK line in the log / refill HP and Ki |
| `sq <what> <value>` | live `[SquadRules]` (0 Enable, 1 Log, 2+i rule switch, 20+i chance, 40+i cooldown for rules 0-17; rules 18+ use 100+(i-18) / 120+(i-18) / 140+(i-18); 80 0 = reset); i = rule index below |

Live settings are not saved; a restart reads the ini again.

Squad rule index: """ + ", ".join(f"{i} = {k} ({n})" for i, (k, n) in enumerate(zip(SQ, SQNO))) + "."

MD_TAIL = """
## Not covered by the table (needs a real placement or later work)

- **Real side-mission boss** (B9 / B15): Yasha's boss placement (`KITAN_16_ENEMY_BOSS_01`): the mission still completes with
  GroupAI + reactions + Yasha 200% on.
- **Real open-field yokai boss** (B14): e.g. an allowlisted Gozuki / Onryoki placement (`placements/field_boss_goon_allowlist.tsv`):
  stock turn rules while its bar is up.
- **Archer / gunner pocket** (rules 19, 21, 22 with real shooters): the starting-region pocket from the 2 Dec tests (3–4 melee +
  2 ranged bandits). The mage stands in for a shooter in the table; the `common` char (682372) may or may not carry a bow.
- **Edge cases** (B7, B15b): load screens / fast travel / shrine rest with enemies engaged; 120 fps; more than 64 enemies near.
- **Not built yet** (no test): goons / top-ups, camp growth spawning (5.6), burst strip (51), movement control (27). Roles, cap + lanes, role lean, fight membership and composition adds ARE in code (T53-T63). Rules not in code (20 of 53): player-log / state ids
  1, 3, 4, 14, 26, 40 (knockdown / flinch ids come from T51) - status reading 43, 44, 46, 47, 50 - roles + leader 29, 30, 31, 45 -
  live char id 37 (skeletons use human move files) - movement 27, 48 - burst strip 51. Rules 15 (feint the parrier) and 24 use the
  forced cancel (FINDINGS 19.6), not an authentic branch.

## Known risks to watch

- **Spawned vs placed enemies**: if T02 shows spawned enemies do not get group turns, group / squad results from spawned enemies
  are not representative — fall back to field pockets for those scenarios.
- **Forced moves from the pump** (new path, B4): stutter, a move that does not fit, or a crash right after a punish → stop and send
  the log (last REACT / SQUAD line).
- **HOLD lever** (new, squad rules 10, 11, 25, 32): enemies freezing too long or an attack cut off → note which rule (SQUAD hold
  lines name it).
- **Grabs on human weapon sets** are forced only after that enemy used the grab itself: in rules 17 / 20, let each spearman grab
  you once first.
"""


def render_md():
    out = [MD_HEAD, "\n## Scenarios\n"]
    cur = None
    order = {g: i for i, g in enumerate((G0, G1, G2, G3, G4, G5, G6, G7, G8, G9))}
    S.sort(key=lambda r: order.get(r[1], 99))   # stable: entries of one group stay together, no duplicate headings
    for (id_, grp, title, cmds, how, ok, refs) in S:
        if grp != cur:
            out.append(f"\n### {grp}\n\n| CE entry | Do | Pass if | Backlog |\n|---|---|---|---|")
            cur = grp
        out.append(f"| **{id_}** {title} | {how} | {ok} | {refs} |")
    out.append("\n### Exact command lines per entry\n")
    for (id_, grp, title, cmds, *_r) in S:
        out.append(f"- **{id_}**: `" + "` · `".join(cmds or ["(none)"]) + "`")
    out.append(MD_TAIL)
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    main(sys.argv[1])

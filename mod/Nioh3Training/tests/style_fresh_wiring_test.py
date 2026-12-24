"""user 2026-12-23 a fresh round (Training [Summon] FreshRound: beaten -> reset, field boss reset) must leave the style meter
exactly like a fresh fight. Every tick-local `static` of SmFeed (style_meter_game.h) that carries meter state must be put back by a
SM_FRESH() block (or the freshRound block itself); everything else must be in KEEP with the reason. A new static without either fails here,
so state added later cannot silently carry over a reset. Also checks the fresh-round block resets the whole SmState / SrFight / Burst
Break state, the global trackers, AP, and bumps the generation.
    py -I tests/style_fresh_wiring_test.py
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "style_meter", "style_meter_game.h")

KEEP = {
    # log line limiters / log-only state (no score effect)
    **{n: "log limiter" for n in "ccl apl apl2 wl dnl jal jl fxl slf sll gpl gbl jgl jpl bcl jxl pul hl jdl gl rl bl dfl del dl skl cgl bbl slc hgl dpl blT blN evl n mlines pja lastAct".split()},
    # sensors of game state (what the game shows now, not what the meter scored)
    "prevB": "boss HP sensor (fallback path)", "prevBa": "boss HP sensor", "prevP": "player HP sensor", "prevPa": "player HP sensor",
    "fs": "frame meter i-frame reader cache", "wasRB": "pad edge sensor", "prevPerfWin": "perfect Ki window edge sensor",
    "varDead": "player death edge sensor", "frSeen": "the FreshRound serial itself", "rbWas": "pad edge sensor",
    "flagSeen": "re-read when purInit is reset (SM_FRESH)", "lpFreeWas": "follows g_sm.lpFree (SmReset clears it)",
    "atkSet": "learned attack acts (knowledge about moves, not score)",
    "g_evadeNow": "set to 0 every tick", "g_stepDodgeNow": "set to 0 every tick",
    "why": "constant text table",
    # covered by the freshRound block (SmBurstReset on every slot)
    "bbs": "freshRound block", "bbInit": "freshRound block",
    # Boss Rush: the run's earlier cards are held until the rush is over (its own rule)
    "srHold": "Boss Rush run cards", "srHeld": "Boss Rush run cards", "srHeldN": "Boss Rush run cards",
}

def body_of_smfeed(src):
    i = src.index("static void SmFeed(double gdt) {")
    j = src.index("\n}\n", i)
    return src[i:j]

def statics(body):
    names = []
    for m in re.finditer(r"\bstatic\s+(?:volatile\s+)?(?:const\s+)?(?:struct\s+)?[A-Za-z_][A-Za-z_0-9]*(?:\s*\*\s*const)?\s+([^;(]+);", body):
        decl = m.group(1)
        if "SM_FR_CAT" in decl:
            continue
        depth = 0; part = ""; parts = []
        for ch in decl:
            if ch in "[({": depth += 1
            if ch in "])}": depth -= 1
            if ch == "," and depth == 0: parts.append(part); part = ""
            else: part += ch
        parts.append(part)
        for p in parts:
            p = p.split("=")[0].strip().lstrip("*").strip()
            p = re.sub(r"\[.*", "", p).strip()
            if re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", p):
                names.append(p)
    return names

def fresh_text(body):
    out = []
    for m in re.finditer(r"SM_FRESH\(\)\s*\{([^}]*)\}", body):
        out.append(m.group(1))
    k = body.index("if (freshRound) {")
    out.append(body[k:body.index("\n    }\n", k)])
    return "\n".join(out)

def main():
    src = open(SRC, encoding="utf-8").read()
    body = body_of_smfeed(src)
    names = statics(body)
    ft = fresh_text(body)
    bad = []
    for n in names:
        if n in KEEP:
            continue
        if not re.search(r"\b%s\b" % re.escape(n), ft):
            bad.append(n)
    assert len(names) > 60, "parser found too few statics (%d)" % len(names)
    if bad:
        print("style_fresh_wiring_test: FAIL - SmFeed statics not reset by a fresh round and not in KEEP: %s" % ", ".join(sorted(set(bad))))
        return 1
    k = body.index("if (freshRound) {")
    blk = body[k:body.index("\n    }\n", k)]
    for need in ("SmReset(&g_sm)", "SrReset(&g_sr)", "SmBurstReset(&bbs[", "SmFreshGlobals()", "InterlockedIncrement(&g_sm_fresh_gen)"):
        assert need in blk, "fresh-round block lacks " + need
    assert 'ApNewRun("round reset")' in body, "AP run not restarted on a fresh round"
    g = src[src.index("static void SmFreshGlobals(void) {"):]
    g = g[:g.index("\n}\n")]
    for need in ("g_jmp", "g_gap", "g_jug", "g_dn", "g_sm_blk", "g_smfx_q", "g_sr_hitMask", "g_sm_apNote"):
        assert need in g, "SmFreshGlobals lacks " + need
    # SmReset / SrReset clear the whole struct (memset-style), so a field added later is reset too
    assert re.search(r"static inline void SmReset\(SmState\* s\) \{\s*uint8_t\* p = \(uint8_t\*\)s; for \(unsigned i = 0; i < sizeof \*s; \+\+i\) p\[i\] = 0;",
                     open(os.path.join(HERE, "..", "..", "style_meter", "style_meter.h"), encoding="utf-8").read()), "SmReset is no longer a whole-struct clear"
    print("style_fresh_wiring_test: PASS (%d SmFeed statics: %d reset by a fresh round, %d kept with a reason)" % (len(names), len([n for n in names if n not in KEEP]), len([n for n in names if n in KEEP])))
    return 0

if __name__ == "__main__":
    sys.exit(main())

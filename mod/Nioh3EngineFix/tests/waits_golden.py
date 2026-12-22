r"""waits_golden.py - what Engine Fix's wait hooks, tick governor, online guard and 30 s stats lines do, with a fake clock.

    py -I mod/Nioh3EngineFix/tests/waits_golden.py check     compare with golden/waits.txt (needs the built module)
    py -I mod/Nioh3EngineFix/tests/waits_golden.py regen     rewrite golden/waits.txt
    py -I mod/Nioh3EngineFix/tests/waits_golden.py prove     build the module with small mistakes in it; each one must fail the check
                                                             (some minutes; not part of a fastrel run)

waits_host.cpp runs the module, linked again so that file-local names are in its .pdb: the real install first, then L1Wait, hookPeek, fgWait, W6Wait, GfWait, DsQpc, TgOnRates, TgWatchdog,
GovTraceTick, VrrOnlineWatch and the stats thread. It finds them by name, so moving them to other files changes nothing here.
A missing dump prints "SKIP: dumps not found" (paths: golden_ef.py).
"""
import difflib
import pathlib
import re
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import golden_ef as ge  # noqa: E402

GOLDEN = ge.G / "waits.txt"
NAMED, MUT = ge.OUT / "waits_asi", ge.OUT / "waits_mut"
NAMES = re.compile(r"\b(g_l1Timer|g_fgTimer|g_dsTimer|g_waitOnAddress|g_peekSlot|g_gfTls|g_tgState|g_vrrOnlineState|g_govTrace|g_tsInDispUs|g_dqUs)\b|N3PresentApi\* volatile g_tool")
ON = "W3 R1 L1 FG DS W6 GF WL VRR TG IK TS".split()

# (section of the golden that must change, what is wrong, text around it found once in the sources, the part to replace, the mistake).
# A part that ends with ; is a statement, anything else an expression.
MUTANTS = [
    ("L1", "sleeps at exactly margin + minimum", "if (remaining <= thresh) return 0;", "remaining <= thresh", "remaining < thresh"),
    ("L1", "sleeps into the margin", "const uint64_t sleepTicks = remaining - margin;", "remaining - margin", "remaining"),
    ("L1", "stays on with a broken timer", "g_l1Enable = 0;  // timer unusable", "g_l1Enable = 0;", ";"),
    ("L1", "other wait timeout", "WaitForSingleObject(g_l1Timer, 100);", "100", "10"),
    ("L1", "wait not told to the profiler", "if (ht0) diag::NoteWait(N3PB_L1,", "ht0", "ht0 && false"),
    ("W3", "Wine wait of 0 ms", "Sleep(g_w3Ms ? g_w3Ms : 1);", "g_w3Ms ? g_w3Ms : 1", "g_w3Ms"),
    ("W3", "waits although a message is there", "if (!r && g_w3Enable) {", "!r && g_w3Enable", "g_w3Enable != 0"),
    ("W3", "waits not counted", "InterlockedIncrement(&g_w3Count);", "InterlockedIncrement(&g_w3Count);", ";"),
    ("F1", "sleeps past the spin margin", "const int64_t sleepTicks = target - now.QuadPart - margin;", "target - now.QuadPart - margin", "target - now.QuadPart"),
    ("F1", "stays on with a broken timer", "g_fgEnable = 0;  // timer unusable", "g_fgEnable = 0;", ";"),
    ("F1", "trim threshold without the minimum", "trim ? margin + g_fgMinTicks : g_fgThreshTicks", "margin + g_fgMinTicks", "margin"),
    ("W6", "other time-out per round", "g_waitOnAddress(flag, &v, 1, g_w6TimeoutMs);", "g_w6TimeoutMs", "g_w6TimeoutMs + 1"),
    ("W6", "every wait counts as slept", "if (slept) InterlockedIncrement(&g_w6Sleeps);", "slept", "true"),
    ("W6", "no spin first", "const int64_t end = t0.QuadPart + g_w6SpinTicks;", "t0.QuadPart + g_w6SpinTicks", "t0.QuadPart"),
    ("GF", "other time-out per round", "WaitForSingleObject(ev, g_gfTimeoutMs);", "g_gfTimeoutMs", "INFINITE"),
    ("GF", "a new event for every wait", "if (ev) TlsSetValue(g_gfTls, ev);", "TlsSetValue(g_gfTls, ev);", ";"),
    ("GF", "a refused event is waited for", "if (FAILED(hr)) {\n        InterlockedIncrement(&g_gfFallbacks);", "FAILED(hr)", "false"),
    ("DS", "sleeps with 200 us left", "if (left <= (qUs ? freq / 33333 : freq / 5000)) return TRUE;", "left <= (qUs ? freq / 33333 : freq / 5000)",
     "left < (qUs ? freq / 33333 : freq / 5000)"),
    ("DS", "DQ margin not halved", "std::min<int64_t>(g_dsDqMarginUs, qUs / 2)", "qUs / 2", "qUs"),
    ("DS", "other wait timeout", "WaitForSingleObject(g_dsTimer, 2);", "2", "20"),
    ("DS", "late wakes not counted", "InterlockedIncrement(&g_dsLate);", "InterlockedIncrement(&g_dsLate);", ";"),
    ("DS", "skipped sleeps not counted", "{ InterlockedIncrement(&g_dsSkipped); return TRUE; }", "InterlockedIncrement(&g_dsSkipped);", ";"),
    ("TG", "lowers after 1 s", "else if (now - g_tgLowerSince >= 2000)", "2000", "1000"),
    ("TG", "lowers for a difference of 2", "} else if (target + 2 < cur) {", "target + 2 < cur", "target + 1 < cur"),
    ("TG", "governs without L1", "if (!g_tgL1 || !framewaits::g_l1Enable) { g_tgLowerSince = 0; put(2, 0); return; }", "!g_tgL1 || !framewaits::g_l1Enable", "false"),
    ("TG", "floor outside the VRR clamp", "std::max(g_tgFloor, minF + 1)", "minF + 1", "0"),
    ("TG watchdog", "presents may stop for longer", "n.QuadPart - last > f.QuadPart / 4", "f.QuadPart / 4", "f.QuadPart / 2"),
    ("TG watchdog", "cap survives L1 going off", "bool off = !g_tgEnable || !g_tgL1 || !framewaits::g_l1Enable || !vrr_enable;", "!framewaits::g_l1Enable", "false"),
    ("GovTrace", "logs twice a second", "if (now - last < 1000) return;", "1000", "500"),
    ("VRR online guard", "co-op play mode is not online", "reinterpret_cast<const int32_t*>(pm + 0x34) != 0) return true;", "return true;", ";"),
    ("VRR online guard", "unreadable state counts as offline", "return true;  // can't read -> treat as online", "return true;", "return false;"),
    ("VRR online guard", "restores against the player's choice", "const uint32_t want = g_vrrUserEnable ? 1u : 0u;", "g_vrrUserEnable ? 1u : 0u", "1u"),
    ("VRR online guard", "timing stays on online", "vrr_enable = 0;\n            g_vrrOnlineState = 1;", "vrr_enable = 0;", ";"),
    ("stats lines", "W3 per 30 s, not per second", "(n - g_prevW3) / 30", "30", "1"),
    ("stats lines", "W6 slept and spun swapped", "(n.w6s - g_prev.w6s) / 30, (w6n - (n.w6s - g_prev.w6s)) / 30", "(w6n - (n.w6s - g_prev.w6s)) / 30", "(n.w6s - g_prev.w6s) / 30"),
    ("stats lines", "the TG line starts from 0 every time", "pL1 = l1;", "pL1 = l1;", ";"),
    ("stats lines", "the DS line starts from 0 every time", "pW = w; pT = tk; pL = late; pS = sk; pR = pr;", "pL = late;", ";"),
    ("stats lines", "the GF line drops its fallbacks", "pW = w; pF = fb; pT = tk;", "pF = fb;", ";"),
    ("stats lines", "the WL line mixes up total and rate", "(unsigned long long)((cl - pC) / 30), (unsigned long long)cl, wl_enable", "(cl - pC) / 30", "cl"),
    ("stats lines", "the F1 line shows the fixed margin", "(double)(g_fgTrimOn ? g_fgTrim.margin : g_fgMarginTicks)", "g_fgTrimOn ? g_fgTrim.margin : g_fgMarginTicks",
     "g_fgMarginTicks"),
    ("stats lines", "the latency line starts from 0 every time", "  ikAgeSum = lat_agesum; ikAgeCnt = lat_agecnt;", "ikAgeCnt = lat_agecnt;", ";"),
    ("stats lines", "TS takes the next kick, not the one before", "const int64_t k = prev(1, c);", "prev(1, c)", "next(1, c)"),
]


def sources():
    """every source build.bat compiles into the .asi: {source path: (object, compile command)}"""
    text = (ge.ROOT / "build.bat").read_text(encoding="utf-8", errors="replace")
    text = re.sub(r"\^\r?\n", " ", text)
    linked = {o.lower() for o in ge.link_objects()[0]}
    out = {}
    for ln in text.splitlines():
        m = re.search(r"\bcl (/nologo /c .*?)/Fo(\S+\.obj)\s+(\S+\.cpp)", ln)
        if m and m.group(2).lower() in linked:
            out[(ge.ROOT / m.group(3)).resolve()] = (m.group(2), m.group(1))
    return out


def build(mutants):
    """the module linked again from build.bat's objects; the files that hold the waits are compiled again with the same flags plus /Z7, because
    the shipped .pdb has no names for file-local variables. mutants: with every mistake of MUTANTS in it, switched by g_waitsMutant."""
    d = MUT if mutants else NAMED
    d.mkdir(parents=True, exist_ok=True)
    srcs = sources()
    texts = {p: p.read_bytes().decode("utf-8").replace("\r\n", "\n") for p in srcs}
    again = {p for p, t in texts.items() if NAMES.search(t)}
    for n, (_sec, what, around, part, wrong) in enumerate(MUTANTS if mutants else [], 1):
        hits = [(p, t.count(around)) for p, t in texts.items() if around in t]
        if around.count(part) != 1:
            raise ge.Bad(f"mutant {n} ({what}): {part!r} is not there exactly once in {around!r}")
        if sum(c for _, c in hits) != 1:
            raise ge.Bad(f"mutant {n} ({what}): its text is there {sum(c for _, c in hits)} times, not once: {around!r}")
        p = hits[0][0]
        new = f"if (g_waitsMutant == {n}) {{ {wrong} }} else {{ {part} }}" if part.endswith(";") else f"(g_waitsMutant == {n} ? ({wrong}) : ({part}))"
        texts[p] = texts[p].replace(around, around.replace(part, new))
        again.add(p)
    objs, libs, merge = ge.link_objects()
    cmds, inputs = [], [ge.ROOT / o for o in objs]  # build.bat made every object from the sources as they are now
    for i, p in enumerate(sorted(again)):
        obj, flags = srcs[p]
        src = p
        if mutants:
            src = d / f"{pathlib.Path(obj).stem}.cpp"
            head = f'extern "C" {"__declspec(dllexport) " if i == 0 else ""}volatile int g_waitsMutant{" = 0" if i == 0 else ""};\n'
            src.write_bytes((head + texts[p]).encode("utf-8"))
        new_obj = d / f"{pathlib.Path(obj).stem}.obj"
        cmds.append(f'cl {flags} /Z7 /I"{p.parent}" /Fo"{new_obj}" "{src}"')
        objs[[o.lower() for o in objs].index(obj.lower())] = str(new_obj)
    # the linker keeps the first copy of a header's variable (gamerva::g_known): it has to be one with a name
    objs.sort(key=lambda o: not pathlib.Path(o).is_absolute())
    asi = d / "Nioh3EngineFix.asi"
    rsp = d / "link.rsp"
    rsp.write_text("\n".join(["/nologo /DLL /DEBUG:FULL /OPT:REF /OPT:ICF /MACHINE:X64", f'/OUT:"{asi}"', f'/PDB:"{d / "Nioh3EngineFix.pdb"}"', *merge,
                              *(f'"{o}"' for o in objs), *libs]), encoding="utf-8")
    ge.once(d.name, inputs, " && ".join(cmds + [f'link @"{rsp}"']) + (f" && rem {ge.fnv(repr(MUTANTS))}" if mutants else ""), asi)
    return asi


def build_host():
    inputs = [ge.T / "waits_host.cpp", ge.T / "golden_host.cpp"] + [ge.ROOT.parent / p for p in (
        "n3engine/src/core_api.h", "shared/fp_ctx_keys.h", "perf/fgpace.h", "shared/abi/present_abi.h", "shared/abi/probe_abi.h")]
    ge.once("waits_host", inputs, r"cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /wd4505 /permissive- /DUNICODE /D_UNICODE tests\waits_host.cpp "
            r"/Fobuild\golden\ /Febuild\golden\waits_host.exe /link dbghelp.lib shell32.lib advapi32.lib user32.lib winhttp.lib", ge.OUT / "waits_host.exe")


def ini():
    it = ge.everything(False)
    for k in ON:
        it[("Patches", k)] = "1"
    it.update({("Patches", "VRROnline"): "-1", ("VRR", "GovTrace"): "1", ("Tuning", "L1_MarginUs"): "1000", ("Tuning", "L1_MinSleepUs"): "500"})
    return ge.ini_text(it)


def run(asi, symdir, name, dump, args=()):
    lines, _ = ge.run_host("waits", name, asi, symdir, ini(), ["--dump", dump[2], *args], exe="waits_host.exe")
    return "\n".join(["# what the wait hooks, the governor, the online guard and the stats lines do with a fake 10 MHz clock",
                      "# made by py -I mod/Nioh3EngineFix/tests/waits_golden.py regen; do not edit", *lines]) + "\n"


def sections(text):
    out, cur = {}, ""
    for ln in text.splitlines():
        if ln.startswith("## "):
            cur = re.split(r"[:,]", ln[3:])[0]
        out.setdefault(cur, []).append(ln)
    return out


def prove(dump):
    golden = GOLDEN.read_text(encoding="utf-8")
    t0 = time.time()
    asi = build(True)
    print(f"built with {len(MUTANTS)} mistakes, all switched off ({time.time() - t0:.0f} s)", flush=True)
    if run(asi, MUT, "mut0", dump) != golden:
        print("FAIL: the build with every mistake switched off differs from the golden")
        return 1
    want, bad = sections(golden), 0
    for n, (sec, what, *_rest) in enumerate(MUTANTS, 1):
        try:
            got = sections(run(asi, MUT, "mut", dump, ["--mutant", str(n)]))
        except ge.Bad as e:
            print(f"FAIL {n:2} {sec}: {what}: the run broke: {e}")
            bad += 1
            continue
        hit = [s for s in want if got.get(s) != want[s]]
        ok = sec in hit
        bad += not ok
        print(f"{'caught' if ok else 'FAIL: NOT CAUGHT'} {n:2} {sec}: {what}" + (f" (also changes: {', '.join(s for s in hit if s != sec)})" if set(hit) - {sec} else ""), flush=True)
    print(f"{'FAIL: ' + str(bad) + ' not caught' if bad else 'OK: every mistake is caught'}, {len(MUTANTS)} tried ({time.time() - t0:.0f} s)")
    return 1 if bad else 0


def main():
    mode = sys.argv[1] if len(sys.argv) == 2 else ""
    if mode not in ("check", "regen", "prove"):
        print(__doc__)
        return 2
    dump = ge.dump_info("3.00.02")
    if not dump:
        print(f"SKIP: dumps not found - {ge.DUMPS['3.00.02'][0]}")
        return 0
    if not ge.ASI.exists() or not (ge.ROOT / "build" / "Nioh3EngineFix.pdb").exists():
        print(f"FAIL: {ge.ASI} or its .pdb is missing - run build.bat first")
        return 1
    try:
        with ge.locked():
            build_host()
            asi = build(False) if mode != "prove" else None
        if mode == "prove":
            return prove(dump)
        text = run(asi, NAMED, "check", dump)
    except ge.Bad as e:
        print(f"FAIL: {e}")
        return 1
    old = GOLDEN.read_text(encoding="utf-8") if GOLDEN.exists() else ""
    if mode == "regen":
        GOLDEN.write_text(text, encoding="utf-8", newline="\n")
        print("golden/waits.txt " + ("kept" if text == old else "rewritten"))
        return 0
    if text != old:
        print("\n".join(list(difflib.unified_diff(old.splitlines(), text.splitlines(), "golden/waits.txt", "now", lineterm="", n=3))[:200]))
        print("FAIL: the waits no longer do what golden/waits.txt says. If that is intended: waits_golden.py regen")
        return 1
    print(f"OK: golden/waits.txt matches ({len(text.splitlines())} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

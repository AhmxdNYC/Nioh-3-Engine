r"""test_links_unit.py - offline tests for test_links.py (the undeclared cross-mod link guard). Run: py -I test_links_unit.py"""
import importlib.util
import sys
from pathlib import Path

_spec = importlib.util.spec_from_file_location("test_links", Path(__file__).resolve().parent / "test_links.py")
tl = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tl)

g_n = g_bad = 0


def check(cond, what):
    global g_n, g_bad
    g_n += 1
    if not cond:
        g_bad += 1
        print("FAIL " + what)


def man(name, dll, tool=False, uses=(), combos=()):
    return {"name": name, "dll": dll, "tool": tool, "uses": {u.lower() for u in uses}, "combos": {c.lower() for c in combos}}


OWNERS = {"mod/a/": "a", "mod/b/": "b", "mod/c/": "c", "mod/tools/t/": "tools/t", "mod/n3engine/": "n3engine", "mod/nom/": "nom"}


def owner_of(f):
    return next((o for p, o in OWNERS.items() if f.startswith(p)), "infra" if f.startswith("mod/common/") else "")


def run(files, manifests, readers=None):
    reg = tl.Registry(manifests, [("NoMan", "Mods\\NoMan\\Nioh3NoMan.dll")], {"nom": "cl x.c -o build\\Nioh3NoMan.dll"}, owner_of)
    return tl.collect(sorted(files), owner_of, readers or (lambda f: set()), {"T_DLL": "Nioh3Tool"}, reg, lambda f: files[f])


def bad(links):
    return sorted((f, line, c, t) for f, line, _, c, t, ok in links if not ok)


BASE = {"mod/a/manifest.ini": man("Alpha", "Nioh3Alpha.dll"), "mod/b/manifest.ini": man("Beta", "Nioh3Beta.dll"),
        "mod/c/manifest.ini": man("Gamma", "Nioh3Gamma.dll"), "mod/tools/t/manifest.ini": man("Tool", "Nioh3Tool.dll", tool=True)}


def with_(path, **kw):
    m = dict(BASE)
    m[path] = man(BASE[path]["name"], BASE[path]["dll"], BASE[path]["tool"], **kw)
    return m


# --- the scanner
src = ('// GetModuleHandleW(L"Nioh3Beta.dll") in a comment is no lookup\n'
       'HMODULE b = N3ModW(L"Nioh3Beta");\n'
       '/* N3ModA("Nioh3Gamma") */ HMODULE k = GetModuleHandleW(L"kernel32.dll"); HMODULE g = GetModuleHandleW(L"Nioh3.exe");\n'
       'const char* s = "N3ModA(\\"Nioh3Gamma\\")"; const char* t = "x N3ModA(\'Nioh3Gamma\')";\n'
       'p = N3ToolGet(SVC, 1, T_DLL); N3ModIniA("Nioh3EngineNope", own, p, cap); N3ModA(dll); x = LoadLibraryW(L"Mods\\\\Gamma\\\\Nioh3Gamma.dll");\n'
       'GetModuleHandleExW(FLAG, L"Nioh3Gamma.dll", &m);\n')
got = tl.lookups(src, {"T_DLL": "Nioh3Tool"})
check(got == [(2, "Nioh3Beta"), (3, "kernel32.dll"), (3, "Nioh3.exe"), (5, "Nioh3Tool"), (5, "Nioh3EngineNope"),
              (5, "Mods\\\\Gamma\\\\Nioh3Gamma.dll"), (6, "Nioh3Gamma.dll")], f"lookups: {got}")
got = tl.lookups('static const wchar_t* const kDll = L"Nioh3Beta";\nh = N3ModW(kDll); constexpr char kT[] = "Nioh3Gamma"; N3ModA(kT); N3ModA(kOther);\n', {})
check(got == [(2, "Nioh3Beta"), (2, "Nioh3Gamma")], f"a lookup by a string constant counts: {got}")
check(tl.stem('Mods\\\\Gamma\\\\Nioh3Gamma.dll') == "nioh3gamma" and tl.stem("Nioh3X.asi") == "nioh3x", "stem")

# --- negative: an undeclared mod link fails, with file:line, caller and target
files = {"mod/a/x.cpp": 'void f() {\n  HMODULE m = N3ModA("Nioh3Beta");\n}\n'}
check(bad(run(files, BASE)) == [("mod/a/x.cpp", 2, "Alpha", "Beta")], "undeclared Combo fails")
check("declares no Combo=" in tl.Registry(BASE, [], {}, owner_of).why("Alpha", "Beta"), "message names Combo=")
# --- positive: Combo= on the caller passes
check(bad(run(files, with_("mod/a/manifest.ini", combos=["Beta"]))) == [], "caller Combo passes")
# --- partner side: Combo= on the target's manifest counts too (Mod Forge shows it on both cards)
check(bad(run(files, with_("mod/b/manifest.ini", combos=["Alpha"]))) == [], "partner-side Combo passes")
check(bad(run(files, with_("mod/c/manifest.ini", combos=["Alpha"]))) != [], "a third mod's Combo does not count")
# --- own module, core loader, Windows and game names are fine; an unknown Nioh3 name is not
files = {"mod/a/y.c": 'N3ModA("Nioh3Alpha"); GetModuleHandleW(L"Core.dll"); GetModuleHandleW(L"Nioh3Engine.asi");\n'
                      'GetModuleHandleW(L"ntdll.dll"); GetModuleHandleW(L"Nioh3.exe"); N3ModA("Nioh3Typo");\n'}
check(bad(run(files, BASE)) == [("mod/a/y.c", 2, "Alpha", "?")], f"self/core/os ok, unknown fails: {bad(run(files, BASE))}")
# --- tools: Uses= is the declaration; a Combo= with a tool does not count
files = {"mod/a/z.c": 'f = N3ToolGet(N3_T_SVC, 1, T_DLL);\n'}
check(bad(run(files, BASE)) == [("mod/a/z.c", 1, "Alpha", "Tool")], "tool without Uses fails")
check(bad(run(files, with_("mod/a/manifest.ini", uses=["Tool"]))) == [], "Uses=Tool passes")
check(bad(run(files, with_("mod/a/manifest.ini", combos=["Tool"]))) != [], "Combo=Tool is not Uses=")
check("no Uses=Tool" in tl.Registry(BASE, [], {}, owner_of).why("Alpha", "Tool"), "message names Uses=")
# --- tests/ folders are not shipped code; the loader (n3engine) looks up anything
files = {"mod/a/tests/t.cpp": 'N3ModA("Nioh3Beta");\n', "mod/n3engine/src/l.cpp": 'N3ModA("Nioh3Beta");\n'}
check(bad(run(files, BASE)) == [], "tests and the loader are not checked")
# --- infra: a shared header's lookup belongs to every module that builds it
files = {"mod/common/h.h": 'N3ModA("Nioh3Beta");\n'}
got = bad(run(files, with_("mod/a/manifest.ini", combos=["Beta"]), lambda f: {"a", "c"}))
check(got == [("mod/common/h.h", 1, "Gamma", "Beta")], f"infra attributed to its readers: {got}")
# --- a module with no manifest (key from n3modlist.h via its build.bat DLL) cannot declare anything
files = {"mod/nom/n.c": 'N3ModA("Nioh3Beta");\n'}
check(bad(run(files, BASE)) == [("mod/nom/n.c", 1, "NoMan", "Beta")], "no-manifest module fails")
check("ships no manifest.ini" in tl.Registry(BASE, [], {}, owner_of).why("NoMan", "Beta"), "no-manifest message")
# --- parts of one mod (PARTS): Engine Fix and its three split-out DLLs reach each other, both ways; nobody else gets in
PART = ("EngineFix", "FramePacing", "FpsShaders", "Streaming")
reg = tl.Registry({**BASE, **{f"mod/{n}/manifest.ini": man(n, f"Nioh3{n}.dll") for n in PART}}, [], {}, owner_of)
check(tl.PARTS == (frozenset(n.lower() for n in PART),), "PARTS is exactly Engine Fix's four DLLs")
check(all(reg.allowed(a, b) for a in PART for b in PART), "the four parts look each other up freely")
check(not any(reg.allowed("Alpha", n) or reg.allowed(n, "Alpha") for n in PART), "another mod is not a part, in either direction")
# --- a module on hold: its manifest.hold.ini stands in, unless the folder has a manifest.ini
check(tl.module_manifests(["mod/a/manifest.ini", "mod/a/manifest.hold.ini", "mod/b/manifest.hold.ini", "mod/b/x.ini", "mod/b/tests/manifest.hold.ini"])
      == ["mod/a/manifest.ini", "mod/b/manifest.hold.ini"], "one manifest per module, manifest.ini first")
# --- one result per file:line + caller + target (Acquire / Release on one line)
files = {"mod/a/w.c": 'if (x) N3ToolAcquire(S, "A", T_DLL); else N3ToolRelease(S, "A", T_DLL);\n'}
check(len(run(files, BASE)) == 1, "deduped per line")

print(f"test_links_unit: {g_n} checks, {g_bad} failed")
sys.exit(1 if g_bad else 0)

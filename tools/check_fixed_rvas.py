r"""check_fixed_rvas.py - list every hard-coded game address (image base + fixed RVA) in the mods that is not found by pattern.

    py -I tools/check_fixed_rvas.py              # report, exit 1 if any use is not in tools/fixed_rvas_allow.txt
    py -I tools/check_fixed_rvas.py --json F     # also write the uses as JSON (input of tools/aob_audit.py)
    py -I tools/check_fixed_rvas.py --tests      # include mod/*/tests

A game patch moves code and data, so every `base + 0xRVA` (or `base + kConst` with a hex constant) points at the wrong bytes
after an update. Addresses resolved through Site("name") (BossRematch sites.json -> sites_gen.h) are found by byte pattern at
startup and are not reported. Kinds:
  literal   base + 0x1234567
  const     base + kName              (kName is a hex constant defined somewhere under mod/)
  table     base + name[i] / for (v : name) ... base + v: the RVAs sit in an initializer table (each hex entry is listed)
  helper    Helper(0xRVA): a function whose RVA parameter it adds to the base (BytesAt, CallGameBool, Ptr, ...)
  local aliases (uintptr_t b = g_base;) count as the base too
  bound     base + 0x... used only as a range limit (< / > compare, round value) - reported, never counted
Grva(...) (EngineFix src/gamerva.h) marks a use as pattern-resolved: the wrapper is looked through, and the RVA must be in
the mod's rvas.json (made by mod/<mod>/tools/gen_rvas.py), else it is reported UNLST.
The allowlist (tools/fixed_rvas_allow.txt) holds `path:0xRVA` lines (line-number free, so edits do not break it) or `path:*`.
Warn-only from the build scripts until the audit (notes/aob-audit.md) is worked off.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import modlist  # noqa: E402

ALLOW = ROOT / "tools" / "fixed_rvas_allow.txt"
SIZE_OF_IMAGE = 0x52FB000  # Nioh3.exe 6AA7C106 (mod/Nioh3BossRematch/sites.json "build")
MIN_RVA = 0x1001  # 0x1000 = start of .text (a range bound, same on every build)

BASE = r"(?<![\w.>])(?:[A-Za-z_]\w*(?:\.|->))?(?:g_|s_|m_)?(?:img\.|g_img\.)?(?:mod|image|img|exe|game)?_?[Bb]ase(?!\w)"
RX_LIT = re.compile(BASE + r"\s*\+\s*(0x[0-9A-Fa-f]+)\b")
RX_CONST = re.compile(BASE + r"\s*\+\s*(k[A-Z]\w*)\b(?!\s*\[)")
RX_TABLE = re.compile(BASE + r"\s*\+\s*([A-Za-z_]\w*)\s*\[")
RX_DEF = re.compile(r"\b(k[A-Z]\w*)\s*(?:=|\{)\s*(0x[0-9A-Fa-f]+)\b")
RX_DEFINE = re.compile(r"#\s*define\s+(k[A-Z]\w*)\s+\(?(0x[0-9A-Fa-f]+)")
RX_ARR = re.compile(r"\b([A-Za-z_]\w*)\s*\[[^\]]*\]\s*=\s*\{", re.S)
RX_FOR = re.compile(r"\bfor\s*\([^:;()]*?\b(\w+)\s*:\s*([A-Za-z_]\w*)\s*\)")
RX_ALIAS = re.compile(r"\b(?:auto|uintptr_t|uint64_t|uint8_t\s*\*|const\s+uintptr_t|const\s+uint64_t|const\s+auto)\s+(\w+)\s*=\s*(?:\([^()]*\)\s*)?" + BASE + r"\s*;")
RX_FUNC = re.compile(r"^[ \t]*(?:static\s+|inline\s+|__attribute__\s*\(\([\w, ]*\)\)\s*|__declspec\s*\(\w+\)\s*)*[\w:<>*& ]+?\b([A-Z]\w*)\s*\(([^()]*)\)\s*(?:const\s*)?\{", re.M)
RX_PARAM = re.compile(r"(?:uint32_t|uint64_t|uintptr_t|size_t|DWORD)\s+(rva|tgt|target|site|at|addr|off)\s*$")
RX_HEX = re.compile(r"\b0x([0-9A-Fa-f]{4,8})\b")


def strip(src):
    """drop comments and string literals, keep newlines (line numbers stay valid)"""
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * src.count("\n", i, j))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and src[j] != c and src[j] != "\n":
                j += 2 if src[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


# #anybuild: EngineFix compiles these top-level feature folders, not the old
# copies under mod/Nioh3EngineFix/src (tools/ef_src.py); their uses count for the EngineFix rvas.json.
EF_FEATURES = ("perf", "fps120", "crash_guards", "loading", "input", "fpsshader", "framepacing")
# Folders without a table of their own -> the mod whose rvas.json (Grva table) they use. A folder with an rvas.json is its own owner,
# and every module folder is scanned: a new mod needs no entry here.
OWNER = dict({d: "Nioh3EngineFix" for d in EF_FEATURES}, boss_rematch="Nioh3BossRematch", camki="Nioh3CamKiProbe",
             training="Nioh3Training", practice="Nioh3Training", common="Nioh3Training", frame_meter="Nioh3Training",
             weather="Nioh3Training", overlay="tools/menu")
OWNER.update({d: d for d in modlist.rva_tables()})
FOLDERS = sorted(set(OWNER) | {m.folder for m in modlist.mods()})


def owner(rel):
    """mod (rvas.json owner) of a path relative to the repo root: mod/<Mod>/... or a shared folder in OWNER"""
    p = rel.split("/")
    d = "/".join(p[1:3]) if p[1] == "tools" else p[1]
    return OWNER.get(d, d)


def stale_ef_copy(f):
    """mod/Nioh3EngineFix/src/<name> left behind when <name> moved to a feature folder (not compiled any more)"""
    p = f.relative_to(ROOT).as_posix().split("/")
    return p[:3] == ["mod", "Nioh3EngineFix", "src"] and len(p) == 4 and any((ROOT / "mod" / d / p[3]).exists() for d in EF_FEATURES)


def files(tests):
    pats = ["mod/*/src/**/*.cpp", "mod/*/src/**/*.h", "mod/Nioh3Training/src/**/*.c", "mod/*.h", "mod/shared/**/*.h", "mod/shared/**/*.cpp"]
    pats += ["mod/%s/**/*.%s" % (d, x) for d in FOLDERS for x in ("cpp", "h", "c", "inc")]
    if tests:
        pats += ["mod/*/tests/**/*.cpp", "mod/*/tests/**/*.h"]
    seen = set()
    for p in pats:
        for f in sorted(ROOT.glob(p)):
            if "build" in f.relative_to(ROOT).parts:  # build output: a test's generated unit is not source
                continue
            if f not in seen and f.name != "sites_gen.h" and (tests or "tests" not in f.relative_to(ROOT).parts) and not stale_ef_copy(f):
                seen.add(f)
                yield f


def mentions(mod, keys):
    """#anybuild: {source file name: set of RVAs} - every hex literal (code, not comments) in a live source of `mod`, or in a
    local header it #includes, that is one of `keys` (the mod's rvas.json RVAs). Catches the addresses scan() cannot see
    through (Grva(kSite) kept in a variable, Grva(table[i].rva), helper parameters); a stray match only makes the feature's
    gamerva::SitesOk check one more address."""
    texts = {}
    for f in files(False):
        if owner(f.relative_to(ROOT).as_posix()) == mod and f.name != "rvas_gen.h":  # the pattern table itself
            texts[f.resolve()] = strip(f.read_text(encoding="utf-8", errors="replace"))
    own = {f: {int(h.group(1), 16) for h in RX_HEX.finditer(t)} & keys for f, t in texts.items()}
    out = {}
    for f, t in texts.items():
        got = set(own[f])
        for m in re.finditer(r'#\s*include\s+"([^"]+)"', f.read_text(encoding="utf-8", errors="replace")):
            h = (f.parent / m.group(1)).resolve()
            got |= own.get(h, set())
        out.setdefault(f.name, set()).update(got)
    return out


def table_entries(text, name, lo=MIN_RVA):
    """hex RVAs inside the initializer of array name[] = { ... } (first definition in text)"""
    for m in RX_ARR.finditer(text):
        if m.group(1) != name:
            continue
        depth, j = 0, m.end() - 1
        while j < len(text):
            depth += {"{": 1, "}": -1}.get(text[j], 0)
            if depth == 0:
                break
            j += 1
        body = text[m.end():j]
        line0 = text.count("\n", 0, m.end()) + 1
        return [(line0 + body.count("\n", 0, h.start()), int(h.group(1), 16)) for h in RX_HEX.finditer(body)
                if lo <= int(h.group(1), 16) < SIZE_OF_IMAGE]
    return []


def call_args(text, pos):
    """top-level comma-separated arguments of the call whose '(' is at text[pos]"""
    depth, cur, out, j = 0, [], [], pos
    while j < len(text):
        c = text[j]
        if c in "([{":
            depth += 1
            if depth == 1:
                j += 1
                continue
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                out.append("".join(cur).strip())
                return out
        elif c == "," and depth == 1:
            out.append("".join(cur).strip())
            cur = []
            j += 1
            continue
        cur.append(c)
        j += 1
    return out


def unwrap(text):
    """drop every Grva( ... ) wrapper (keep its argument) so the raw forms below still match; returns (text, lines with Grva)"""
    marked = {text.count("\n", 0, m.start()) + 1 for m in re.finditer(r"\bGrva\s*\(", text)}
    while True:
        m = re.search(r"\bGrva\s*\(", text)
        if not m:
            return text, marked
        depth, j = 1, m.end()
        while j < len(text) and depth:
            depth += {"(": 1, ")": -1}.get(text[j], 0)
            j += 1
        text = text[:m.start()] + text[m.end():j - 1] + text[j:]


def mod_table(rel):
    """RVAs of the mod's rvas.json (pattern table behind Grva), None if the mod has none"""
    f = ROOT / "mod" / owner(rel) / "rvas.json"
    if not f.exists():
        return None
    return {int(e["rva"], 16) for e in json.loads(f.read_text())["rvas"]}


def scan(tests=False):
    srcs, marks = {}, {}
    for f in files(tests):
        srcs[f], marks[f] = unwrap(strip(f.read_text(encoding="utf-8", errors="replace")))
    consts = {}
    # #170748: a k-constant resolves to the using file's own definition, else to one in a header it #includes; only then
    # to any file defining that name (charhelp_sites.h kCallAt vs groupthink120.cpp kCallAt labelled 0x23D81A3 charhelp.cpp)
    incs = {f: [(f.parent / m.group(1)).resolve() for m in re.finditer(r'#\s*include\s+"([^"]+)"', f.read_text(encoding="utf-8", errors="replace"))]
            for f in srcs}

    def pick(d, f):
        if f in d:
            return d[f]
        for h in incs.get(f, ()):
            for g, v in d.items():
                if g.resolve() == h:
                    return v
        return next(iter(d.values()))
    for f, t in srcs.items():
        for rx in (RX_DEF, RX_DEFINE):
            for m in rx.finditer(t):
                consts.setdefault(m.group(1), {})[f] = int(m.group(2), 16)
    # helpers taking an RVA parameter that they add to the image base: Name -> argument index
    helpers, wrapped_helpers = {}, set()
    for f, t in srcs.items():
        for m in RX_FUNC.finditer(t):
            params = [x.strip() for x in m.group(2).split(",")]
            body = t[m.end():m.end() + 1500]
            bl = t.count("\n", 0, m.end()) + 1
            for i, prm in enumerate(params):
                pm = RX_PARAM.search(prm)
                hb = BASE + r"|(?<![\w.>])B(?!\w)" if "/Nioh3Training/" in str(f).replace("\\", "/") else BASE
                g = re.search("(?:" + hb + r")\s*\+\s*" + pm.group(1) + r"\b", body) if pm else None
                if g:
                    helpers[m.group(1)] = i
                    if bl + body.count("\n", 0, g.start()) in marks[f]:
                        wrapped_helpers.add(m.group(1))
    # macros that pass a parameter on to an RVA helper (#158711: Training HOOK_SET(slot, rva, ncopy, detour) -> HookTr/HookPatch)
    for _ in range(2):
        for f, t in srcs.items():
            for m in re.finditer(r"#\s*define\s+([A-Z]\w*)\s*\(([^()]*)\)(.*)", t):
                params = [x.strip() for x in m.group(2).split(",")]
                for hm in re.finditer(r"\b(%s)\s*\(" % "|".join(map(re.escape, helpers)) if helpers else r"(?!x)x", m.group(3)):
                    args = call_args(m.group(3), hm.end() - 1)
                    i = helpers[hm.group(1)]
                    a = args[i].strip("() ") if i < len(args) else ""
                    if a in params and m.group(1) not in helpers:
                        helpers[m.group(1)] = params.index(a)
    uses = []

    def add(rel, ln, kind, v, expr, **kw):
        if MIN_RVA <= v < SIZE_OF_IMAGE:
            uses.append(dict(file=rel, line=ln, kind=kind, rva=v, expr=expr, **kw))

    def table(f, name, rel, ln, expr, lo):
        for tf in [f] + [g for g in srcs if g != f]:
            ent = table_entries(srcs[tf], name, lo if not name.startswith("k") else MIN_RVA)
            if ent:
                trel = tf.relative_to(ROOT).as_posix()
                for eln, v in ent:
                    add(trel, eln, "table", v, expr, name=name, used_at="%s:%d" % (rel, ln))
                return

    for f, t in srcs.items():
        rel = f.relative_to(ROOT).as_posix()
        aliases = sorted({m.group(1) for m in RX_ALIAS.finditer(t)} - {"base"})
        if rel.startswith("mod/Nioh3Training/"):
            aliases = sorted(set(aliases) | {"B"})  # Training's image base is `static uintptr_t B` (training.c)
        base = "(?:%s)" % "|".join([BASE] + [r"(?<![\w.>])%s(?!\w)" % re.escape(x) for x in aliases])
        rx_lit = re.compile(base + r"\s*\+\s*(0x[0-9A-Fa-f]+|\d{5,9}(?![\w.]))\b" if rel.startswith("mod/Nioh3Training/") else base + r"\s*\+\s*(0x[0-9A-Fa-f]+)\b")
        rx_const = re.compile(base + r"\s*\+\s*(k[A-Z]\w*)\b(?!\s*\[)")
        rx_table = re.compile(base + r"\s*\+\s*([A-Za-z_]\w*)\s*\[")
        lines = t.split("\n")
        for ln, line in enumerate(lines, 1):
            for m in rx_lit.finditer(line):
                v = int(m.group(1), 0)
                if v < MIN_RVA:
                    continue
                before = line[:m.start()].rstrip()
                kind = "literal"
                if v >= SIZE_OF_IMAGE or ((v & 0xFFFF) == 0 and re.search(r"(<=?|>=?)\s*\(?\s*$", before)):
                    kind = "bound"
                uses.append({"file": rel, "line": ln, "kind": kind, "rva": v, "expr": m.group(0)})
            # base + ( ... ): every RVA literal inside the parenthesised expression (ternary picks, sums) - #158477:
            # `g_base + (which ? 0x74C128 : 0x74C2FC)` was missed because only `base + 0x...` matched outside Training
            for m in re.finditer(base + r"\s*\+\s*\(", line):
                depth, j = 1, m.end()
                while j < len(line) and depth:
                    depth += {"(": 1, ")": -1}.get(line[j], 0)
                    j += 1
                for h in re.finditer(r"\b0x([0-9A-Fa-f]{4,8})\b", line[m.end():j - 1]):
                    v = int(h.group(1), 16)
                    if MIN_RVA <= v < SIZE_OF_IMAGE:
                        uses.append({"file": rel, "line": ln, "kind": "literal", "rva": v, "expr": "%s... 0x%X ...)" % (m.group(0), v)})
            # (p - base) compared with a literal RVA: a build-pinned address check (all mods, was Training only)
            for m in re.finditer(r"(?<![\w.>])([\w.>-]+?)\s*-\s*(?:" + base + r")\)?\s*(==|!=|<=?|>=?)\s*(0x[0-9A-Fa-f]{5,8})\b", line):
                v = int(m.group(3), 16)
                if MIN_RVA <= v < SIZE_OF_IMAGE:
                    kind = "bound" if m.group(2) not in ("==", "!=") and (v & 0xFFFF) == 0 else "literal"
                    uses.append({"file": rel, "line": ln, "kind": kind, "rva": v, "expr": m.group(0)})
            for m in rx_const.finditer(line):
                d = consts.get(m.group(1))
                if d:
                    add(rel, ln, "const", pick(d, f), m.group(0), name=m.group(1))
            for m in rx_table.finditer(line):
                table(f, m.group(1), rel, ln, m.group(0), 0x10000)
        # range-for over a table whose element (or element.field) is added to the base within 20 lines
        for m in RX_FOR.finditer(t):
            var, arr = m.group(1), m.group(2)
            ln = t.count("\n", 0, m.start()) + 1
            body = "\n".join(lines[ln - 1:ln + 20])
            if re.search(base + r"\s*\+\s*" + re.escape(var) + r"\b", body):
                table(f, arr, rel, ln, "%s + %s (for %s : %s)" % ("base", var, var, arr), 0x10000)
        # calls to RVA helpers with a literal RVA argument
        if helpers:
            for m in re.finditer(r"\b(%s)\s*\(" % "|".join(map(re.escape, helpers)), t):
                if re.match(r"[\w:<>*& ]+\s$", t[max(0, m.start() - 40):m.start()].split("\n")[-1] or "x") and \
                        re.search(r"(bool|void|int|uint\w*|uintptr_t)\s+$", t[max(0, m.start() - 40):m.start()]):
                    continue  # the definition itself
                args = call_args(t, m.end() - 1)
                i = helpers[m.group(1)]
                if i < len(args):
                    h = re.fullmatch(r"\(?\s*(?:\(\s*\w+\s*\))?\s*0x([0-9A-Fa-f]+)\s*\)?", args[i])
                    if h:
                        add(rel, t.count("\n", 0, m.start()) + 1, "helper", int(h.group(1), 16),
                            "%s(%s)" % (m.group(1), args[i]), name=m.group(1))
                    elif re.fullmatch(r"k[A-Z]\w*", args[i]) and args[i] in consts:
                        d = consts[args[i]]
                        add(rel, t.count("\n", 0, m.start()) + 1, "helper", pick(d, f),
                            "%s(%s)" % (m.group(1), args[i]), name=m.group(1))
    # pattern-resolved: the use sits on a Grva( line (table: the use line; helper: the helper's own base + rva line)
    tables = {}
    for u in uses:
        rel = u.get("used_at", "%s:%d" % (u["file"], u["line"]))
        uf, ul = rel.rsplit(":", 1)
        span = range(int(ul), int(ul) + 21) if "(for " in u["expr"] else (int(ul),)  # range-for: the loop body
        wrapped = (u["kind"] == "helper" and u["name"] in wrapped_helpers) or any(k in marks.get(ROOT / uf, ()) for k in span)
        if uf not in tables:
            tables[uf] = mod_table(uf)
        u["wrapped"] = wrapped
        u["listed"] = tables[uf] is not None and u["rva"] in tables[uf]
    # one row per (file, line, rva)
    seen, out = set(), []
    for u in uses:
        k = (u["file"], u["line"], u["rva"])
        if k not in seen:
            seen.add(k)
            out.append(u)
    out.sort(key=lambda u: (u["file"], u["line"], u["rva"]))
    return out, helpers


def main():
    a = sys.argv[1:]
    uses, helpers = scan("--tests" in a)
    print("RVA helpers: " + ", ".join("%s(arg %d)" % kv for kv in sorted(helpers.items())))
    allow = set()
    if ALLOW.exists():
        allow = {l.split("#")[0].strip().lower() for l in ALLOW.read_text().splitlines() if l.split("#")[0].strip()}
    bad = []
    for u in uses:
        u["allowed"] = ("%s:0x%x" % (u["file"], u["rva"])).lower() in allow or ("%s:*" % u["file"]).lower() in allow
        tag = ("bound" if u["kind"] == "bound" else "allow" if u["allowed"] else
               ("grva" if u["listed"] else "UNLST") if u["wrapped"] else "RAW")
        if tag in ("RAW", "UNLST"):
            bad.append(u)
        print("%s:%d: %-5s %-7s 0x%07X  %s%s" % (u["file"], u["line"], tag, u["kind"], u["rva"], u["expr"],
                                               "  (used at %s)" % u["used_at"] if "used_at" in u else ""))
    counted = [u for u in uses if u["kind"] != "bound"]
    for m in sorted({u["file"].split("/")[1] for u in counted}):
        mu = [u for u in counted if u["file"].split("/")[1] == m]
        print("  %-18s %4d uses: %4d RAW, %4d via Grva + pattern table, %d Grva but not in rvas.json, %d allowlisted" % (
            m, len(mu), sum(1 for u in mu if not u["wrapped"] and not u["allowed"]), sum(1 for u in mu if u["wrapped"] and u["listed"]),
            sum(1 for u in mu if u["wrapped"] and not u["listed"]), sum(1 for u in mu if u["allowed"])))
    print("fixed-RVA uses: %d (%d unique RVAs) in %d files, %d RAW/unlisted, %d range bounds ignored"
          % (len(counted), len({u["rva"] for u in counted}), len({u["file"] for u in counted}), len(bad), len(uses) - len(counted)))
    if "--json" in a:
        pathlib.Path(a[a.index("--json") + 1]).write_text(json.dumps(uses, indent=1))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

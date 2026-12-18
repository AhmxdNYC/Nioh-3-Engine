"""rw/tr-smfeed-160251 proof: SmFeed (style_meter_game.h, 697 lines) split into 23 ordered phase helpers.

The split is generated: transform() below applied to the base revision's style_meter_game.h must give the committed
file exactly (text and C tokens), so the rules below are the whole change. Usage:
    python3 tests/split_proof_smfeed.py [base-rev, default BASE af520603c]   -> IDENTICAL, rest of the file unchanged
    python3 tests/split_proof_smfeed.py [base-rev] --tamper          -> self-test: a one-character edit must give DIFFER
transform(file_text) -> new file_text. Rules (each keeps behavior):
 R1 SmFeed's body (after `if (!g_cfg_sm) return;`) is cut at fixed top-level statements into ordered phases; each phase
    becomes `static void SmFeed<Name>(SmFeedCtx* fd)` holding exactly those statements, called in the same order.
 R2 A non-static top-level local used in more than one phase becomes a member of SmFeedCtx (one per SmFeed call,
    on SmFeed's stack, same lifetime). Its uses become `fd->name`; its declaration becomes an assignment of the same
    initializer (`T a = x, b = y;` -> `fd->a = x, fd->b = y;`: comma operator, same left-to-right order); no
    initializer -> nothing (uninitialized like before); an all-zero brace initializer `{0}` / `{0.f, 0.f}` ->
    `memset(fd->a, 0, sizeof fd->a);`. A leading `const` on a non-pointer is dropped in the member type.
 R3 A top-level `static` local used in more than one phase moves to file scope as `static T SmFeed_name` with the same
    initializer (statics are initialized once at load either way); its uses become `SmFeed_name`.
 R4 Everything else (statics / locals used in one phase, nested blocks, comments, strings) is moved verbatim.
 R5 `gdt` (SmFeed's parameter) is a ctx member set first: `fd.gdt = gdt;`.
Guards: a nested declaration that shadows a ctx/hoisted name is scope-tracked (that block keeps its own variable);
`fd`, `SmFeedCtx`, `SmFeed_*` must not occur in the base; member access after `.` / `->` is never renamed.
"""
import re

PHASES = [  # (first line text prefix of the phase's first statement or comment, helper name)
    ("    if (!g_hpdmg_hooked) HpDmgHookInstall(", "SmFeedHits"),
    ("    int ifr = 0, ki = 0, kiPerf = 0;", "SmFeedPlayer"),
    ("    // #126821 startup of the current run", "SmFeedRunMarks"),
    ("    // #127213 guardian spirit skill", "SmFeedSkills"),
    ("    const LONG soul = InterlockedExchange(&g_soul_uses, 0);", "SmFeedPositions"),
    ("    if (g_cfg_sm_movelog && pl) {", "SmFeedMoveLog"),
    ("    const int sty = pl ? SmStyleSwitched(", "SmFeedAvoidWindow"),
    ("    // Result card. srSlotA / srSlotT", "SmFeedBossHits"),
    ("    const int srWas = g_sr.on;", "SmFeedRunStart"),
    ("    const int r0 = g_sm.rank, a0 = g_sm.active;", "SmFeedAvoid"),
    ("    float ph = 0.f, pk = -1.f, pd = -1.f, pn = -1.f, ps = -1.f;", "SmFeedGrapple"),
    ("    const int def0 = SmDefCount(", "SmFeedHitPoints"),
    ("    float pbb = 0.f, bbHitPts = 0.f; int bbN = 0;", "SmFeedBurst"),
    ("    // human: Displacement!: the window's avoid is held", "SmFeedDisplace"),
    ("    if (maMark) g_sm.maUses++;", "SmFeedBonuses"),
    ("    float pp = -1.f;", "SmFeedDefense"),
    ("    // human 2026-11-28: defensive variety: the types that scored", "SmFeedVariety"),
    ("    // human 2026-11-26: slow-move pause.", "SmFeedDrain"),
    ("    const int vis = pl && (g_cfg_sm_always", "SmFeedFightEnd"),
    ("    {   static int bbl;  // human: Burst Break log", "SmFeedBurstLog"),
    ("    {   // #127085 one pop-up per scored bonus", "SmFeedPopups"),
    ("    if (blocked > 0) {  // live check of the guarded-hit signal", "SmFeedEventLog"),
    ("    InterlockedExchange(&g_sm_rank, r1);", "SmFeedPublish"),
]
HEAD = "static void SmFeed(double gdt) {"
FIRST = "    if (!g_cfg_sm) return;"
TYPES = {"int", "float", "double", "char", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "LONG", "DWORD", "unsigned", "BOOL", "HMODULE", "SrInput", "FmiState"}
QUAL = {"static", "const", "volatile"}
ID = re.compile(r"[A-Za-z_]\w*")


def mask(s):
    """comments and string/char literal contents -> spaces (same length, same newlines)."""
    o = list(s); i, n = 0, len(s)
    while i < n:
        if s.startswith("//", i):
            j = s.find("\n", i); j = n if j < 0 else j
            for k in range(i, j): o[k] = " "
            i = j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2); j = n if j < 0 else j + 2
            for k in range(i, j):
                if s[k] != "\n": o[k] = " "
            i = j
        elif s[i] in "\"'":
            q, j = s[i], i + 1
            while j < n and s[j] != q: j += 2 if s[j] == "\\" else 1
            for k in range(i + 1, j): o[k] = " "
            i = j + 1
        else:
            i += 1
    return "".join(o)


TOKRE = re.compile(r"[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|\S")


def toks(code, base=0):
    return [(m.start() + base, m.group(0)) for m in TOKRE.finditer(code)]


def is_type(t, nxt):
    return t in TYPES or (re.match(r"^(Sm|Sr|Fm)[A-Z]\w*$", t) is not None and nxt is not None and (ID.fullmatch(nxt) or nxt == "*"))


def statements(tk):
    """top-level statements of a token list: [(i0, i1)] inclusive token index ranges."""
    out, d, p, s0 = [], 0, 0, 0
    kinds = []  # per open brace: True = initializer brace (`= {`, `, {` / `{ {` inside one)
    for i, (_, t) in enumerate(tk):
        if t == "{":
            pv = tk[i - 1][1] if i else ";"
            kinds.append(pv == "=" or (pv in (",", "{") and bool(kinds) and kinds[-1]))
            d += 1
        elif t == "}":
            d -= 1
            init = kinds.pop()
            if d == 0 and p == 0 and not init:
                # `}` closing a statement block; an `else` / `__except` / `while` continues it
                nx = tk[i + 1][1] if i + 1 < len(tk) else None
                if nx not in ("else", "__except", "while"):
                    out.append((s0, i)); s0 = i + 1
                continue
        elif t in "([": p += 1
        elif t in ")]": p -= 1
        elif t == ";" and d == 0 and p == 0:
            out.append((s0, i)); s0 = i + 1
    assert s0 == len(tk), "trailing tokens"
    return out


def parse_decl(tk, i0, i1):
    """declaration statement -> (prefix tokens idx range, [declarator dict]) or None."""
    i = i0; quals = []
    while tk[i][1] in QUAL: quals.append(tk[i][1]); i += 1
    nxt = tk[i + 1][1] if i + 1 <= i1 else None
    if not is_type(tk[i][1], nxt): return None
    tstart = i
    i += 1
    while tk[i][1] in TYPES: i += 1  # 'unsigned int' style
    decls, cur, d = [], None, 0
    j = i
    start = j
    while j <= i1:
        t = tk[j][1]
        if t in "([{": d += 1
        elif t in ")]}": d -= 1
        if d == 0 and (t == "," or j == i1):
            decls.append((start, j - 1 if t in ",;" else j)); start = j + 1
        j += 1
    out = []
    for a, b in decls:
        k = a; ptr = False
        while tk[k][1] == "*": ptr = True; k += 1
        name = tk[k][1]; assert ID.fullmatch(name), (name, tk[a:b + 1])
        k += 1; dims = []
        while k <= b and tk[k][1] == "[":
            e = k
            while tk[e][1] != "]": e += 1
            dims.append((k, e)); k = e + 1
        init = (k + 1, b) if k <= b and tk[k][1] == "=" else None
        assert init or k > b, tk[a:b + 1]
        out.append(dict(a=a, b=b, ptr=ptr, name=name, dims=dims, init=init))
    return dict(quals=quals, tstart=tstart, tend=i - 1, static="static" in quals, decls=out)


def transform(text):
    L = text.split("\n")
    h = L.index(HEAD); assert L[h + 1] == FIRST
    e = h + 1
    while L[e] != "}": e += 1
    body_lines = L[h + 2:e]  # after FIRST, before closing brace
    body = "\n".join(body_lines) + "\n"
    code = mask(body)
    for bad in ("fd", "SmFeedCtx"):
        assert not re.search(r"\b%s\b" % bad, code), bad
    assert not re.search(r"\bSmFeed_", code)
    # phase start offsets
    starts = []
    off = 0; line_off = []
    for l in body_lines: line_off.append(off); off += len(l) + 1
    pi = 0
    for li, l in enumerate(body_lines):
        if pi < len(PHASES) and l.startswith(PHASES[pi][0]):
            starts.append(line_off[li]); pi += 1
    assert pi == len(PHASES) and starts[0] == 0, (pi, len(PHASES))
    tk = toks(code)
    st = statements(tk)
    # every phase start must be a statement start (or a comment right before one)
    st_starts = [tk[a][0] for a, _ in st]
    ph_of_stmt = []
    for a, b in st:
        p = max(k for k, s in enumerate(starts) if s <= tk[a][0])
        ph_of_stmt.append(p)
    for k, s in enumerate(starts):
        nxt = min(x for x in st_starts if x >= s)
        assert code[s:nxt].strip() == "", ("phase boundary inside a statement", PHASES[k])
    # top-level declarations
    decl_stmt = {}
    names = {}  # name -> (phase, static, stmt idx, declarator)
    for si, (a, b) in enumerate(st):
        d = parse_decl(tk, a, b)
        if d:
            decl_stmt[si] = d
            for dc in d["decls"]:
                assert dc["name"] not in names, ("redeclared at top level", dc["name"])
                names[dc["name"]] = (ph_of_stmt[si], d["static"], si, dc)
    names["gdt"] = (-1, False, None, None)
    # uses per phase with scope tracking: nested declarations shadow top-level names until their block ends
    def phase_of_off(o):
        return max(k for k, s in enumerate(starts) if s <= o)
    used = {n: set() for n in names}
    ref = []  # token indexes that refer to top-level names
    stack = [set()]
    top_decl_name_tok = set()
    for si, d in decl_stmt.items():
        for dc in d["decls"]:
            k = dc["a"]
            while tk[k][1] == "*": k += 1
            top_decl_name_tok.add(k)
    depth = 0; forscope = []
    i = 0
    nested_decl_tok = set()
    # find nested declarations: statements inside blocks / for-inits that start with a type
    for i, (o, t) in enumerate(tk):
        if t == "{": depth += 1; stack.append(set())
        elif t == "}": depth -= 1; stack.pop()
    # second pass, real
    stack = [set()]; depth = 0
    pend_for = []  # (paren depth at for '(', names) -> shadow until end of the for statement (approx: enclosing block keeps it)
    i = 0
    while i < len(tk):
        o, t = tk[i]
        if t == "{": stack.append(set()); depth += 1
        elif t == "}": stack.pop(); depth -= 1
        # nested declaration start: previous token is ; { } ( or ')' of else?, and depth>=1 or inside for(
        prev = tk[i - 1][1] if i else ";"
        if (depth >= 1 or prev == "(") and prev in (";", "{", "}", "(", ")", "else") and (t in QUAL or is_type(t, tk[i + 1][1] if i + 1 < len(tk) else None)):
            j = i
            while tk[j][1] in QUAL: j += 1
            if is_type(tk[j][1], tk[j + 1][1]) and not (tk[j + 1][1] in ("(",) ):
                # collect declarator names until ; at this level
                k = j + 1; dd = 0; expect = True
                while k < len(tk):
                    tt = tk[k][1]
                    if tt in "([{": dd += 1
                    elif tt in ")]}":
                        if dd == 0: break
                        dd -= 1
                    elif dd == 0 and tt == ";": break
                    elif dd == 0 and tt == ",": expect = True
                    elif expect and tt == "*": pass
                    elif expect and ID.fullmatch(tt):
                        if tt in names:
                            if prev == "(":
                                raise AssertionError("for-init shadows top-level " + tt)
                            stack[-1].add(tt)
                        nested_decl_tok.add(k); expect = False
                    elif expect: expect = False
                    k += 1
        if ID.fullmatch(t) and t in names and i not in nested_decl_tok:
            pv = tk[i - 1][1] if i else ""
            if pv not in (".", "->") and not any(t in s for s in stack[1:]):
                ref.append(i); used[t].add(phase_of_off(o))
        i += 1
    members, hoisted = [], []
    for n, (p, stc, si, dc) in names.items():
        multi = len(used[n] | ({p} if p >= 0 else set())) > 1 or p < 0
        if not multi: continue
        (hoisted if stc else members).append(n)
    members_set, hoisted_set = set(members), set(hoisted)
    # edits on body text: (start, end, replacement)
    edits = []
    for i in ref:
        n = tk[i][1]
        if n in members_set: edits.append((tk[i][0], tk[i][0] + len(n), "fd->" + n))
        elif n in hoisted_set: edits.append((tk[i][0], tk[i][0] + len(n), "SmFeed_" + n))
    # declaration statements that declare members / hoisted names: rewrite whole statement
    ref_set = set(ref)
    struct_lines, static_lines = [], []
    def src(a, b):  # original text of token range a..b
        return body[tk[a][0]:tk[b][0] + len(tk[b][1])]
    def with_edits(a, b):  # text of a..b with the name edits applied
        s0, s1 = tk[a][0], tk[b][0] + len(tk[b][1])
        out, pos = [], s0
        for (x, y, r) in sorted(edits):
            if x >= s0 and y <= s1:
                out.append(body[pos:x]); out.append(r); pos = y
        out.append(body[pos:s1]); return "".join(out)
    for si, d in sorted(decl_stmt.items()):
        dn = [dc["name"] for dc in d["decls"]]
        if not any(n in members_set or n in hoisted_set for n in dn): continue
        a, b = st[si]
        # drop name edits inside this statement's declarator names (we rebuild it)
        typ = src(d["tstart"], d["tend"])
        quals = [q for q in d["quals"] if q != "static"]
        runs = []  # (kind, [dc])
        for dc in d["decls"]:
            k = "m" if dc["name"] in members_set else "h" if dc["name"] in hoisted_set else "l"
            if runs and runs[-1][0] == k and k != "h": runs[-1][1].append(dc)
            else: runs.append((k, [dc]))
        parts = []
        for k, dcs in runs:
            if k == "m":
                asg = []
                for dc in dcs:
                    dims = "".join(src(x, y) for x, y in dc["dims"])
                    cq = " ".join(quals) + " " if (dc["ptr"] and quals) else ""
                    struct_lines.append(f"    {cq}{typ}{'*' if dc['ptr'] else ''} {dc['name']}{dims};")
                    if dc["init"] is None: continue
                    ia, ib = dc["init"]
                    if tk[ia][1] == "{":
                        inner = [t for _, t in tk[ia + 1:ib]]
                        assert all(t in (",", "0", "0.f") for t in inner), inner
                        asg.append(("memset", dc["name"]))
                    else:
                        asg.append(("=", f"fd->{dc['name']} = {with_edits(ia, ib)}"))
                eq = [x for o_, x in asg if o_ == "="]
                if eq: parts.append(", ".join(eq) + ";")
                for o_, x in asg:
                    if o_ == "memset": parts.append(f"memset(fd->{x}, 0, sizeof fd->{x});")
            elif k == "h":
                dc = dcs[0]
                txt = with_edits(dc["a"], dc["b"])
                txt = re.sub(r"^(\**)" + dc["name"], r"\1SmFeed_" + dc["name"], txt)
                static_lines.append(f"static {' '.join(quals) + ' ' if quals else ''}{typ} {txt};")
            else:
                ds = ", ".join(with_edits(dc["a"], dc["b"]) for dc in dcs)
                parts.append(f"{' '.join(d['quals']) + ' ' if d['quals'] else ''}{typ} {ds};")
        new = " ".join(parts)
        s0, s1 = tk[a][0], tk[b][0] + 1
        edits = [x for x in edits if not (x[0] >= s0 and x[1] <= s1)]
        if not new:  # declaration with nothing left: drop it with its separating space, or its whole line when alone on it
            ls, le = body.rfind("\n", 0, s0) + 1, body.find("\n", s1)
            if body[ls:s0].strip() == "" and body[s1:le].strip() == "": s0, s1 = ls, le + 1
            elif body[s1:s1 + 1] == " ": s1 += 1
        edits.append((s0, s1, new))
    # apply edits
    out, pos = [], 0
    for (x, y, r) in sorted(edits):
        assert x >= pos, ("overlap", x, pos)
        out.append(body[pos:x]); out.append(r); pos = y
    out.append(body[pos:])
    nb = "".join(out)
    # map phase starts into the edited text: phase starts are at line starts with no edit crossing them
    shift = lambda o: o + sum(len(r) - (y - x) for (x, y, r) in edits if y <= o)
    nstarts = [shift(s) for s in starts] + [len(nb)]
    helpers = []
    for k, (_, name) in enumerate(PHASES):
        seg = nb[nstarts[k]:nstarts[k + 1]].rstrip("\n").rstrip()
        seg = re.sub(r"[ \t]+$", "", seg, flags=re.M)
        helpers.append(f"static void {name}(SmFeedCtx* fd) {{\n{seg}\n}}")
    blk = ["// SmFeed state shared by its phases (one per call, on SmFeed's stack): the locals more than one phase uses.",
           "typedef struct SmFeedCtx {", "    double gdt;"] + [l for l in struct_lines] + ["} SmFeedCtx;",
           "// SmFeed's function statics that more than one phase uses (same initializers)."] + static_lines + helpers
    parent = [HEAD, FIRST, "    SmFeedCtx fd;", "    fd.gdt = gdt;"] + [f"    {n}(&fd);" for _, n in PHASES] + ["}"]
    # body uses gdt as fd->gdt already (gdt is a member)
    comment = h - 1  # keep SmFeed's own comment line right above it
    newL = L[:comment] + "\n".join(blk).split("\n") + L[comment:h] + parent + L[e + 1:]
    return "\n".join(newL), dict(members=members, hoisted=hoisted)


if __name__ == "__main__":
    import sys
    from pathlib import Path
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, tokens
    # Pinned (#161198): BASE is the fixed pre-split revision. Later splits change other parts of this file, so the
    # whole-file regeneration and the rest-of-file check run on the file at this split's own commit SPLIT, and the
    # tip check is: SmFeed, its 23 helpers and its SmFeedCtx block are token-identical at the tip and at SPLIT.
    BASE = "af520603c"
    SPLIT = "621393f1"
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    rev = args[0] if args else BASE
    REL = "mod/Nioh3Training/src/style_meter/style_meter_game.h"
    base = base_text(rev, REL)
    tip = (TRAINING / "src/style_meter/style_meter_game.h").read_text(encoding="utf-8")
    if "--tamper" in sys.argv:
        k = tip.index('"STYLE JUMP: takeoff act %u')
        tip = tip[:k + 1] + "s" + tip[k + 2:]
    cur = cached_text(SPLIT, REL) if rev == BASE else tip
    fns = __import__("split_proof_lib").functions

    def feed_parts(src):
        names = sorted(n for n, _, _ in fns(src) if n.startswith("SmFeed"))
        ctx = src[src.index("// SmFeed state shared by its phases"):]
        ctx = ctx[:ctx.index("} SmFeedCtx;")]
        return names, [tokens(func_text(src, n)) for n in names] + [tokens(ctx)]

    tip_same = feed_parts(tip) == feed_parts(cur)
    print(f"SmFeed + helpers + SmFeedCtx at the tip vs {SPLIT if cur is not tip else 'tip'}:", "IDENTICAL" if tip_same else "DIFFER")
    gen, info = transform(base)
    print(f"SmFeed: {len(PHASES)} phase helpers, {len(info['members'])} SmFeedCtx members, {len(info['hoisted'])} hoisted statics ({' '.join(info['hoisted'])})")
    print("text:", "IDENTICAL" if gen == cur else "DIFFER")
    rc = compare(f"file regenerated from {rev} vs committed", gen, cur)
    old_fn = func_text(base, "SmFeed")
    rest_b, rest_c = base.replace(old_fn, ""), cur
    for n, a, b in [x for x in __import__("split_proof_lib").functions(cur) if x[0].startswith("SmFeed")]:
        rest_c = rest_c.replace(func_text(cur, n), "")
    blk0 = rest_c.index("// SmFeed state shared by its phases")
    blk1 = rest_c.index("// FpTick, after FmFeed (FpLock held).")
    rest_c = rest_c[:blk0] + rest_c[blk1:]
    same = tokens(rest_b) == tokens(rest_c)
    print("rest of style_meter_game.h (all but SmFeed / its ctx, statics, helpers):", "IDENTICAL" if same else "DIFFER")
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(rc or (gen != cur) or not same or not tip_same, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))

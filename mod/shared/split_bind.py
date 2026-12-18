r"""split_bind.py - argument-binding check for the rewrite/untangle function-split proofs (offline, no game).

The split_proof_*.py scripts put each helper body back in place of its call and compare tokens with the base function.
That alone never checks that the call's ARGUMENTS reach the right PARAMETERS: with `KbBreakEnd(..., kc, km)` and a
helper declared `(..., float km, float kc)` the body text is unchanged, so the rebuilt function still matches the base,
yet at run time kc and km are swapped (ally/0 #162082).

This module binds every parameter to its call-site argument before the body is compared:

  bind(helper_src, call_src) -> helper body text with each parameter name replaced by its argument expression
                                (`*p` with argument `&x` becomes `x`, `p->f` becomes `x.f`), so a swapped pair
                                no longer matches the base function.

split_proof scripts import it (see mod/Nioh3Training/tests/split_proof_lib.py `rebuild`), and it runs on its own:

  python3 -I mod/shared/split_bind.py BASE SPLIT [path ...] [--why]

    For every function that exists in BASE and changed in SPLIT, every call to a helper that is new in SPLIT is bound
    (nested new helpers are expanded first) and aligned with the BASE function's tokens. Each argument token must sit
    on the same token in BASE; one that sits on ANOTHER argument of the same call is a binding SWAP (fails). Then, as a
    tamper, two distinct arguments of every call are swapped and the check must report the swap (CAUGHT), otherwise
    the call is printed WEAK (the base alignment could not tell them apart). Ends "BINDING OK" or "BINDING FAILED".
    Two kinds of split glue are lined up before aligning: a struct that gathers the base function's locals
    (`fd . blocked` vs base `blocked`, flatten) and an expression the base kept in a local first (`const int item = E;`,
    the split passes E for parameter item: bound to `item`, Binder.alias; also through a struct-of-locals and for a
    one-token reference `const std::string& t = text;`). Argument tokens that still cannot be aligned are counted as
    'unaligned' (unverified, not a failure); --why prints each one with its base and split context.

    More split/rewrite glue lined up (#162362): `C ? &X : nullptr` arguments (truth test -> C, *p -> X); function-local
    static tables (dropped from both sides); base functions the split REMOVED are inlined into the base caller the way
    new helpers are inlined into the split (callers pair by call set: HookOrbit..HookOut -> InstallCallHook); read-only
    fields of `static STRUCT OBJ = {...}` descriptors fold to their initializer; static const byte tables compare by
    content and `sizeof` by length; enum / `const T NAME = number` names fold to the number; `%s` string-literal
    arguments are written into the format string; `&F` of a function is F; `if (nullptr && ...)` is dead. Expression
    calls keep the call as ONE glue token. In a replaced region of different length an argument token aligns when the
    base has the same text the same distance from either fixed edge.
    Limit: a WRONG constant (a byte table, a string, another descriptor) shows as unaligned, not as a failure.
"""
import difflib
import os
import re
import subprocess
import sys

KEYWORDS = {
    "if", "for", "while", "switch", "return", "sizeof", "else", "do", "case", "default", "break", "continue", "goto",
    "const", "volatile", "static", "inline", "__forceinline", "unsigned", "signed", "struct", "class", "enum", "union",
    "int", "char", "short", "long", "float", "double", "void", "bool", "auto", "register", "extern", "typedef",
    "new", "delete", "throw", "try", "catch", "__try", "__except", "__finally", "__declspec", "__attribute__",
    "noexcept", "override", "final", "constexpr", "template", "typename", "namespace", "using", "operator", "decltype",
    "alignof", "_Alignof", "__int64", "__stdcall", "__cdecl", "__fastcall", "WINAPI", "CALLBACK", "restrict", "__restrict",
}


# ---------------------------------------------------------------- tokens
def strip_comments(s):
    out, i, n = [], 0, len(s)
    while i < n:
        if s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        elif s[i] in "\"'":
            q, j = s[i], i + 1
            while j < n and s[j] != q:
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


_TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|::|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|\S')


def tokens(s):
    """C/C++ tokens, comments and preprocessor lines dropped."""
    s = strip_comments(s)
    s = re.sub(r"^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", " ", s, flags=re.M)
    return _TOK.findall(s)


def _close(t, i):
    """index of the token matching the opener t[i]"""
    o = t[i]
    c = {"(": ")", "[": "]", "{": "}"}[o]
    d = 0
    for k in range(i, len(t)):
        if t[k] == o:
            d += 1
        elif t[k] == c:
            d -= 1
            if d == 0:
                return k
    return len(t) - 1


def functions(t, every=False):
    """{name: (params tokens, body tokens)} for every function definition in a token list (namespaces/classes too).
    every=True: {name: [(params, body), ...]} with every definition of that name (overloads, same name in namespaces)."""
    res, i, n = {}, 0, len(t)
    while i < n:
        if t[i] == "{":  # a container block reached without a function head: step inside it
            i += 1
            continue
        if re.match(r"[A-Za-z_]\w*$", t[i]) and t[i] not in KEYWORDS and i + 1 < n and t[i + 1] == "(" and (i == 0 or t[i - 1] not in (".", "->", "=", "(", ",", "return")):
            k = _close(t, i + 1)
            j = k + 1
            while j < n and (t[j] in ("const", "noexcept", "override", "final", "volatile") or t[j] == "->" or (j > k + 1 and t[j - 1] == "->")):
                j += 1
            if j < n and t[j] == ":" and t[i - 1] != "?":  # constructor initializer list
                while j < n and t[j] != "{":
                    j = _close(t, j) + 1 if t[j] in "([" else j + 1
            if j < n and t[j] == "{":
                e = _close(t, j)
                if every:
                    res.setdefault(t[i], []).append((t[i + 2:k], t[j + 1:e]))
                else:
                    res.setdefault(t[i], (t[i + 2:k], t[j + 1:e]))
                i = e + 1
                continue
            i = k + 1
            continue
        i += 1
    return res


def split_top(t, sep=",", angle=False):
    """split at top-level sep; angle=True also nests <...> (declarations: std::map<K, V>& m)"""
    out, cur, d = [], [], 0
    for x in t:
        if x in ("(", "[", "{") or (angle and x == "<"):
            d += 1
        elif x in (")", "]", "}") or (angle and x == ">"):
            d -= 1
        elif angle and x == ">>":
            d -= 2
        if x == sep and d == 0:
            out.append(cur)
            cur = []
        else:
            cur.append(x)
    if cur:
        out.append(cur)
    return out


def param_names(ptoks):
    """parameter names in order; None for an unnamed one, [] for (void)/()."""
    if not ptoks or ptoks == ["void"]:
        return []
    names = []
    for p in split_top(ptoks, angle=True):
        p = split_top(p, "=")[0] if "=" in p else p  # C++ default argument
        m = None
        for k in range(len(p) - 3):  # function pointer: ( * name ) (...)
            if p[k] == "(" and p[k + 1] in ("*", "&") and re.match(r"[A-Za-z_]\w*$", p[k + 2]) and p[k + 3] == ")":
                m = p[k + 2]
        if m is None:
            while p and p[-1] in ("]",):  # array: name [ N ]
                p = p[:p.index("[")] if "[" in p else p[:-1]
            ids = [x for x in p if re.match(r"[A-Za-z_]\w*$", x) and x not in KEYWORDS]
            m = ids[-1] if len(ids) >= 2 or (ids and p[-1] == ids[-1] and len(p) > 1) else None
        names.append(None if m == "..." else m)
    return names


# ---------------------------------------------------------------- binding
class Tok(str):
    """a token that remembers which call arguments produced it: tags = ((call id, arg index), ...)"""
    tags = ()
    state = None  # "OBJ.field" of a descriptor state field (fold_fields)


STATE = {}  # descriptor OBJ -> its state (written) fields, filled by descriptors()


def _tag(x, tags):
    t = Tok(x)
    t.tags = tags
    return t


def _adapter_cast(a):
    """`( const uint16_t ( * ) [ AM_MAXROWS ] ) own` -> `own`: a call-site pointer cast that only adds const or views
    an array as a row pointer passes the same variable (Training AmParse, #162704). Arithmetic casts (`(int)x`) stay."""
    a = list(a)
    if len(a) >= 4 and str(a[0]) == "(" and _close(a, 0) == len(a) - 2 and re.match(r"[A-Za-z_]\w*$", str(a[-1])):
        ty = [str(x) for x in a[1:-2]]
        if "*" in ty and all(re.match(r"[A-Za-z_]\w*$|\d+$|[()\[\]*]$|::$", x) for x in ty):
            return a[-1:]
    return a


def _optional_ref(a):
    """`C ? & X : nullptr` (an out/in pointer that is null unless C) -> (C tokens, X), else None"""
    a = [str(x) for x in a]
    q = split_top(a, "?")
    if len(q) != 2 or not q[0]:
        return None
    r = q[1]
    if len(r) == 4 and r[0] == "&" and re.match(r"[A-Za-z_]\w*$", r[1]) and r[2] == ":" and r[3] in ("nullptr", "NULL", "0"):
        return q[0], r[1]
    return None


def _subst(body, params, args, cid):
    """replace each parameter name with its argument tokens (simultaneous), tagged (cid, index).

    An argument `C ? & X : nullptr` (pointer set only when C) binds per use: `*p` -> X, `p->f` -> X.f, and a truth test
    of p (`if (p)`, `p ?`, `!p`, `p &&`) -> C, which is how the base function wrote it before the split."""
    pmap = {p: k for k, p in enumerate(params) if p}
    out, i = [], 0
    while i < len(body):
        x = body[i]
        prev = body[i - 1] if i else ""
        if x in pmap and prev not in (".", "->", "::") and not (i + 1 < len(body) and body[i + 1] == "::"):
            k = pmap[x]
            a = args[k] if k < len(args) else []
            opt = _optional_ref(a)
            if opt:
                cond, var = opt
                nxt = str(body[i + 1]) if i + 1 < len(body) else ""
                tg = (x.tags if isinstance(x, Tok) else ()) + ((cid, k),)
                if out and out[-1] == "*" and _unary(out, len(out) - 1):
                    out[-1] = _tag(var, tg)
                    i += 1
                    continue
                if nxt == "->":
                    out += [_tag(var, tg), Tok(".")]
                    i += 2
                    continue
                head = str(body[i - 2]) if i >= 2 else ""
                test = (nxt == "?" and str(prev) in ("(", ",", "{", "=", "return", "!", "&&", "||", ":")) or (
                    nxt in (")", "&&", "||") and (str(prev) in ("!", "&&", "||") or (str(prev) == "(" and head in ("if", "while", "!", "&&", "||", "("))))
                if test:
                    out += [_tag(y, tg) for y in cond]
                    i += 1
                    continue
            if len(a) == 2 and a[0] == "&" and re.match(r"[A-Za-z_]\w*$", a[1]):  # &x passed for an out-pointer
                if out and out[-1] == "*" and _unary(out, len(out) - 1):
                    out.pop()
                    out.append(_tag(a[1], x.tags + ((cid, k),) if isinstance(x, Tok) else ((cid, k),)))
                    i += 1
                    continue
                if i + 1 < len(body) and body[i + 1] == "->":
                    out.append(_tag(a[1], ((cid, k),)))
                    out.append(Tok("."))
                    i += 2
                    continue
            base_tags = x.tags if isinstance(x, Tok) else ()
            for y in a:
                out.append(_tag(y, base_tags + ((cid, k),)))
            i += 1
            continue
        out.append(x)
        i += 1
    return out


def _unary(out, i):
    """is out[i] (a '*' or '&') a prefix operator? (not a multiplication / bitwise and)"""
    if i == 0:
        return True
    p = str(out[i - 1])
    if p in KEYWORDS:
        return True
    if p == ")":  # if (...) *p = ...  / while (...) *p ...: the ')' closes a statement head
        d = 0
        for k in range(i - 1, -1, -1):
            d += (str(out[k]) == ")") - (str(out[k]) == "(")
            if d == 0:
                return k > 0 and str(out[k - 1]) in ("if", "while", "for", "switch")
        return False
    return not re.match(r"[\w\])]", p)


class Binder:
    def __init__(self, helpers, base=None, overloads=None):
        self.helpers = helpers  # name -> (params tokens, body tokens) of helpers new in the split
        # name -> [(params, body, new)] every definition of that name in the split tree (menu::Value(id, buf, n, color)
        # in an unchanged file and the new draw::Value(it, rx, ...) are two functions): a call binds to the definition
        # whose parameter count fits its argument count; one that is not new is no helper call at all (#162364)
        self.overloads = overloads or {}
        self.calls = []  # (caller, helper, args)
        self.defs = []  # the (params, body) each recorded call bound to
        self.swap = None  # (call index, i, j): tamper, swap these two arguments of that call
        self.base = [str(x) for x in base] if base is not None else None  # base function tokens (hoisted-local aliases)

    def alias(self, a):
        """an argument expression that the base function stored in a local first (`const int item = E;`, the split
        passes E for parameter item) binds to that local's NAME, so the helper's uses align with the base's uses.
        Only a multi-token expression found exactly as `NAME = E ;` in the base qualifies."""
        b, n = self.base, len(a)
        if not b:
            return a
        orig = a
        a = [str(x) for x in flatten(a, b)]  # `v [ m . bs ] . body` (struct-of-locals) is base `v [ bs ] . body`
        n = len(a)
        for i in range(1, len(b) - n - 1):
            if b[i] == "=" and b[i + 1:i + 1 + n] == a and b[i + 1 + n] in (";", ",") and re.match(r"[A-Za-z_]\w*$", b[i - 1]) and b[i - 1] not in KEYWORDS:
                # one token: only a reference (`const std::string& t = text;`), a copy may change on its own
                if n >= 2 or (i >= 2 and b[i - 2] == "&"):
                    return [b[i - 1]]
        return orig

    def pick(self, name, args):
        """the definition of helper name a call with these arguments binds to: the one whose parameter list takes that
        many arguments; none fits (or one definition): the first, so a real arity error still shows."""
        for p, b, new in self.overloads.get(name, ()):
            if _arity_ok(p, args):
                return (p, b) if new else None
        return self.helpers[name]

    def expand(self, body, depth=0):
        """expand calls to new helpers inside body: statement calls inline their bound body, every call is recorded."""
        out, i = [], 0
        while i < len(body):
            x = body[i]
            if x in self.helpers and i + 1 < len(body) and body[i + 1] == "(" and (not i or body[i - 1] not in (".", "->", "::")) and depth < 12:
                k = _close(body, i + 1)
                args = split_top(body[i + 2:k])
                hdef = self.pick(x, args)
                if hdef is None:  # an existing same-named function (another overload): not a helper call
                    out.append(x)
                    i += 1
                    continue
                cid = len(self.calls)
                self.calls.append((x, args))
                self.defs.append(hdef)
                if self.swap and self.swap[0] == cid:
                    _, a, b = self.swap
                    args = list(args)
                    args[a], args[b] = args[b], args[a]
                args = [_adapter_cast(a) for a in args]
                if self.base is not None:
                    args = [self.alias(a) for a in args]
                    self.calls[cid] = (x, args)
                params, hbody = self.defs[cid]
                inner = self.expand(list(hbody), depth + 1)
                bound = _subst(inner, param_names(params), args, cid)
                stmt = k + 1 < len(body) and body[k + 1] == ";" and (not out or out[-1] in (";", "{", "}", ")", "else", ":"))
                if stmt:
                    out.extend(bound)
                    i = k + 2
                else:  # expression call: keep the call as ONE glue token, append the bound body after it so its tokens can
                    # align too (the call's own argument text, left as tokens, took the base anchors from the body: #162362)
                    out.append(Tok(f"\x01{x}()"))
                    out.extend(bound)
                    i = k + 1
                continue
            out.append(x)
            i += 1
        return out


def bind(helper_src, call_src):
    """helper body text with its parameters bound to the call's arguments (for split_proof_*.py rebuilds)."""
    h = functions(tokens(helper_src))
    if len(h) != 1:
        raise ValueError("bind: helper_src must hold exactly one function")
    (name, (params, body)), = h.items()
    ct = tokens(call_src)
    k = ct.index(name)
    args = split_top(ct[k + 2:_close(ct, k + 1)])
    names = param_names(params)
    if len(args) != len([p for p in names if p is not None]) and names:
        raise ValueError(f"bind: {name} takes {len(names)} parameters, call passes {len(args)}")
    return " ".join(_subst(body, names, args, 0))


def flatten(rebuilt, base_toks):
    """struct-of-locals glue: the split gathers the base function's locals into one struct (`SmFeedCtx fd;` passed as
    `&fd`), so the rebuilt body reads `fd . blocked` where the base reads `blocked`. Every `X .` / `X ->` whose X does
    not occur in the base function at all is dropped; the field token keeps X's binding tags."""
    names = set(base_toks)
    out, i = [], 0
    while i < len(rebuilt):
        x = rebuilt[i]
        if (i + 2 < len(rebuilt) and str(rebuilt[i + 1]) in (".", "->") and re.match(r"[A-Za-z_]\w*$", str(x)) and str(x) not in names
                and str(x) not in KEYWORDS and (not out or str(out[-1]) not in (".", "->", "::"))):
            f = rebuilt[i + 2]
            out.append(_tag(str(f), getattr(x, "tags", ()) + getattr(f, "tags", ())))
            i += 3
            continue
        out.append(x)
        i += 1
    return out


# ---------------------------------------------------------------- constant folds (both sides, before aligning)
def _num(x):
    try:
        return int(re.sub(r"[uUlL]+$", "", x), 0)
    except ValueError:
        return None


def _array_defs(t):
    """every `static const T NAME[N] = { numbers };` in t -> [(index of `static`, NAME, (content token, N))]"""
    res = []
    for i in range(len(t) - 6):
        if str(t[i]) == "static" and str(t[i + 1]) == "const":
            j = i + 2
            while j < len(t) and re.match(r"[A-Za-z_]\w*$", str(t[j])) and str(t[j + 1]) != "[":
                j += 1
            if j + 4 < len(t) and str(t[j + 1]) == "[" and re.match(r"[A-Za-z_]\w*$", str(t[j])):
                k = _close(t, j + 1)
                if k + 2 < len(t) and str(t[k + 1]) == "=" and str(t[k + 2]) == "{":
                    e = _close(t, k + 2)
                    vals = [_num(str(x)) for x in split_top(t[k + 3:e]) for x in x] if t[k + 3:e] else []
                    if vals and None not in vals:
                        res.append((i, str(t[j]), ("\x02arr:" + ",".join(map(str, vals)), len(vals))))
    return res


def const_arrays(t):
    """`static const T NAME[N] = { numbers };` -> {NAME: (content token, N)} (file scope; fold_consts scopes a body's own)"""
    return {n: v for _, n, v in _array_defs(t)}


def const_values(t):
    """`enum { A = 256, B = 14 };` and `static const/constexpr T NAME = number;` -> {NAME: number text}"""
    st, res = [str(x) for x in t], {}
    for i in range(len(st) - 1):
        if st[i] == "enum":
            j = i + 1
            while j < len(st) and st[j] != "{" and st[j] != ";":
                j += 1
            if j < len(st) and st[j] == "{":
                for d in split_top(st[j + 1:_close(st, j)]):
                    if len(d) == 3 and d[1] == "=" and _num(d[2]) is not None:
                        res[d[0]] = str(_num(d[2]))
        elif st[i] in ("const", "constexpr") and (i == 0 or st[i - 1] in ("static", ";", "{", "}", "constexpr")):
            j = i + 1
            while j + 3 < len(st) and re.match(r"[A-Za-z_]\w*$", st[j]) and st[j + 1] != "=":
                j += 1
            if j + 3 < len(st) and st[j + 1] == "=" and _num(st[j + 2]) is not None and st[j + 3] == ";" and j > i + 1:
                res[st[j]] = str(_num(st[j + 2]))
    return res


def fold_consts(t, arrays, values=None):
    """a byte table is compared by content (`kHead` in base HookOrbit == `kOrbitHead` in the split) and `sizeof NAME`
    by its length (base wrote `15`). The body's own tables shadow the file's from their definition to the end of their
    block: base functions inlined into one body (HookOrbit..HookOut, CamKi M1) each define their own `kHead` (#162704)."""
    defs = {i: (n, v) for i, n, v in _array_defs(t)}
    scopes = [dict(arrays)]
    local = scopes[-1]
    out, i = [], 0
    while i < len(t):
        x = str(t[i])
        prev = str(out[-1]) if out else ""
        if i in defs:
            scopes[-1][defs[i][0]] = defs[i][1]
        if x == "{":
            scopes.append(dict(scopes[-1]))
        elif x == "}" and len(scopes) > 1:
            scopes.pop()
        local = scopes[-1]
        if x == "sizeof":
            j = i + 1
            par = j < len(t) and str(t[j]) == "("
            nm = str(t[j + 1]) if par and j + 2 < len(t) and str(t[j + 2]) == ")" else str(t[j]) if j < len(t) else ""
            if nm in local:
                tags = sum((getattr(y, "tags", ()) for y in t[i:j + (3 if par else 1)]), ())
                out.append(_tag(str(local[nm][1]), tags) if tags else Tok(str(local[nm][1])))
                i = j + (3 if par else 1)
                continue
        if x in local and prev not in (".", "->", "::") and not (i + 1 < len(t) and str(t[i + 1]) == "["):
            out.append(_tag(local[x][0], getattr(t[i], "tags", ())))
            i += 1
            continue
        if values and x in values and prev not in (".", "->", "::", "enum") and not (i + 1 < len(t) and str(t[i + 1]) in ("=", "::")):
            out.append(_tag(values[x], getattr(t[i], "tags", ())) if getattr(t[i], "tags", ()) else Tok(values[x]))
            i += 1
            continue
        out.append(t[i])
        i += 1
    return out


def fold_noise(t, funcs):
    """`& F` of a function F is F (function-to-pointer decay: base `(uint64_t)&OrbitTouch`, split `h.fn` = OrbitTouch)"""
    out, i = [], 0
    while i < len(t):
        x = str(t[i])
        cast = len(out) >= 3 and str(out[-1]) == ")" and str(out[-3]) == "(" and re.match(r"[A-Za-z_]\w*$", str(out[-2]))
        if x == "&" and i + 1 < len(t) and str(t[i + 1]) in funcs and (cast or _unary(out, len(out))) and not (i + 2 < len(t) and str(t[i + 2]) in ("(", "::", ".", "->")):
            i += 1
            continue
        out.append(t[i])
        i += 1
    return out


_INTCAST = {"int", "size_t", "unsigned", "uint32_t", "int32_t", "uint64_t", "int64_t", "DWORD", "long"}


def _lit(x):
    return _num(str(x)) if re.match(r"\d", str(x)) else None


def fold_arith(t):
    """constant glue a shared builder adds around literal arguments (CamKi M1 PatchJmp/EmitTail, #162704), both sides:
    `( int ) 15` -> `15`; `15 > 14 ? 16 : 14` -> `16`; `for ( size_t i = 14 ; i < 15 ; ++ i ) S ;` (at most 8 rounds)
    -> S once per value with i replaced (`site [ 14 ] = 0x90 ;`), zero rounds -> nothing."""
    t = list(t)
    changed = True
    while changed:
        changed = False
        out, i = [], 0
        while i < len(t):
            x = str(t[i])
            # ( T ) LIT
            if x == "(" and i + 3 < len(t) and str(t[i + 1]) in _INTCAST and str(t[i + 2]) == ")" and _lit(t[i + 3]) is not None \
                    and (i + 4 >= len(t) or str(t[i + 4]) not in ("(", "[", ".", "->")) and not (out and re.match(r"[A-Za-z_]\w*$", str(out[-1])) and str(out[-1]) not in KEYWORDS):
                out.append(t[i + 3]); i += 4; changed = True; continue
            # LIT op LIT ? LIT : LIT
            if _lit(x) is not None and i + 6 < len(t) and str(t[i + 1]) in (">", "<", ">=", "<=", "==", "!=") and _lit(t[i + 2]) is not None \
                    and str(t[i + 3]) == "?" and _lit(t[i + 4]) is not None and str(t[i + 5]) == ":" and _lit(t[i + 6]) is not None \
                    and (not out or str(out[-1]) in ("(", ",", "=", "return", ";")) and (i + 7 >= len(t) or str(t[i + 7]) in (")", ",", ";")):
                a, b = _lit(x), _lit(t[i + 2])
                c = {">": a > b, "<": a < b, ">=": a >= b, "<=": a <= b, "==": a == b, "!=": a != b}[str(t[i + 1])]
                pick = t[i + 4] if c else t[i + 6]
                tags = getattr(t[i], "tags", ()) + getattr(t[i + 2], "tags", ())
                out.append(_tag(str(pick), tags + getattr(pick, "tags", ())) if tags else pick)
                i += 7; changed = True; continue
            # for ( T v = A ; v < B ; ++ v ) STMT ;
            if x == "for" and i + 13 < len(t) and str(t[i + 1]) == "(" and str(t[i + 2]) in _INTCAST and re.match(r"[A-Za-z_]\w*$", str(t[i + 3])):
                v = str(t[i + 3]); k = _close(t, i + 1)
                head = [str(y) for y in t[i + 4:k]]
                if k == i + 13 and head[0] == "=" and head[2] == ";" and head[3] == v and head[4] == "<" and head[6] == ";" \
                        and head[7] == "++" and head[8] == v and _lit(t[i + 5]) is not None and _lit(t[i + 9]) is not None \
                        and k + 1 < len(t) and str(t[k + 1]) not in ("{", "if", "for", "while", "do", "switch"):
                    a, b = _lit(t[i + 5]), _lit(t[i + 9])
                    j = k + 1
                    while j < len(t) and str(t[j]) != ";":
                        j = _close(t, j) + 1 if str(t[j]) in ("(", "[", "{") else j + 1
                    body = t[k + 1:j + 1]
                    if 0 <= b - a <= 8:
                        tags = getattr(t[i + 5], "tags", ()) + getattr(t[i + 9], "tags", ())
                        for val in range(a, b):
                            out += [(_tag(str(val), tags) if tags else Tok(str(val))) if str(y) == v else y for y in body]
                        i = j + 1; changed = True; continue
            out.append(t[i])
            i += 1
        t = out
    return t


SELF = []  # tags of argument tokens fold_selfalias dropped (identity bindings), read right after split_body


def fold_selfalias(t):
    """identity bindings a helper adds around a struct-of-locals argument (Training NfTick, #162704): it unpacks
    `const uint64_t a = v . a , st = v . st ;` (flattened to `a = <a>`), copies an out-value in (`int gold = <gold> ;`)
    and back (`<gold> = gold ;`). A declarator / assignment whose name and bound argument token are the same name is
    the caller's own variable: it is dropped (counted aligned); a swapped argument (`a = <st>`) is not identity and stays."""
    def ident(x, y):
        return getattr(y, "tags", ()) and str(x) == str(y) and re.match(r"[A-Za-z_]\w*$", str(x)) and str(x) not in KEYWORDS
    out, i = [], 0
    while i < len(t):
        start = not out or str(out[-1]) in (";", "{", "}") or str(out[-1]).startswith("\x01")
        # `<X> = X ;`
        if start and i + 3 < len(t) and str(t[i + 1]) == "=" and str(t[i + 3]) == ";" and ident(t[i + 2], t[i]):
            SELF.extend(getattr(t[i], "tags", ())[-1:])
            i += 4
            continue
        if start:
            j = i
            while j < len(t) and (str(t[j]) in ("const", "unsigned", "::", "*", "&") or (re.match(r"[A-Za-z_]\w*$", str(t[j])) and str(t[j]) not in ("return", "if", "for", "while", "else", "do", "switch", "case")
                                                                               and not getattr(t[j], "tags", ()))):
                if j + 1 < len(t) and str(t[j + 1]) == "=":
                    break
                j += 1
            e = j
            while e < len(t) and str(t[e]) != ";":
                e = _close(t, e) + 1 if str(t[e]) in ("(", "[", "{") else e + 1
            if j > i and e < len(t) and re.match(r"[A-Za-z_]\w*$", str(t[j])):
                decls = split_top(t[j:e])
                keep = [d for d in decls if not (len(d) == 3 and str(d[1]) == "=" and ident(d[0], d[2]))]
                if len(keep) < len(decls):
                    for d in decls:
                        if d not in keep:
                            SELF.extend(getattr(d[2], "tags", ())[-1:])
                    if keep:
                        out += t[i:j]
                        for n, d in enumerate(keep):
                            out += ([Tok(",")] if n else []) + list(d)
                        out.append(t[e])
                    i = e + 1
                    continue
        out.append(t[i])
        i += 1
    return out


def fold_dead(t):
    """`if ( nullptr && ... ) stmt ;` (an optional callback the descriptor leaves null, `if (h.verify && !h.verify(b))`)
    is dead code: dropped, as the base never had it."""
    out, i = [], 0
    while i < len(t):
        if str(t[i]) == "if" and i + 3 < len(t) and str(t[i + 1]) == "(" and str(t[i + 2]) in ("nullptr", "NULL", "false", "0") and str(t[i + 3]) == "&&":
            k = _close(t, i + 1)
            j = k + 1
            if j < len(t) and str(t[j]) != "{":
                while j < len(t) and str(t[j]) != ";":
                    j = _close(t, j) + 1 if str(t[j]) in ("(", "[", "{") else j + 1
                if j + 1 < len(t) and str(t[j + 1]) != "else":
                    i = j + 1
                    continue
        out.append(t[i])
        i += 1
    return out


def descriptors(t):
    """file-scope `static STRUCT OBJ = { inits };` of a struct defined in t -> {OBJ: {field: init tokens}}, read-only
    fields only (no `. f =` / `-> f =` / `. f ++` anywhere in t)."""
    fields, i = {}, 0
    for i in range(len(t) - 2):
        if str(t[i]) == "struct" and re.match(r"[A-Za-z_]\w*$", str(t[i + 1])) and str(t[i + 2]) == "{":
            e = _close(t, i + 2)
            decls = split_top(t[i + 3:e], ";")
            names = []
            for d in decls:
                d = [str(x) for x in d]
                if d and "(" not in d[:1]:
                    nm = param_names(d)
                    names += [n for n in nm if n]
            fields[str(t[i + 1])] = names
    mut = set()
    st = [str(x) for x in t]
    for i in range(1, len(st) - 1):
        if st[i - 1] in (".", "->") and st[i + 1] in ("=", "++", "--", "+=", "-=", "|=", "&="):
            mut.add(st[i])
    res = {}
    for i in range(len(st) - 4):
        if st[i] == "static" and st[i + 1] in fields and re.match(r"[A-Za-z_]\w*$", st[i + 2]) and st[i + 3] == "=" and st[i + 4] == "{":
            e = _close(st, i + 4)
            vals = split_top(st[i + 5:e])
            names = fields[st[i + 1]]
            if len(vals) <= len(names):
                res[st[i + 2]] = {n: v for n, v in zip(names, vals) if n not in mut}
                STATE[st[i + 2]] = {n for n in names if n in mut}
    return res


def fold_fields(t, desc):
    """`OBJ . field` of a read-only descriptor field -> its initializer (`g_orbitHook . tag` -> "ORBIT"); a state field
    (written somewhere: `g_orbitHook . stub`) -> one token `stub` that remembers OBJ.field: base kept that state in its own
    global (g_orbitStub), check_alignment pairs the two one-to-one (#162704)"""
    out, i = [], 0
    while i < len(t):
        x = str(t[i])
        if x in STATE and i + 2 < len(t) and str(t[i + 1]) == "." and str(t[i + 2]) in STATE[x] and (not out or str(out[-1]) not in (".", "->", "::")):
            tags = getattr(t[i], "tags", ()) + getattr(t[i + 2], "tags", ())
            y = _tag(str(t[i + 2]), tags)
            y.state = f"{x}.{t[i + 2]}"
            out.append(y)
            i += 3
            continue
        if x in desc and i + 2 < len(t) and str(t[i + 1]) == "." and str(t[i + 2]) in desc[x] and (not out or str(out[-1]) not in (".", "->", "::")):
            tags = getattr(t[i], "tags", ()) + getattr(t[i + 2], "tags", ())
            out += [_tag(y, tags) if tags else Tok(y) for y in desc[x][str(t[i + 2])]]
            i += 3
            continue
        out.append(t[i])
        i += 1
    return out


_CONV = re.compile(r"%(?:%|[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L|I64|I32|I)?[a-zA-Z])")


def fold_format(t):
    """`F ( "fmt %s ..." , "lit" , ... )`: a string-literal argument of a %s is written into the format, so a shared
    `Log("%s bytes differ%s", tag, where)` with tag = "CAM ctor" reads like the base `Log("CAM ctor bytes differ")`."""
    out, i = [], 0
    while i < len(t):
        x = str(t[i])
        if x == "(" and i + 1 < len(t) and str(t[i + 1]).startswith('"') and "%s" in str(t[i + 1]) and i and re.match(r"[A-Za-z_]\w*$", str(t[i - 1])):
            k = _close(t, i)
            parts = split_top(t[i + 1:k])
            fmt = str(parts[0][0]) if len(parts[0]) == 1 else None
            if fmt:
                body, rest, pos, used, tags = fmt[1:-1], parts[1:], 0, set(), getattr(parts[0][0], "tags", ())
                new, last = [], 0
                for m in _CONV.finditer(body):
                    if m.group() == "%%":
                        continue
                    if m.group() == "%s" and pos < len(rest) and len(rest[pos]) == 1 and str(rest[pos][0]).startswith('"'):
                        new.append(body[last:m.start()] + str(rest[pos][0])[1:-1])
                        last = m.end()
                        used.add(pos)
                        tags += getattr(rest[pos][0], "tags", ())
                    pos += m.group().count("*") + 1
                if used:
                    lit = '"' + "".join(new) + body[last:] + '"'
                    out += [Tok("("), _tag(lit, tags) if tags else Tok(lit)]
                    for n, a in enumerate(rest):
                        if n not in used:
                            out += [Tok(",")] + list(a)
                    out.append(Tok(")"))
                    i = k + 1
                    continue
        out.append(t[i])
        i += 1
    return out


# ---------------------------------------------------------------- base alignment
def strip_statics(t):
    """drop function-local `static ... ;` declarations (tables) that hold no argument token: they are initialized once
    and do not depend on their place, and a split often moves them into the helper that uses them. Left in, a large
    moved table is the longest common block and drags the whole alignment out of place (Inflate #160714)."""
    out, i, n = [], 0, len(t)
    while i < n:
        if str(t[i]) == "static" and (not out or str(out[-1]) in (";", "{", "}")):
            j, d = i, 0
            while j < n:
                x = str(t[j])
                d += x in ("(", "[", "{")
                d -= x in (")", "]", "}")
                if x == ";" and d == 0:
                    break
                j += 1
            if not any(getattr(y, "tags", ()) for y in t[i:j + 1]):
                i = j + 1
                continue
        out.append(t[i])
        i += 1
    return out


WHY = []  # --why: (call id, base context, split context) of every unaligned argument token


def _pair_state(pairs, stv, cands):
    """descriptor state field stv (`g_orbitHook.stub`) stands where base has a removed global: pair them one-to-one"""
    for g in cands:
        if g in pairs["gone"] and pairs["map"].get(stv, g) == g and pairs["inv"].get(g, stv) == stv:
            pairs["map"][stv], pairs["inv"][g] = g, stv
            return True
    return False


def check_alignment(base_toks, rebuilt, calls, why=False, pairs=None):
    """per call [aligned, unaligned, swapped] argument-token counts.

    Argument tokens are masked to a wildcard before aligning with base, so the fixed code around them is the only
    anchor; each masked token is then compared with the base token at the same place: same text = aligned, the text
    of ANOTHER argument of that call = swapped, anything else (glue, a region of different length) = unaligned."""
    stats = {c: [0, 0, 0] for c in range(len(calls))}
    base_toks, rebuilt = strip_statics(base_toks), strip_statics(rebuilt)
    plain = ["\0" if getattr(x, "tags", ()) else str(x) for x in rebuilt]
    sm = difflib.SequenceMatcher(None, base_toks, plain, autojunk=False)
    for op, b0, b1, r0, r1 in sm.get_opcodes():
        for r in range(r0, r1):
            tags = getattr(rebuilt[r], "tags", ())
            if not tags:
                continue
            cid, k = tags[-1]  # the outermost binding that produced this token
            args = calls[cid][1]
            bt = base_toks[b0 + (r - r0)] if op == "replace" and b1 - b0 == r1 - r0 else None
            # a region of different length (`const unsigned long k =` -> out-param `k =`, `if (! lit . Build` ->
            # `return lit . Build`): the token is checked against the base text the same distance from either fixed edge
            edge = [] if bt is not None or op != "replace" else [x for x in (
                base_toks[b0 + (r - r0)] if r - r0 < b1 - b0 else None, base_toks[b1 - (r1 - r)] if r1 - r <= b1 - b0 else None) if x]
            mine = str(rebuilt[r])
            stv = getattr(rebuilt[r], "state", None)
            if bt == mine or mine in edge:
                stats[cid][0] += 1
            elif stv and pairs is not None and _pair_state(pairs, stv, [bt] if bt is not None else edge):
                stats[cid][0] += 1  # a base global the split moved into a descriptor state field, paired one-to-one
            elif bt is not None and any(bt in a for a in args):  # base has another argument of this call here
                stats[cid][2] += 1
            else:
                stats[cid][1] += 1
                if why:
                    WHY.append((cid, " ".join(base_toks[max(b0 - 4, 0):b1 + 4]), " ".join(
                        ("<" + str(y) + ">" if getattr(y, "tags", ()) else str(y)) for y in rebuilt[max(r0 - 4, 0):r1 + 4])))
    return stats


# ---------------------------------------------------------------- CLI: recheck a split commit
def git(*a, cwd=None):
    return subprocess.run(["git", *a], cwd=cwd, check=True, capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


def _read_tree(f, cwd):
    top = git("rev-parse", "--show-toplevel", cwd=cwd).strip()
    with open(f"{top}/{f}", encoding="utf-8", errors="replace") as fh:
        return fh.read()


def recheck(base, split, paths=(), cwd=None, tamper=True, verbose=True, why=False):
    rng = [base] if split == "." else [base, split]
    files = [f for f in git("diff", "--name-only", *rng, "--", *(paths or [":/mod/"]), cwd=cwd).split()
             if re.search(r"\.(c|cpp|h|hpp|inl)$", f) and "/tests/" not in f]
    over = {}  # name -> every split definition (overloads / same name in two files)
    bfun, sfun, per = {}, {}, []  # per file: same-named functions in two files (Start) are each checked
    ball, sall = [], []
    for f in files:
        try:
            bt = tokens(git("show", f"{base}:{f}", cwd=cwd))
        except subprocess.CalledProcessError:
            bt = []
        try:
            st = tokens(_read_tree(f, cwd) if split == "." else git("show", f"{split}:{f}", cwd=cwd))
        except (subprocess.CalledProcessError, OSError):
            st = []
        fb, fs = functions(bt), functions(st)
        for n, v in functions(st, every=True).items():
            over.setdefault(n, []).extend((p, b, n not in fb) for p, b in v)
        per.append((fb, fs))
        ball += bt + [";"]
        sall += st + [";"]
        for n, v in fb.items():
            bfun.setdefault(n, v)
        for n, v in fs.items():
            sfun.setdefault(n, v)
    # the split tree's unchanged files: their functions are not new, but a new helper may share a name with one of them
    # (draw::Value vs menu items.h Value): their definitions let a call pick the overload its arguments fit (#162364)
    listing = git("ls-files", "--", *(paths or [":/mod/"]), cwd=cwd) if split == "." else \
        git("ls-tree", "-r", "--name-only", split, "--", *(paths or [":/mod/"]), cwd=cwd)
    for f in sorted(set(listing.split()) - set(files)):
        if not re.search(r"\.(c|cpp|h|hpp|inl)$", f) or "/tests/" in f:
            continue
        try:
            ut = tokens(_read_tree(f, cwd) if split == "." else git("show", f"{split}:{f}", cwd=cwd))
        except (subprocess.CalledProcessError, OSError):
            continue
        for n, v in functions(ut, every=True).items():
            over.setdefault(n, []).extend((p, b, False) for p, b in v)
    # whole-tree base names too: a helper that only moved into a changed file is not new
    allbase = set(bfun)
    helpers = {n: v for n, v in sfun.items() if n not in allbase}
    # base functions the split removed (HookOrbit..HookOut -> one data-driven InstallCallHook, CamKi M1): a base caller
    # pairs with its split self by what it calls, so they are inlined into the base body the way new helpers are
    # inlined into the split body
    removed = {n: v for n, v in bfun.items() if n not in sfun}
    STATE.clear()
    barr, sarr, desc = const_arrays(ball), const_arrays(sall), descriptors(sall)
    # base globals gone from the split tree: the only base names a descriptor state field may stand for
    spairs = {"gone": {str(x) for x in ball if re.match(r"[A-Za-z_]\w*$", str(x))} - {str(x) for x in sall}, "map": {}, "inv": {}}
    bval, sval = const_values(ball), const_values(sall)
    funcs = set(bfun) | set(sfun)
    # pair each split function with its base self: the same file first (Start in two files, #162351), else the base
    # function of that name whose body is most alike (a function that moved files: probe.cpp Worker -> main.cpp, M1)
    bdefs = {}
    for fb, _ in per:
        for n, v in fb.items():
            bdefs.setdefault(n, []).append(v)

    def alike(a, b):
        sa, sb = set(map(str, a[1])), set(map(str, b[1]))
        return len(sa & sb) / max(1, len(sa | sb))

    callers = []
    for fb, fs in per:
        for n, sv in fs.items():
            bv = fb.get(n) or (max(bdefs[n], key=lambda v: alike(v, sv)) if n in bdefs else None)
            if bv is not None and sv != bv and any(h in sv[1] for h in helpers):
                callers.append((n, bv, sv))

    def base_body(bf):
        t = [str(x) for x in Binder(removed).expand(list(bf[1]))] if removed else [str(x) for x in bf[1]]
        return [str(x) for x in fold_noise(fold_format(fold_arith(fold_consts(t, barr, bval))), funcs)]

    def split_body(binder, sf, btoks):
        r = fold_arith(fold_dead(fold_consts(fold_fields(binder.expand(list(sf[1])), desc), sarr, sval)))
        SELF.clear()
        return fold_selfalias(flatten(fold_noise(fold_format(r), funcs), btoks))
    res = {"calls": 0, "aligned": 0, "unaligned": 0, "swaps": 0, "caught": 0, "weak": 0, "arity": 0, "callers": len(callers), "helpers": len(helpers)}
    for fn, bf, sf in callers:
        btoks = base_body(bf)
        b = Binder(helpers, btoks, over)
        rebuilt = split_body(b, sf, btoks)
        WHY.clear()
        selfs = list(SELF)
        st = check_alignment(btoks, rebuilt, b.calls, why=why, pairs=spairs)
        for cid, _ in selfs:
            st[cid][0] += 1  # identity bindings (fold_selfalias)
        for cid, (h, args) in enumerate(b.calls):
            ok, un, sw = st[cid]
            res["calls"] += 1
            res["aligned"] += ok
            res["unaligned"] += un
            res["swaps"] += sw > 0
            line = f"  {fn} -> {h}({len(args)} args): {ok} aligned, {un} unaligned, {sw} swapped"
            if sw:
                line += "  ** BINDING SWAP **"
            hdef = b.defs[cid]
            if not _arity_ok(hdef[0], args):
                res["arity"] += 1
                line += f"  ** ARITY: {len(param_names(hdef[0]))} parameters **"
            if tamper:
                pairs = _swap_pairs(args, hdef)
                got = 0
                for pair in pairs:
                    t = Binder(helpers, btoks, over)
                    t.swap = (cid, *pair)
                    tr = split_body(t, sf, btoks)
                    ts = check_alignment(btoks, tr, t.calls, pairs={k: dict(v) if k != "gone" else v for k, v in spairs.items()})
                    caught = ts[cid][2] > 0
                    got += caught
                    if not caught:
                        line += f"\n      tamper swap {_arg(args[pair[0]])} <-> {_arg(args[pair[1]])}: WEAK"
                res["caught"] += got
                res["weak"] += len(pairs) - got
                if pairs:
                    line += f"  | tamper swaps {got}/{len(pairs)} CAUGHT"
            seen = set()
            for c, bctx, sctx in WHY:
                if c == cid and (bctx, sctx) not in seen:
                    seen.add((bctx, sctx))
                    line += f"\n      unaligned: base [{bctx[:160]}]\n                 split [{sctx[:200]}]"
            if verbose or sw or "ARITY" in line:
                print(line)
    return res



# ---------------------------------------------------------------- statics/globals passed by value (#163686)
# A helper parameter taken BY VALUE whose call argument reads a function static or a global makes the caller load that
# storage at the call, before the moved code's own condition: clang /O2 then hoisted the loads above the moved `if` and
# the caller's code changed (ally #163592 FatTick/FastPoseRate). Pass such storage by const& (or pointer) instead; only
# register values (parameters, locals, constants) go by value.
_DECL_END = ("=", ";", "[", "{", ",", ")", ":")


def _byval_params(ptoks):
    """per parameter: True when it is taken by value (no &, *, [] and not a function pointer)"""
    if not ptoks or ptoks == ["void"]:
        return []
    out = []
    for p in split_top(ptoks, angle=True):
        p = split_top(p, "=")[0] if "=" in p else p
        out.append(not any(x in ("&", "&&", "*", "[") for x in p) and "..." not in p)
    return out


def storage_names(t):
    """non-const variables declared at namespace scope (outside every function and struct body) of a token list:
    the globals a call argument may read. const/constexpr/typedef/using/enum/function declarations are not storage."""
    names, i, n, stmt, depth = set(), 0, len(t), [], 0
    fn = functions(t)
    while i < n:
        x = t[i]
        if x in ("namespace",) or (x == "extern" and i + 1 < n and t[i + 1].startswith('"') and i + 2 < n and t[i + 2] == "{"):
            j = i
            while j < n and t[j] != "{" and t[j] != ";":
                j += 1
            i, stmt = j + 1, []
            continue
        if x == "}" and not stmt:
            i += 1
            continue
        if re.match(r"[A-Za-z_]\w*$", x) and i + 1 < n and t[i + 1] == "(" and x in fn and x not in KEYWORDS:
            k = _close(t, i + 1)  # a function definition: skip its body
            j = k + 1
            while j < n and t[j] not in ("{", ";"):
                j = _close(t, j) + 1 if t[j] in "([" else j + 1
            if j < n and t[j] == "{":
                i, stmt = _close(t, j) + 1, []
                continue
        if x == "{":  # struct/class/enum/initializer body: skip, keep the statement for the declarator after it
            i = _close(t, i) + 1
            stmt.append("{}")
            continue
        if x == ";":
            _global_decl(stmt, names)
            stmt = []
        else:
            stmt.append(x)
        i += 1
    return names


def _global_decl(stmt, names):
    if not stmt or any(k in stmt for k in ("const", "constexpr", "typedef", "using", "enum", "template", "friend", "static_assert", "#")):
        return
    if stmt[0] in ("return", "struct", "class", "union") and "{}" not in stmt and len(stmt) < 3:
        return
    for d in split_top(stmt, angle=True):
        d = split_top(d, "=")[0] if "=" in d else d
        if "(" in d:  # function declaration, or a function pointer `T (*name)(...)`
            k = d.index("(")
            if k + 2 < len(d) and d[k + 1] in ("*", "&") and re.match(r"[A-Za-z_]\w*$", d[k + 2]):
                names.add(d[k + 2])
            continue
        while d and d[-1] == "]":
            d = d[:d.index("[")] if "[" in d else d[:-1]
        ids = [x for x in d if re.match(r"[A-Za-z_]\w*$", x) and x not in KEYWORDS]
        if ids and d[-1] == ids[-1] and (len(ids) >= 2 or len(d) > 1 or names):
            names.add(ids[-1])


def _locals(ptoks, body):
    """(locals, statics) declared in a function: parameter names and declarations inside the body; `static` ones apart"""
    loc = {x for x in param_names(ptoks) if x}
    sta = set()
    n = len(body)
    for i, x in enumerate(body):
        if not re.match(r"[A-Za-z_]\w*$", x) or x in KEYWORDS or i + 1 >= n or body[i + 1] not in _DECL_END:
            continue
        if i == 0 or body[i - 1] in (".", "->", "::", "return", "case", "goto"):
            continue
        if body[i - 1] == ",":  # later declarator of `static int a = 0, b = 0;`: classify by the statement head
            j, d = i - 1, 0
            while j >= 0 and not (d == 0 and body[j] in (";", "{", "}")):
                d += body[j] in (")", "]") or (body[j] == "}" and False)
                d -= body[j] in ("(", "[")
                if d < 0:
                    break
                j -= 1
            if d < 0:
                continue  # call/initializer argument, not a declarator
            head = body[j + 1:i]
            m = next((k for k in range(1, len(head)) if re.match(r"[A-Za-z_]\w*$", head[k]) and head[k + 1:k + 2] and head[k + 1] in _DECL_END
                      and all(re.match(r"[A-Za-z_]\w*$", y) or y in ("::", "<", ">", "*", "&") for y in head[:k])), None)
            if m is not None and head[0] not in ("return", "case", "delete", "throw") and not any(y in ("(",) for y in head[:m]):
                (sta if "static" in head[:m] else loc).add(x)
            continue
        # walk back over the type: identifiers, ::, <...>, *, &, const/static/volatile/unsigned... up to a statement edge
        j, typ, static = i - 1, 0, False
        while j >= 0 and body[j] not in (";", "{", "}", "(", ","):
            y = body[j]
            if y == "static":
                static = True
            elif re.match(r"[A-Za-z_]\w*$", y) and y not in ("return", "case", "else", "do", "goto", "sizeof", "new", "delete", "throw"):
                typ += 1
            elif y not in ("::", "<", ">", ">>", "*", "&", "&&", ",") and not re.match(r"\d", y):
                typ = -99
                break
            j -= 1
        if j >= 0 and body[j] == "(" and not (j > 0 and body[j - 1] in ("for", "if", "while", "switch")):
            continue  # inside a call / cast, not a declaration
        if typ >= 1:
            (sta if static else loc).add(x)
    return loc - sta, sta


def _reads(arg, names):
    """storage names an argument READS (not &X / sizeof(X) / X.member of an address-taken struct)"""
    hits, i, n = [], 0, len(arg)
    if arg and arg[0] == "[":  # a lambda: its body reads storage when it runs, not at the call
        return hits
    while i < n:
        x = arg[i]
        if x in ("sizeof", "alignof", "decltype", "_countof", "ARRAYSIZE") and i + 1 < n and arg[i + 1] == "(":
            i = _close(arg, i + 1) + 1
            continue
        if x == "sizeof":  # sizeof X / sizeof X.f[2]: no load
            i += 1
            while i < n and (re.match(r"[A-Za-z_]\w*$", arg[i]) or arg[i] in (".", "->", "::")):
                i += 1
                if i < n and arg[i] == "[":
                    i = _close(arg, i) + 1
            continue
        if x == "&" and (i == 0 or arg[i - 1] in ("(", ",", "?", ":", "=", "&&", "||", "!")):
            j = i + 1  # address of an lvalue chain: no load
            while j < n and (re.match(r"[A-Za-z_]\w*$", arg[j]) or arg[j] in (".", "->", "::")):
                j += 1
                if j < n and arg[j] == "[":
                    j = _close(arg, j) + 1
            i = j
            continue
        if x in names and (i == 0 or arg[i - 1] not in (".", "->", "::")) and not (i + 1 < n and arg[i + 1] == "("):
            hits.append(x)
        i += 1
    return hits


def byval_statics(base, split, paths=(), cwd=None, verbose=True):
    """every call to a helper new in SPLIT (relative to BASE) whose by-value parameter receives an argument that reads
    a function static of the calling function or a global; returns the hit lines"""
    rng = [base] if split == "." else [base, split]
    files = [f for f in git("diff", "--name-only", *rng, "--", *(paths or [":/mod/"]), cwd=cwd).split()
             if re.search(r"\.(c|cpp|h|hpp|inl)$", f) and "/tests/" not in f]
    if not files:
        return []
    mods = sorted({"/".join(f.split("/")[:2]) for f in files})
    listing = git("ls-files", "--", *mods, cwd=cwd) if split == "." else git("ls-tree", "-r", "--name-only", split, "--", *mods, cwd=cwd)
    glob, sdefs, bnames = set(), {}, set()
    for f in listing.split():
        if not re.search(r"\.(c|cpp|h|hpp|inl)$", f) or "/tests/" in f:
            continue
        try:
            st = tokens(_read_tree(f, cwd) if split == "." else git("show", f"{split}:{f}", cwd=cwd))
        except (subprocess.CalledProcessError, OSError):
            continue
        glob |= storage_names(st)
        if f in files:
            for nm, v in functions(st, every=True).items():
                sdefs.setdefault(nm, []).extend(v)
    for f in files:
        try:
            bnames |= set(functions(tokens(git("show", f"{base}:{f}", cwd=cwd))))
        except subprocess.CalledProcessError:
            pass
    allbase = set(bnames)
    for f in git("ls-tree", "-r", "--name-only", base, "--", *mods, cwd=cwd).split():
        if f not in files and re.search(r"\.(c|cpp|h|hpp|inl)$", f) and "/tests/" not in f:
            try:
                allbase |= set(functions(tokens(git("show", f"{base}:{f}", cwd=cwd))))
            except subprocess.CalledProcessError:
                pass
    helpers = {nm: v for nm, v in sdefs.items() if nm not in allbase}
    hits = []
    for caller, defs in sdefs.items():
        for ptoks, body in defs:
            loc, sta = _locals(ptoks, body)
            storage = (glob - loc) | sta
            for i, x in enumerate(body):
                if x not in helpers or i + 1 >= len(body) or body[i + 1] not in ("(", "<"):
                    continue
                if i > 0 and body[i - 1] in (".", "->"):
                    continue
                k = i + 1
                if body[k] == "<":
                    while k < len(body) and body[k] != "(":
                        k += 1
                e = _close(body, k)
                args = split_top(body[k + 1:e])
                hp = next((p for p, _ in helpers[x] if _arity_ok(p, args)), helpers[x][0][0])
                byv, names = _byval_params(hp), param_names(hp)
                for a, (arg, bv) in enumerate(zip(args, byv)):
                    if not bv:
                        continue
                    r = _reads(arg, storage)
                    if r:
                        kind = ",".join(sorted({("static " if y in sta else "global ") + y for y in r}))
                        hits.append(f"  {caller} -> {x}: parameter {a + 1} '{names[a] if a < len(names) else '?'}' by value <- `{_arg(arg)}` reads {kind}")
    if verbose:
        for h in hits:
            print(h + "  ** STATIC BY VALUE **")
    return hits


def own_split(base, cwd=None, script=None):
    """the proof's own split commit: the first commit after base (on the ancestry path base..HEAD) that touched the running
    split_proof_*.py: the split commit that added it, or the merge that brought it in when base is the merge's first
    parent. None (gate the working tree) for a proof not committed yet or a base off this branch."""
    script = script or getattr(sys.modules.get("__main__"), "__file__", None)
    if not script:
        return None
    try:
        top = git("rev-parse", "--show-toplevel", cwd=cwd).strip()
        rel = os.path.relpath(os.path.realpath(script), os.path.realpath(top))
        if rel.startswith(".."):
            return None
        if subprocess.run(["git", "merge-base", "--is-ancestor", base, "HEAD"], cwd=top, capture_output=True).returncode:
            return None
        own = git("log", "--ancestry-path", "--format=%H", f"{base}..HEAD", "--", rel, cwd=top).split()
        return own[-1] if own else None
    except subprocess.CalledProcessError:
        return None


def binding_gate(base, split=".", paths=(), cwd=None):
    """recheck(base -> split) for a split proof's last step: prints one binding line, returns the failure count
    (swaps + arity). split "." = the proof's own split commit (own_split) when it has one, else the working tree: an old
    proof gates only its own split, not every later split on the branch (#162704). Every split_proof_*.py ends with it
    (docs/dev/split-proof.md)."""
    if split == ".":
        split = own_split(base, cwd) or "."
    r = recheck(base, split, list(paths), cwd=cwd, verbose=False)
    sv = byval_statics(base, split, list(paths), cwd=cwd)
    bad = r["swaps"] + r["arity"] + len(sv)
    print(f"binding: {r['calls']} helper calls, {r['aligned']} argument tokens aligned, {r['unaligned']} unverified, "
          f"{r['swaps']} swaps, {r['arity']} arity, {len(sv)} statics by value; tamper swaps {r['caught']} CAUGHT, {r['weak']} WEAK: {'OK' if not bad else 'FAILED'}"
          f" ({base[:9]}..{split[:9] if split != '.' else 'working tree'})")
    return bad


def gated_exit(rc, base, split=".", paths=(), cwd=None, reviewed=None):
    """sys.exit for a split proof: the proof's own exit value rc (sys.exit semantics: None/0/False pass) AND the
    binding gate of base -> split AND, for an MSVC-built DLL (EngineFix, BossRematch, CamKiProbe), the codegen gate:
    base and split compiled with that DLL's own build.bat flags must give the same machine code (split_codegen,
    #162956; Training has split_proof_lib.tr_codegen). The gates always run, so a failed proof still prints both lines."""
    if split == ".":
        split = own_split(base, cwd) or "."
    bad = binding_gate(base, split, paths, cwd)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import split_codegen  # noqa: E402
    mod = split_codegen.gate_mod(paths, cwd)
    if mod:
        bad += split_codegen.codegen_gate(base, split, mod, cwd, reviewed=reviewed)
    sys.exit(1 if (rc not in (None, 0, False) or bad) else 0)


def _arity_ok(ptoks, args):
    if "..." in ptoks:
        return True
    parts = split_top(ptoks, angle=True) if ptoks and ptoks != ["void"] else []
    need = sum("=" not in p for p in parts)
    return need <= len(args) <= len(parts)


def _arg(a):
    return " ".join(a)


def _swap_pairs(args, helper):
    """each neighbouring pair of arguments (in parameter order) with different text whose parameters the body uses"""
    names = param_names(helper[0])
    used = [k for k, p in enumerate(names) if p and p in helper[1] and k < len(args)]
    return [(a, b) for a, b in zip(used, used[1:]) if args[a] != args[b]]


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    why = "--why" in argv
    if "--byval" in argv:  # only the statics-by-value check (#163686)
        argv = [a for a in argv if a not in ("--why", "--byval")]
        hits = byval_statics(argv[1], argv[2], argv[3:])
        print(f"{len(hits)} helper arguments read a function static or global by value: {'OK' if not hits else 'FAILED'}")
        return 1 if hits else 0
    argv = [a for a in argv if a != "--why"]
    r = recheck(argv[1], argv[2], argv[3:], why=why)
    sv = byval_statics(argv[1], argv[2], argv[3:])
    print(f"{r['callers']} changed functions, {r['helpers']} new helpers, {r['calls']} calls: {r['aligned']} argument tokens aligned, "
          f"{r['unaligned']} unaligned, {r['swaps']} calls with a binding swap; tamper swaps {r['caught']} CAUGHT, {r['weak']} WEAK")
    bad = r["swaps"] + r["arity"] + len(sv)
    if sv:
        print(f"{len(sv)} helper arguments read a function static or global by value (pass by const& or pointer)")
    if r["arity"]:
        print(f"{r['arity']} calls pass a different number of arguments than the helper takes")
    print("BINDING OK" if not bad else f"BINDING FAILED ({bad} calls)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

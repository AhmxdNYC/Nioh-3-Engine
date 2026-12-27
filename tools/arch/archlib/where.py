"""where.py - which place in the game a hook installer is given, read from the source.

cscan.Resolver.address() knows a written address, a constant and a parameter. This follows the rest: a member of an object or of a
table row, an array filled in the function, a variable set elsewhere, a value a helper returns or writes through a pointer, the name
of a row in a generated table (a hook site, a script function: the table holds the address), and a byte pattern the code searches for.

A place is one of
  (LIT, address)            the address in the known game version
  (SIG, "pattern", offset)  the one place that holds these bytes; engine.py turns it into an address when a generated table has the
                            pattern, and else compares it with the other modules' patterns
  (PARAM, function, index, start, field)   the caller decides
  (UNRES, expression)       only the running game knows: the code works the place out from other code it reads
"""
import re

from .cscan import LIT, PARAM, PAT, UNRES, split_top, strip_expr, ternary, uniq

SIG = "sig"
DECL_RX = re.compile(r"(?:[\w>]\s*[*&]+\s*|\w\s+)(?:const\s+|volatile\s+)*$")
PATTERN_RX = re.compile(r"(?:[0-9A-Fa-f]{2}|\?\??)(?: (?:[0-9A-Fa-f]{2}|\?\??)){4,}")
KNOWN = (LIT, SIG)
MAX = 9
ADDRESS_RX = re.compile(r"\b(?:uintptr_t|uint64_t|DWORD_PTR|(?:uint8_t|BYTE|void)(?:\s+const)?\s*\*)")  # a parameter that takes a place already found


def pattern(text):
    """a byte pattern in one spelling, or None"""
    t = " ".join(text.split())
    return " ".join("??" if x[0] == "?" else x.upper() for x in t.split()) if PATTERN_RX.fullmatch(t) else None


def rhs(code, i):
    """the expression that starts at i: up to a comma, a semicolon or the bracket that closes around it"""
    depth, j = 0, i
    end = min(len(code), i + 4000)
    while j < end:
        c = code[j]
        if c == '"':
            j += 1
            while j < end and code[j] != '"':
                j += 2 if code[j] == "\\" else 1
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            if not depth:
                break
            depth -= 1
        elif c in ",;" and not depth:
            break
        j += 1
    return code[i:j].strip()


def shift(vals, n):
    return [(LIT, v[1] + n) if v[0] == LIT else (SIG, v[1], None if v[2] is None else v[2] + n) if v[0] == SIG else v for v in vals]


class Where:
    def __init__(self, res):
        self.res, self.env = res, res.env
        self.sites = {}
        self.busy, self.memo, self.cuts = set(), {}, 0
        self.bound = {}  # a loop variable while one row of what the loop fills is asked for

    # ---- the generated tables: a row's name, native name and pattern -> its address
    @staticmethod
    def table_rows(u):
        """[(name, native, address, pattern, offset)] of the tables of this file whose rows have an address and a pattern"""
        got = u.memo.get("rows")
        if got is None:
            got = u.memo["rows"] = []
            if "rva" in u.idents and "pattern" in u.idents:
                for fields, many, body, _ in (t for ts in u.tables.values() for t in ts):
                    names = u.layout(fields)
                    if not many or "rva" not in names or "pattern" not in names:
                        continue
                    col = {n: names.index(n) for n in ("rva", "pattern", "name", "native", "offset", "kind") if n in names}
                    for r in split_top(body):
                        c = split_top(r.strip()[1:-1]) if r.strip().startswith("{") else []
                        if len(c) < len(names) - 1 or not re.fullmatch(r"0x[0-9A-Fa-f]+u?", c[col["rva"]]):
                            continue
                        text = lambda n: "".join(re.findall(r'"([^"]*)"', c[col[n]])) if n in col and col[n] < len(c) else ""
                        code = "Global" not in c[col["kind"]] if "kind" in col else True
                        try:
                            off = int(c[col["offset"]], 0) if "offset" in col else 0
                        except ValueError:
                            off = 0
                        got.append((text("name"), text("native"), int(c[col["rva"]].rstrip("u"), 16), pattern(text("pattern")) if code else None, off))
        return got

    def text(self, s, unit, mates):
        """a string that stands for a place: a byte pattern, or the name of a table row"""
        if not s:
            return []
        p = pattern(s)
        if p:
            return [(SIG, p, 0)]
        for u in (unit, *mates, *self.env.shared):
            for name, native, rva, _, _ in self.table_rows(u):
                if s == name or (native and s == native):
                    return [(LIT, rva)]
        if "::" in s and s in self.env.natives:
            return [(LIT, self.env.natives[s])]
        return [(UNRES, f'"{s}"')]

    # ---- expressions
    def at(self, e, unit, pos, mates=(), depth=0, field=""):
        e = strip_expr(e)
        while e[:1] in "&*" and e:
            e = strip_expr(e[1:])
        if not e or depth > MAX or re.fullmatch(r"nullptr|NULL|0|\d+|0x0*", e):
            self.cuts += depth > MAX
            return [] if depth <= MAX else [(UNRES, e)]
        k = (id(unit), pos, e, field)
        if k in self.busy:
            self.cuts += 1
            return []
        m = (*k, id(mates), tuple(self.bound.items()))
        if m in self.memo:
            return self.memo[m]
        self.busy.add(k)
        cuts = self.cuts
        try:
            got = self.eval(e, unit, pos, mates, depth, field)
        finally:
            self.busy.discard(k)
        if cuts == self.cuts:  # nothing was cut short on the way: the same answer wherever it is asked from
            self.memo[m] = got
        return got

    def eval(self, e, unit, pos, mates, depth, field):
        arms = ternary(e)
        if arms:
            return self.best([self.at(a, unit, pos, mates, depth + 1, field) for a in arms], e, every=True)
        if e.startswith("{"):
            return self.best([self.item(x, unit, pos, mates, depth + 1, field) for x in split_top(e[1:-1])], e, every=True)
        parts, sign = [], 1
        for x in split_top(e, "+"):
            for i, y in enumerate(split_top(x, "-") if ">" not in x else [x]):
                if y:
                    parts.append((y, -1 if i else 1))
        if len(parts) > 1 and not field:
            n, rest = 0, []
            for x, sign in parts:
                v = self.num(x, unit, mates, pos)
                if v is not None and v < 0x10000:
                    n += sign * v
                elif sign > 0:
                    rest.append(x)
            rest = [x for x in rest if not self.is_base(x, unit, pos, mates)] or rest
            got = [g for g in (self.at(x, unit, pos, mates, depth + 1) for x in rest) if g]
            return shift(self.best(got, e), n)
        lits = re.fullmatch(r'(?:\s*L?"(?:\\.|[^"\\\n])*")+', e)
        if lits:
            return self.text("".join(re.findall(r'"((?:\\.|[^"\\\n])*)"', e)), unit, mates)
        v = self.num(e, unit, mates, pos)
        if v is not None and not field:
            return [(LIT, v)] if v >= 0x10000 else []
        m = re.fullmatch(r"(?:\w+::)*(\w+)", e)
        if m:
            return self.name(m.group(1), e, unit, pos, mates, depth, field)
        m = re.fullmatch(r"(?:\w+::)*(\w+)\s*(?:<[\w:*& ,]*>)?\s*\((.*)\)", e, re.S)
        if m:
            return self.call(m.group(1), split_top(m.group(2)), e, unit, pos, mates, depth, field)
        m = re.fullmatch(r"(.*?)(?:\.|->)(\w+)\s*(?:\[[^\]]*\])?", e, re.S)
        if m and not field and re.match(r"[\w(*&]", m.group(1)):
            return self.member(m.group(1), m.group(2), e, unit, pos, mates, depth)
        m = re.fullmatch(r"(?:\w+::)*(\w+)\s*\[(.*)\]", e, re.S)
        if m:
            return self.name(m.group(1), e, unit, pos, mates, depth, field, m.group(2))
        return [(UNRES, e)]

    @staticmethod
    def best(got, e, every=False):
        """of several values: the known places, else what the caller decides, else unknown. every: each arm counts, so one unknown arm
        stays visible"""
        flat = uniq(v for g in got for v in g)
        known = [v for v in flat if v[0] in KNOWN]
        params = [v for v in flat if v[0] == PARAM]
        lost = [v for v in flat if v[0] == UNRES]
        if every:
            return known + params + lost
        return known or params or lost or ([(UNRES, e)] if got else [])

    def num(self, e, unit, mates, pos=0):
        e = self.bound.get(e.strip(), e.strip())
        m = re.fullmatch(r"(0x[0-9A-Fa-f]+|\d+)[uUlL]*", e)
        if m:
            return int(m.group(1), 0)
        m = re.fullmatch(r"(?:\w+::)*(\w+)", e)
        if not m or any(m.group(1) in f.params or self.local(m.group(1), unit, f, pos) for f in unit.frames(pos)):
            return None
        for u in (unit, *mates, *self.env.shared):
            if m.group(1) in u.idents and m.group(1) in u.ints:
                return u.ints[m.group(1)]
        return None

    def is_base(self, x, unit, pos, mates):
        """the start of the game's image: only ever set from GetModuleHandle, or the .base of the image record"""
        x = strip_expr(x)
        if re.search(r"(?:\.|->)base$", x):
            return True
        if not re.fullmatch(r"\w+", x):
            return False
        for f in unit.frames(pos):
            if x in f.params:
                return False
            if self.local(x, unit, f, pos):
                return any("GetModuleHandle" in r for r, p in self.sets(unit, x) if f.start < p < pos)
        k = ("base", x, id(mates[0]) if mates else 0)
        if k not in unit.memo:
            near = [r for u in (unit, *mates, *(self.env.shared if mates else self.env.every)) if x in u.idents for r, p in self.sets(u, x)
                    if not any(self.local(x, u, f, p + len(x) + 1) or x in f.params for f in u.frames(p))]
            unit.memo[k] = any("GetModuleHandle" in r or re.search(r"(?:\.|->)base$", r) for r in near)
        return unit.memo[k]

    @staticmethod
    def local(n, unit, f, pos):
        """is n declared inside this function before pos?"""
        k = ("local", n, f.start)
        if k not in unit.memo:
            text, unit.memo[k] = unit.code[f.start:f.end], None
            for m in re.finditer(r"\b" + n + r"\s*[=;:\[{,()]", text) if n in unit.idents else ():
                if DECL_RX.search(text, max(0, m.start() - 60), m.start()) and not text[max(0, m.start() - 12):m.start()].rstrip().endswith(("return", "else", "case")):
                    unit.memo[k] = f.start + m.end()
                    break
        return unit.memo[k] is not None and unit.memo[k] <= pos

    @staticmethod
    def sets(u, n):
        """[(expression, position)] of every `n = expression` in this file"""
        k = ("set", n)
        if k not in u.memo:
            u.memo[k] = [(rhs(u.code, m.end()), m.start()) for m in re.finditer(r"(?<![\w.>])" + n + r"[ \t]*(?:\[[^\]]*\][ \t]*)?=(?!=)\s*", u.code)] if n in u.idents else []
        return u.memo[k]

    # ---- a name
    def name(self, n, e, unit, pos, mates, depth, field="", index=None):
        d = depth + 1
        if index is not None and field and self.is_sites(n, unit, mates):  # kDefs[i].name: i says which row
            return self.at(index, unit, pos, mates, d)
        for f in unit.scopes(pos):
            for src in self.res.loops(n, unit, pos, f, False):
                got = self.rows(src, unit, pos, mates, d, field)
                if got:
                    return got
            t = unit.table(n, pos)
            if t and t[3] > f.start:
                got = self.rows(n, unit, pos, mates, d, field, index)
                if got:
                    return got
            if field:
                got = self.field_sets(n, field, unit, f.start, pos, mates, d)
                if got:
                    return got
                got = self.beside(n, unit, f.start, pos, mates, d, index)
                if got:
                    return got
            for r, p in reversed([x for x in self.sets(unit, n) if f.start < x[1] < pos]):
                if field and not re.match(r"[&*]?\s*[A-Za-z_(]", r):
                    continue
                got = self.at(r, unit, p, mates, d, field)
                if got and not all(v[0] == UNRES for v in got):
                    return got
            got = self.filled(n, unit, pos, mates, d, f, field, index)
            if got and not all(v[0] == UNRES for v in got):
                return got
            if n in f.params:
                return [(PARAM, "" if f.lam else f.name, f.params.index(n), f.start, field)]
        got = self.rows(n, unit, pos, mates, d, field, index)
        if got and not all(v[0] == UNRES for v in got):
            return got
        if not field:
            s = self.res.const(n, unit, mates)
            if s is not None:
                return self.text(s, unit, mates)
        else:
            got = self.field_sets(None, field, unit, 0, len(unit.code), mates, d)
            if got:
                return uniq(got)
        if not field and not any(self.local(n, unit, f, pos) for f in unit.frames(pos)):  # a variable of the file, set in another function
            got = [v for u in self.env.near(unit, mates) for r, p in self.sets(u, n) for v in self.at(r, u, p, mates, d) if v[0] != UNRES]
            if got:
                return uniq(got)
        return [(UNRES, e)]

    def is_sites(self, n, unit, mates):
        for u in (unit, *mates, *self.env.shared):
            t = u.table(n)
            if t:
                names = u.layout(t[0])
                return "rva" in names and "pattern" in names
        return False

    def field_sets(self, n, field, unit, lo, hi, mates, depth):
        """obj.field = expression, between lo and hi; n None = of any object"""
        if field not in unit.idents:
            return []
        rx = r"(?<![\w.>])" + (n or r"\w+") + r"(?:\[[^\]]*\])?(?:\.|->)" + field + r"[ \t]*(?:\[[^\]]*\][ \t]*)?=(?!=)\s*"
        got = []
        for m in re.finditer(rx, unit.code[lo:hi]):
            got += [v for v in self.at(rhs(unit.code, lo + m.end()), unit, lo + m.start(), mates, depth) if v[0] != UNRES]
        return uniq(got)

    def beside(self, n, unit, lo, hi, mates, depth, index):
        """obj[i].pattern = kPatterns[i]: the record is filled at run time from the byte pattern written into it"""
        got = []
        for m in re.finditer(r"(?<![\w.>])" + n + r"(?:\[\s*(\w+)\s*\])?(?:\.|->)\w+[ \t]*=(?!=)\s*", unit.code[lo:hi]):
            got += [v for v in self.bind(m.group(1), index, unit, mates, lambda: self.at(rhs(unit.code, lo + m.end()), unit, lo + m.start(), mates, depth)) if v[0] == SIG]
        return uniq(got)

    def bind(self, var, index, unit, mates, look):
        """look() with the loop variable var standing for the row that is asked for"""
        row = self.num(index, unit, mates) if index and var and not var.isdigit() else None
        old = self.bound, self.busy
        if row is not None:  # Find(kSites[i].pat, &at[i]) in a loop, and at[3] is asked for
            self.bound, self.busy = {**self.bound, var: str(row)}, set()
        try:
            return look()
        finally:
            self.bound, self.busy = old

    def rows(self, src, unit, pos, mates, depth, field="", index=None):
        """the places a table (or a braced list) holds: every row, or the one a written index picks"""
        src = src.strip()
        if src.startswith("{"):
            return self.best([self.item(x, unit, pos, mates, depth, field) for x in split_top(src[1:-1])], src, every=True)
        m = re.fullmatch(r"(?:\w+::)*(\w+)", src)
        if not m:
            return self.at(src, unit, pos, mates, depth, field)
        for u in (unit, *mates, *self.env.shared):
            t = u.table(m.group(1), pos if u is unit else None)
            if not t:
                continue
            kind, many, body, start = t
            rows = [r for r in split_top(body) if r]
            i = self.num(index, unit, mates) if index else None
            if many and i is not None and i < len(rows):
                rows = [rows[i]]
            names = self.env.layout(kind, u, mates)
            k = names.index(field) if field in names else -1
            got = []
            for r in rows if many else [body]:
                c = split_top(r[1:-1]) if r.startswith("{") else [r]
                if not many:
                    c = rows
                if field and (k >= 0 or not names):
                    got += self.at(c[k], u, start, mates, depth) if 0 <= k < len(c) else []
                if (field and not got) or (not field and r.startswith("{")):  # found at run time: by the pattern or the script name in its row
                    got += [v for x in c for v in self.cell(x, u, mates)]
                elif not field:
                    got += self.item(r, u, start, mates, depth, "")
            if not got:
                got = [v for x in self.env.macro_strings(body, u, mates) for v in self.text(x, u, mates) if v[0] in KNOWN]
            return uniq(got)
        frames = unit.frames(pos)
        if frames and re.search(r"\b" + m.group(1) + r"\b", unit.code[frames[0].start:pos]) and index is None and depth < MAX - 1 and src not in frames[0].params:
            for r, p in reversed([x for x in self.sets(unit, m.group(1)) if frames[0].start < x[1] < pos]):
                return self.at(r, unit, p, mates, depth, field)
        return []

    def item(self, x, unit, pos, mates, depth, field):
        """one item of a braced list; LIST(ROW) stands for the strings its macros write out"""
        if re.fullmatch(r"[A-Z]\w+\s*\(.*\)", x, re.S):
            got = [v for t in self.env.macro_strings(x, unit, mates) for v in self.text(t, unit, mates) if v[0] in KNOWN]
            if got:
                return got
        return self.at(x, unit, pos, mates, depth, field)

    def cell(self, x, unit, mates):
        s = re.fullmatch(r'(?:\s*L?"(?:\\.|[^"\\\n])*")+\s*', x)
        t = "".join(re.findall(r'"((?:\\.|[^"\\\n])*)"', x)) if s else self.res.const(x.strip(), unit, mates) if re.fullmatch(r"\w+", x.strip()) else None
        return [v for v in self.text(t, unit, mates) if v[0] in KNOWN] if t else []

    def member(self, obj, field, e, unit, pos, mates, depth):
        obj = strip_expr(obj)
        got = self.at(obj, unit, pos, mates, depth + 1, field)
        if got and got[0][0] == UNRES:
            return [(UNRES, e)]
        return got or [(UNRES, e)]

    # ---- a helper
    def back(self, vals, fn, args, unit, pos, mates, depth):
        """values found inside helper fn, its parameters replaced by what this call passes"""
        out = []
        for v in vals:
            if v[0] == PARAM and v[1] == fn:
                if v[2] < len(args):
                    out += self.at(args[v[2]], unit, pos, mates, depth + 1, v[4])
            elif v[0] in KNOWN:
                out.append(v)
        return uniq(out)

    @staticmethod
    def types(u, f):
        """the parameters of a helper as declared"""
        k = ("types", f.start)
        if k not in u.memo:
            u.memo[k] = split_top(u.code[f.head + 1:u.bare.rfind(")", f.head, f.start)])
        return u.memo[k]

    def takes_place(self, u, f, i):
        """is parameter i of this helper an address in the running game?"""
        t = self.types(u, f)
        return i < len(t) and bool(ADDRESS_RX.search(t[i])) and "**" not in t[i]

    def writes(self, u, f, i):
        """can this helper store something through its parameter i?"""
        t = self.types(u, f)
        return i < len(t) and bool(re.search(r"[*&\[]", t[i])) and not re.search(r"\bconst\s+\w+\s*[*&]\s*(?:const\s+)?\w+\s*$", t[i])

    def call(self, fn, args, e, unit, pos, mates, depth, field=""):
        u, f = self.env.functions(fn, unit, mates)
        # an argument that is a place already found is where the helper starts to look, not what it returns
        got = [[] if f and (self.takes_place(u, f, i) or re.search(r"\b(?:vector|void|bool)\b[^;{}*]*$", u.code[max(0, f.head - 80):f.head])) else self.at(a, unit, pos, mates, depth + 1) for i, a in enumerate(args)]
        known = uniq(v for g in got for v in g if v[0] in KNOWN)
        if known and not field:  # Grva(0x1234), Site("name"), Scan("48 8B ..")
            return known
        params = uniq(v for g in got for v in g if v[0] == PARAM)
        if params and not field:
            return params
        if f and f.end - f.start < 6000 and depth < MAX - 2:
            vals = []
            for m in re.finditer(r"\breturn\s+([^;]+);", u.code[f.start:f.end]):
                vals += [v for v in self.at(m.group(1), u, f.start + m.start(), mates, depth + 2, field) if v[0] != UNRES]
            vals = self.back(vals, fn, args, unit, pos, mates, depth)
            if vals:
                return vals
        return [(UNRES, e)]

    def filled(self, n, unit, pos, mates, depth, f, field, index=None):
        """a helper called before pos that writes into n: what it stores there, else the pattern it was told to look for"""
        for i, fn in reversed([(f.start + m.end(), m.group(1)) for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", unit.bare[f.start:pos])]):
            end = unit.bare.find(";", i)
            if n not in unit.bare[i:end if end > 0 else pos]:
                continue
            u, g = self.env.functions(fn, unit, mates)
            if not g:
                continue
            args = unit.tl.args_of(unit.code, i - 1)
            k = next((j for j, a in enumerate(args) if re.fullmatch(r"(?:\([^()]*\)\s*)?&?\s*" + n + r"\s*(?:\[[^\]]*\]\s*)?", a.strip())), -1)
            if k < 0 or k >= len(g.params) or not self.writes(u, g, k):
                continue
            got = []
            if g.params[k] and depth < MAX - 2:
                p = g.params[k]
                rx = (r"(?<![\w.>])" + p + r"(?:->|\.)" + field + r"[ \t]*(?:\[[^\]]*\][ \t]*)?=(?!=)\s*") if field else \
                    r"(?:\*\s*" + p + r"|(?<![\w.>])" + p + r"\s*\[[^\]]*\])\s*=(?!=)\s*"
                for w in re.finditer(rx, u.code[g.start:g.end]):
                    at = g.start + w.end()
                    got += [v for v in self.at(rhs(u.code, at), u, at - 1, mates, depth + 2) if v[0] != UNRES]
                got = self.back(got, fn, args, unit, i, mates, depth)
            if not got and not field:
                loop = re.search(r"\[\s*(\w+)\s*\]\s*$", args[k])
                got = self.bind(loop and loop.group(1), index, unit, mates, lambda: [
                    v for j, a in enumerate(args) if j != k and not self.takes_place(u, g, j)
                    for v in self.at(a, unit, i, mates, depth + 1) if v[0] == SIG])
            if got:
                return uniq(got)  # the last one before the use counts
        return []

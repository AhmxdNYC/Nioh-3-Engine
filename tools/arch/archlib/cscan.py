"""cscan.py - reads one C / C++ source text far enough to say which string (or game address) a call passes.

Not a compiler: no preprocessor, no types. It knows literals, #defines, string constants and arrays, parameters (a function that
hands its parameter on is a wrapper, and its callers are looked at instead), range-for loops and key buffers filled by snprintf or a
key-building helper. Anything else comes back as unresolved, with the expression as written, and the engine lists it as such.
"""
import re
from functools import cached_property

CTL = {"if", "for", "while", "switch", "catch", "return", "sizeof", "do", "else", "__try", "__except", "defined", "alignas", "decltype"}
ARRAY_RX = re.compile(r"\b(\w+)[ \t]*\[[^\]\n;]*\][ \t]*(?:\[[^\]\n;]*\][ \t]*)?=\s*\{")
MACRO_ARRAY_RX = re.compile(r"\b(\w+)[ \t]*\[[^\]\n;]*\][ \t]*=[ \t]*(\w+)[ \t]*;")
NUM_RX = re.compile(r"\b(?:const(?:expr)?\b[^;={}()\n]*?\b(\w+)[ \t]*=[ \t]*(0x[0-9A-Fa-f]+)|define[ \t]+(\w+)[ \t]+\(?(0x[0-9A-Fa-f]+))")
SPEC_RX = re.compile(r"%[-+ #0]*[\d*]*(?:\.[\d*]+)?(?:hh|h|ll|l|I64|z|j|t)?([a-zA-Z])")
PRINTF = {"snprintf": 2, "_snprintf": 2, "sprintf_s": 2, "sprintf": 1, "swprintf": 2, "swprintf_s": 2, "_snprintf_s": 3,
          "_snwprintf_s": 3, "N3P_Snprintf": 2}
COPIES = ("wcscpy", "wcscpy_s", "lstrcpyW", "lstrcpyA", "strcpy", "strcpy_s")
CATS = ("wcscat", "wcscat_s", "lstrcatW", "lstrcatA", "strcat", "strcat_s")
FILE_RX = re.compile(r'L?"([^"\n]*?(Nioh3[A-Za-z0-9]+)[\w\-]*\.(?:ini|log|tsv|txt|jsonl|json|csv|bin|dat))"')
STRINGS = re.compile(r'L?"((?:\\.|[^"\\\n])*)"')
CAST_RX = re.compile(r"^\(\s*(?:const\s+)?(?:unsigned\s+)?\w+(?:\s+const)?\s*\**\s*\)\s*(?=[\w(\"&*])")


class Frame:
    """one enclosing function (or lambda) of a position"""
    __slots__ = ("name", "params", "start", "end", "lam", "head")

    def __init__(self, name, params, start, end, lam, head):
        self.name, self.params, self.start, self.end, self.lam, self.head = name, params, start, end, lam, head


def param_names(s):
    out = []
    for p in split_top(s):
        p = p.split("=")[0].strip()
        m = re.search(r"\(\s*[*&]+\s*(\w+)\s*\)\s*\(", p) or re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", p)
        out.append(m.group(1) if m else "")
    return out


def split_top(s, sep=","):
    out, depth, cur, i = [], 0, [], 0
    while i < len(s):
        c = s[i]
        if c == '"':
            m = STRINGS.match(s, i)
            if m:
                cur.append(m.group(0))
                i = m.end()
                continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        if c == sep and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    if "".join(cur).strip() or out:
        out.append("".join(cur).strip())
    return out


# what stands before the brace of an initialiser: Type name[] = {   Type name{   } name[] = {
TABLE_RX = re.compile(r"(?:((?:\b\w+::)*\b\w+)(?:\s*<[^<>;{}]*>)?(?:\s*[*&]+\s*|\s+)(?:const\s+)?)?\b(?!struct\b|class\b|enum\b|union\b)(\w+)[ \t]*((?:\[[^\]\n;]*\][ \t]*)*)(=\s*)?\{$")
NO_TYPE = {"struct", "class", "union", "enum", "namespace", "else", "return", "do", "public", "private", "case", "goto", "new"}
INT_RX = re.compile(r"\b(?:const(?:expr)?\b[^;={}()\n]*?\b(\w+)[ \t]*=[ \t]*(0x[0-9A-Fa-f]+|\d+)[uUlL]*[ \t]*[;,]|define[ \t]+(\w+)[ \t]+\(?(0x[0-9A-Fa-f]+|\d+)[uUlL]*\)?[ \t]*$)", re.M)
DLL_RX = re.compile(r"(?:\w+(?:\\\\|/))*Nioh3\w+(?:\.(?:dll|asi))?", re.I)
COMPARE_RX = re.compile(r"_?(?:str|wcs|mem|lstr)\w*cmp\w*|f?w?printf|\w*[Ll]og\w*|CreateWindow\w*|FindWindow\w*|Create(?:Mutex|Event)\w*")


class Unit:
    """one file's text and what was read out of it. Cached per text, so an unchanged file is never read twice."""

    def __init__(self, text, tl):
        self.text, self.tl, self._users = text, tl, {}
        self.memo = {}  # what where.py read out of this text

    @cached_property
    def code(self):  # comments blanked
        return self.tl.views(self.text)[0]

    @cached_property
    def bare(self):  # strings blanked too (their quotes as well), same length
        return self.tl.views(self.text)[1]

    @cached_property
    def idents(self):
        return frozenset(re.findall(r"[A-Za-z_]\w*", self.text))

    @cached_property
    def lines(self):
        out, i = [0], self.text.find("\n")
        while i >= 0:
            out.append(i + 1)
            i = self.text.find("\n", i + 1)
        return out

    def line(self, pos):
        import bisect
        return bisect.bisect_right(self.lines, pos)

    @cached_property
    def defines(self):
        return dict(self.tl.defines_of(self.text)) if "define" in self.idents else {}

    @cached_property
    def consts(self):
        return self.tl.constants(self.text, {}) if ("const" in self.idents or "constexpr" in self.idents) else {}

    @cached_property
    def nums(self):
        if "0x" not in self.text:
            return {}
        return {a or c: int(b or d, 16) for a, b, c, d in NUM_RX.findall(self.text)}

    @cached_property
    def arrays(self):
        """array name -> the text of its initialiser"""
        if "{" not in self.text:
            return {}
        out = {}
        for m in ARRAY_RX.finditer(self.code):
            i, depth = m.end(), 1
            end = min(len(self.code), i + 20000)
            while i < end and depth:
                depth += {"{": 1, "}": -1}.get(self.code[i], 0)
                i += 1
            if not depth:
                out.setdefault(m.group(1), self.code[m.end():i - 1])
        return out

    @cached_property
    def tables(self):
        """name -> [(its struct type or the struct's body, is it an array, the text of its initialiser, where that starts)] of every
        braced initialiser"""
        out, close = {}, {c: o for o, c in self._pairs}
        for o, c in self._pairs:
            lo = max(0, o - 200)
            m = TABLE_RX.search(self.bare, lo, o + 1)
            if not m or m.group(2) in CTL or not (m.group(4) or self.bare[o - 1] not in ") \t\n"):
                continue
            pre = self.bare[lo:m.start()].rstrip()
            if not m.group(1) and pre.endswith("}"):  # struct {..} name[] = {
                e = lo + len(pre) - 1
                i = close.get(e)
                if i is None or not re.search(r"\bstruct\s*(?:\w+\s*)?$", self.bare[max(0, i - 60):i]):
                    continue
                kind = self.code[i + 1:e]
            elif m.group(1) and m.group(1) not in NO_TYPE:
                kind = m.group(1).split("::")[-1]
            else:
                continue
            out.setdefault(m.group(2), []).append((kind, bool(m.group(3)), self.code[o + 1:c], o + 1))
        return out

    def table(self, name, pos=None):
        """the initialiser name means at pos: the last one before it in the same function, else the one of the file"""
        if name not in self.idents or name not in self.tables:
            return None
        found = None
        for t in self.tables[name]:
            fr = self.frames(t[3])
            if not fr:
                found = found or t
            elif pos is not None and t[3] < pos and fr[-1].start < pos < fr[-1].end:
                found = t
        return found

    @cached_property
    def structs(self):
        """name -> the text between the braces of `struct name {..}` or `typedef struct {..} name;`"""
        out = {}
        for o, c in self._pairs if "struct" in self.idents or "class" in self.idents else ():
            m = re.search(r"\b(?:struct|class)\b([^{};()]*(?:\([^()]*\)[^{};()]*)?)$", self.bare[max(0, o - 200):o])
            if m:
                n = re.search(r"\w+", re.sub(r"^\s*alignas\s*\([^)]*\)", "", m.group(1)))
                t = re.match(r"\s*(\w+)\s*;", self.bare[c + 1:c + 80])
                for x in (n and n.group(0), t and t.group(1)):
                    if x:
                        out.setdefault(x, self.code[o + 1:c])
        return out

    def layout(self, kind):
        """the member names of a struct, in order: of its body as text, or of a type of this file"""
        body = kind if ";" in kind else self.structs.get(kind) if kind in self.idents else None
        if not body:
            return []
        while True:  # a struct inside, a member function: one member, by the name after the brace
            t = re.sub(r"\([^()]*\)\s*(?:const\s*)?\{[^{}]*\}", "();", body)
            t = re.sub(r"\{[^{}]*\}", " ", t)
            if t == body:
                break
            body = t
        names = []
        for d in body.split(";"):
            d = re.sub(r"^\s*(?:public|private|protected)\s*:", "", d)
            fp = re.search(r"\(\s*[*&]+\s*(?:volatile\s+)?(\w+)[^()]*\)\s*\(", d)
            if fp:
                names.append(fp.group(1))
            elif not re.search(r"\(|\bstatic\b|\busing\b|\btypedef\b", d.split("=")[0]):
                for i, x in enumerate(split_top(d)):
                    n = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", x.split("=")[0])
                    if n and (i or re.search(r"\w[\s*&>]+" + n.group(1), x)):
                        names.append(n.group(1))
        return names

    @cached_property
    def ints(self):
        """name -> value of every whole-number constant and #define"""
        out = {}
        for a, b, c, d in INT_RX.findall(self.code):
            out.setdefault(a or c, int(b or d, 0))
        for m in re.finditer(r"\benum\b[^;{}()]*\{([^{}]*)\}", self.code) if "enum" in self.idents else ():
            n = 0
            for x in split_top(m.group(1)):
                k, _, v = (y.strip() for y in x.partition("="))
                if v:
                    n = int(v, 0) if re.fullmatch(r"0x[0-9A-Fa-f]+|\d+", v) else out.get(v)
                if n is None:
                    break  # counted from something this does not work out
                if re.fullmatch(r"\w+", k):
                    out.setdefault(k, n)
                n += 1
        return out

    @cached_property
    def macros(self):
        """name -> (parameters, position of the body, its end) of every #define with parameters or with strings in it"""
        out = {}
        for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(\(([^()]*)\))?((?:[^\n]*\\\r?\n)*[^\n]*)", self.code, re.M) if "define" in self.idents else ():
            if m.group(2) or '"' in m.group(4):
                out.setdefault(m.group(1), ([x.strip() for x in (m.group(3) or "").split(",")] if m.group(2) else [], m.start(4), m.end(4)))
        return out

    @cached_property
    def _pairs(self):
        st, out = [], []
        for m in re.finditer(r"[{}]", self.bare):
            if m.group(0) == "{":
                st.append(m.start())
            elif st:
                out.append((st.pop(), m.start()))
        return sorted(out)

    def _head(self, brace):
        """(name, params text, lambda?, start of the head) of the function whose body opens at brace, or None"""
        b = self.bare
        i = brace - 1
        lo = max(0, brace - 3000)
        while i > lo:
            while i > lo and b[i].isspace():
                i -= 1
            if b[i] == ")":
                break
            j = i
            while j > lo and (b[j].isalnum() or b[j] in "_:<>*&-"):
                j -= 1
            word = b[j + 1:i + 1]
            if j == i or not (word in ("const", "noexcept", "override", "final", "mutable") or "->" in b[max(lo, j - 40):i + 1]):
                return None
            i = j
        if i <= lo:
            return None
        depth, k = 0, i
        while k > lo:
            depth += {")": 1, "(": -1}.get(b[k], 0)
            if depth == 0:
                break
            k -= 1
        if depth:
            return None
        pre = b[max(0, k - 200):k].rstrip()
        params = self.code[k + 1:i]
        if pre.endswith("]"):
            return "", params, True, k
        m = re.search(r"([~\w]+)$", pre)
        if not m or m.group(1) in CTL:
            return None
        return m.group(1), params, False, k

    @cached_property
    def functions(self):
        out = []
        for o, c in self._pairs:
            h = self._head(o)
            if h:
                out.append(Frame(h[0], param_names(h[1]), o, c, h[2], h[3]))
        return out

    @cached_property
    def renames(self):
        """#define SharedName OwnName"""
        return set(re.findall(r"#[ \t]*define[ \t]+(\w+)[ \t]+[A-Za-z_]\w*[ \t]*(?:$|/)", self.text, re.M)) if "define" in self.idents else set()

    def users_of(self, name):
        """the functions and macros of this file whose text mentions name"""
        if name not in self.idents:
            return ()
        if name not in self._users:
            out = set()
            for m in re.finditer(r"\b" + re.escape(name) + r"\b", self.bare):
                fr = self.frames(m.start())
                d = re.match(r"\s*#\s*define\s+(\w+)", self.bare[self.bare.rfind("\n", 0, m.start()) + 1:m.start()])
                n = fr[-1].name if fr else (d.group(1) if d else "")
                if n and n != name:
                    out.add(n)
            self._users[name] = sorted(out)
        return self._users[name]

    @cached_property
    def our_files(self):
        """[(module part, file name, line, function)] of every string that is the path of a Nioh3*.ini / log / data file"""
        out = []
        if "Nioh3" in self.text:
            for m in FILE_RX.finditer(self.code):
                path, name = m.group(1), m.group(2)
                if re.fullmatch(r"(?:[\w%.:]*[\\/]+)*[%\w]*?" + name + r"[\w\-]*\.\w+", path):  # else a sentence that mentions the file
                    fr = self.frames(m.start())
                    out.append((name, re.split(r"[\\/]", path)[-1].replace("%s", ""), self.line(m.start()), fr[-1].name if fr else None))
        return out

    @cached_property
    def words(self):
        """[(text, line, function)] of every string that is one word with an underscore: it may name an export. A macro's
        definition is not a use; its uses are found by uses_of()"""
        out = []
        for m in re.finditer(r'"([A-Za-z]\w*_\w+)"', self.code):
            if re.match(r"\s*#\s*define\b", self.code[self.code.rfind("\n", 0, m.start()) + 1:m.start()]):
                continue
            fr = self.frames(m.start())
            out.append((m.group(1), self.line(m.start()), next((x.name for x in fr if not x.lam), None)))
        return out

    @cached_property
    def dll_words(self):
        """[(text, line, function)] of every string that is just a Nioh3* module name, except in a comparison, a log line or a window call"""
        out = []
        for m in re.finditer(r'"(' + DLL_RX.pattern + ')"', self.code) if "Nioh3" in self.text else ():
            line0 = self.code.rfind("\n", 0, m.start()) + 1
            if re.match(r"\s*#", self.code[line0:m.start()]):
                continue
            i, depth = m.start() - 1, 0
            while i > max(0, m.start() - 400) and depth >= 0 and self.bare[i] not in ";{}":
                depth += {")": 1, "(": -1}.get(self.bare[i], 0)
                i -= 1
            call = re.search(r"(\w+)\s*$", self.bare[max(0, i - 60):i + 1]) if depth < 0 else None
            if call and COMPARE_RX.fullmatch(call.group(1)):
                continue
            fr = self.frames(m.start())
            out.append((m.group(1), self.line(m.start()), next((x.name for x in fr if not x.lam), None)))
        return out

    def uses_of(self, name):
        """[(line, function)] of a macro's uses"""
        out = []
        for m in re.finditer(r"\b" + name + r"\b", self.bare) if name in self.idents else ():
            if not re.match(r"\s*#", self.bare[self.bare.rfind("\n", 0, m.start()) + 1:m.start()]):
                out.append((self.line(m.start()), next((x.name for x in self.frames(m.start()) if not x.lam), None)))
        return out

    def frames(self, pos):
        """innermost first; a named function ends the chain"""
        fs = sorted((f for f in self.functions if f.start < pos < f.end), key=lambda f: -f.start)
        out = []
        for f in fs:
            out.append(f)
            if not f.lam:
                break
        return out

    def scopes(self, pos):
        """frames(), and for a place in a macro's body the macro, whose arguments come from its uses"""
        got = self.frames(pos)
        if not got:
            for n, (params, lo, hi) in self.macros.items():
                if lo <= pos < hi:
                    return [Frame(n, params, lo, hi, False, lo)]
        return got

    @cached_property
    def heads(self):
        """where the parameter list of each function defined here opens"""
        return frozenset(f.head for f in self.functions if not f.lam)

    @cached_property
    def defined(self):
        """the functions (and macros with parameters) this file defines"""
        return frozenset([f.name for f in self.functions if f.name] +
                         [n for n, m in self.macros.items() if m[0] and not re.search(r"#[ \t]*ifndef[ \t]+" + n + r"\b", self.code)])  # a fallback

    def _around(self, name):
        """[(keyword, name)] of the namespaces, classes and structs round the definition of function name"""
        k = ("around", name)
        if k not in self.memo:
            out = []
            for f in self.functions:
                if f.name == name:
                    m = re.search(r"((?:\w+\s*::\s*)+)" + name + r"\s*$", self.bare[max(0, f.head - 200):f.head])
                    out += [("class", x) for x in re.findall(r"\w+", m.group(1))] if m else []
                    for o, c in self._pairs:
                        if o < f.start and c > f.end:
                            h = re.search(r"\b(namespace|class|struct)\b\s*([\w:]*)[^{};()]*$", self.bare[max(0, o - 200):o])
                            if h:
                                out += [(h.group(1), x) for x in h.group(2).split("::")]
            self.memo[k] = out
        return self.memo[k]

    def is_method(self, name):
        return any(k != "namespace" for k, _ in self._around(name))

    def in_space(self, q, name, seen_by):
        """can q::name be the function name of this file? q is a namespace or class round it, or a short name for one"""
        have = {x for _, x in self._around(name)}
        return q in have or any(have & set(m.split("::")) for u in seen_by if q in u.idents
                                for m in re.findall(r"\bnamespace\s+" + q + r"\s*=\s*([\w:]+)", u.code))

    def calls(self, names):
        """[(name, position, [arguments as written])] of calls (not declarations) of these names"""
        hit = [n for n in names if n in self.idents]
        if not hit:
            return []
        rx = re.compile(r"\b(" + "|".join(map(re.escape, hit)) + r")[ \t]*(?:<[\w:*& ,]*>)?\(")
        out = []
        for m in rx.finditer(self.bare):
            before = self.bare[max(0, m.start() - 60):m.start()].rstrip()
            line0 = self.bare.rfind("\n", 0, m.start()) + 1
            if re.search(r"#[ \t]*define[ \t]*$", self.bare[line0:m.start()]):
                continue  # the macro's own definition
            if m.end() - 1 in self.heads:
                continue  # the function's own definition
            args = self.tl.args_of(self.code, m.end() - 1)
            w = re.search(r"([\w>*&]+)$", before)
            if w and re.search(r"[\w*&>]$", w.group(1)) and w.group(1) not in ("return", "else", "case", "&&", "do", "co_return") \
                    and not before.endswith(("->", "&&", "=*")) and args and re.match(
                        r"^(?:const\s+)?(?:struct\s+)?(?:unsigned\s+)?[A-Za-z_][\w:]*[\s*&]+(?:const\s+)?\w+(?:\s*\[\w*\])?(?:\s*=.*)?$|^void$|^$", args[0]):
                continue  # a declaration or the definition
            out.append((m.group(1), m.start(), args))
        return out


# ---------------------------------------------------------------- values
LIT, PAT, PARAM, UNRES, OWN = "lit", "pat", "param", "unres", "own"  # own: the module's own name, whichever module builds the code


class Env:
    """names that mean the same in every file"""

    def __init__(self, defines, shared_units, every=()):
        self.defines = defines          # #define -> string
        self.shared = shared_units      # units of mod/shared and mod/common: their arrays and helpers are visible to every module
        self.every = every              # every module's units: who sets a variable a shared header declares
        self.natives = {}               # script function -> its address in the known game version (the generated site tables)
        self._fn = {}

    def functions(self, name, unit, mates):
        for u in (unit, *mates, *self.shared):
            if name in u.idents:
                for f in u.functions:
                    if f.name == name:
                        return u, f
        return None, None

    def near(self, unit, mates):
        """the files one variable can live in: this module's, or for shared code the file itself"""
        return [unit, *(u for u in mates if u is not unit)]

    def layout(self, kind, unit, mates):
        """the member names of a struct type, wherever it is defined"""
        for u in (unit, *mates, *self.shared):
            got = u.layout(kind) if kind else []
            if got:
                return got
        return []

    def macro_strings(self, body, unit, mates, seen=()):
        """the strings a row list built with macros holds: {LIST(ROW)} with #define LIST(X) X("a") X("b")"""
        out = []
        for n in dict.fromkeys(re.findall(r"\b[A-Z]\w{2,}\b", body)):
            u = next((u for u in (unit, *mates, *self.shared) if n in u.idents and n in u.macros), None) if n not in seen else None
            if u:
                t = u.code[u.macros[n][1]:u.macros[n][2]]
                out += STRINGS.findall(t) + self.macro_strings(t, u, mates, (*seen, n))
        return [*STRINGS.findall(body), *out]

    def array(self, name, unit, mates):
        for u in (unit, *mates, *self.shared):
            if name in u.idents and name in u.arrays:
                return u, u.arrays[name]
        return None, None


def fmt_pattern(fmt):
    """a printf format as a key pattern: # = a number, * = any text"""
    p = re.sub(r"\*+", "*", SPEC_RX.sub(lambda m: "#" if m.group(1) in "diouxX" else "*", fmt).replace("%%", "%"))
    return (PAT, p) if wild(p) else (LIT, p)


def wild(p):
    return "*" in p or "#" in p


def meets(a, b):
    """can these two names (either may be a pattern) be the same key?"""
    if a == b:
        return True
    for p, s in ((a, b), (b, a)):
        if wild(p) and re.fullmatch("".join("[0-9a-fA-F#]+" if c == "#" else ".*" if c == "*" else re.escape(c) for c in p), s):
            return True
    return False


def uniq(vals):
    return list(dict.fromkeys(vals))


def strip_expr(e):
    e = e.strip()
    while True:
        old = e
        e = CAST_RX.sub("", e)
        m = re.match(r"^(?:static_cast|reinterpret_cast|const_cast)\s*<[^>]*>\s*\((.*)\)$", e, re.S)
        if m:
            e = m.group(1).strip()
        if e.startswith("(") and e.endswith(")"):
            depth = 0
            for i, c in enumerate(e):
                depth += {"(": 1, ")": -1}.get(c, 0)
                if depth == 0:
                    break
            if i == len(e) - 1:
                e = e[1:-1].strip()
        e = re.sub(r"\.c_str\(\)$", "", e)
        if e == old:
            return e


def ternary(e):
    """the value arms of a ? b : c ? d : e, or None"""
    depth, q, arms, i, last = 0, 0, [], 0, None
    while i < len(e):
        c = e[i]
        if c == '"':
            m = STRINGS.match(e, i)
            if m:
                i = m.end()
                continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif depth == 0 and c == "?":
            q += 1
            last = i + 1
        elif depth == 0 and c == ":" and e[i:i + 2] != "::" and e[i - 1:i + 1] != "::" and q:
            arms.append(e[last:i])
            last = i + 1
        i += 1
    if not arms:
        return None
    arms.append(e[last:])
    return [a.strip() for a in arms if a.strip() not in ("nullptr", "NULL", "0")]


class Resolver:
    def __init__(self, env):
        self.env = env

    # ---- strings
    def string(self, e, unit, pos, mates=(), depth=0):
        """[(lit, text) | (pat, "a.*") | (param, function name, index, start, member) | (own,) | (unres, expression)]"""
        e = strip_expr(e)
        if depth > 7 or not e:
            return [(UNRES, e)]
        plus = split_top(e, "+")
        if len(plus) > 1:  # std::wstring(dir) + L"\\x.dll", KEY_PREFIX + name
            known = [(LIT, "".join(STRINGS.findall(p))) if p.strip().lstrip("L").startswith('"') else self.const(p, unit, mates) if re.fullmatch(r"\w+", p) else None for p in plus]
            known = [(LIT, k) if isinstance(k, str) else k for k in known]
            if any(known):
                return self.joined([k or self.piece(p, unit, pos, mates, depth) for p, k in zip(plus, known)])
        lits = re.fullmatch(r'(?:\s*L?"(?:\\.|[^"\\\n])*")+', e)
        if lits:
            return [(LIT, "".join(STRINGS.findall(e)))]
        if e in ("nullptr", "NULL", "0"):
            return []
        arms = ternary(e)
        if arms:
            return uniq(v for a in arms for v in self.string(a, unit, pos, mates, depth + 1))
        # "lit" MACRO "lit"
        if re.fullmatch(r'(?:L?"(?:\\.|[^"\\\n])*"|\w+)(?:\s+(?:L?"(?:\\.|[^"\\\n])*"|\w+))+', e) and '"' in e:
            out = ""
            for t in re.findall(r'L?"(?:\\.|[^"\\\n])*"|\w+', e):
                v = STRINGS.findall(t)[0] if '"' in t else self.const(t, unit, mates)
                if v is None:
                    return [(UNRES, e)]
                out += v
            return [(LIT, out)]
        m = re.fullmatch(r"(?:\w+::)*(\w+)", e)
        if m:
            return self.name(m.group(1), e, unit, pos, mates, depth)
        m = re.fullmatch(r"(?:\w+::)*(\w+)\s*\((.*)\)", e, re.S)
        if m and m.group(1) not in CTL:
            return self.returned(m.group(1), e, unit, mates, depth, pos, split_top(m.group(2)))
        m = re.fullmatch(r"(?:\w+::)*(\w+)\s*((?:\[[^\]]*\])+)((?:(?:\.|->)\w+(?:\[[^\]]*\])?)*)", e)
        if m:  # kKeys[i], kSlots[i].svc, names[i]
            if not m.group(3):  # an array of key buffers filled in this function comes before a table of the same name elsewhere
                got = self.buffer(m.group(1), unit, pos, mates, depth)
                if got:
                    return got
            u, body = self.env.array(m.group(1), unit, mates)
            if body is not None:
                got = self.elements(body, u, mates, depth, m.group(3))
                if got:
                    return got
        m = re.fullmatch(r"(?:\w+::)*(\w+)(?:\(\))?(?:\[[^\]]*\])?(?:(?:\.|->)\w+(?:\[[^\]]*\])?)*(?:\.|->)(\w+)(?:\[[^\]]*\])?", e)
        if m:  # x.name of `for (const T& x : table)`, s.key filled by a helper
            for src in self.loops(m.group(1), unit, pos):
                got = self.container(src, unit, pos, mates, depth, m.group(2))
                if got:
                    return got
            got = self.field_buffer(m.group(2), unit, mates, depth)
            if got:
                return got
        m = re.fullmatch(r"(.+?)(?:\.|->)(\w+)", e, re.S)
        if m:
            return self.member(m.group(1), m.group(2), unit, pos, mates, depth + 1)
        return [(UNRES, e)]

    # a text made of pieces, one of them a parameter: the caller's text goes between the two others. The PARAM carries them behind the
    # member's name, as member \1 before \1 behind
    def piece(self, e, unit, pos, mates, depth):
        e = re.sub(r"^(?:std\s*::\s*)?w?string(?:_view)?\s*[({](.*)[)}]$", r"\1", strip_expr(e), flags=re.S)
        got = self.string(e, unit, pos, mates, depth + 1)
        return got[0] if len(got) == 1 else (UNRES, e)

    @staticmethod
    def joined(parts):
        text = lambda ps: re.sub(r"\*+", "*", "".join(v[1] if v[0] in (LIT, PAT) else "*" for v in ps))
        at = [i for i, v in enumerate(parts) if v[0] == PARAM and "\1" not in v[4]]
        if len(at) == 1:
            i, v = at[0], parts[at[0]]
            return [(*v[:4], f"{v[4]}\1{text(parts[:i])}\1{text(parts[i + 1:])}")]
        t = text(parts)
        return [(PAT, t) if wild(t) else (LIT, t)]

    def take(self, e, field, unit, pos, mates, depth=0):
        """what a PARAM stands for, once the caller's expression e is known"""
        member, _, rest = field.partition("\1")
        got = self.member(e, member, unit, pos, mates, depth) if member else self.string(e, unit, pos, mates, depth)
        if not rest:
            return got
        pre, post = rest.split("\1")
        out = []
        for v in got or [(UNRES, e)]:
            if v[0] == PARAM and "\1" in v[4]:
                m, a, b = v[4].split("\1")
                out.append((*v[:4], f"{m}\1{pre}{a}\1{b}{post}"))
            else:
                out += self.joined([(LIT, pre), v, (LIT, post)])
        return uniq(out)

    def member(self, obj, field, unit, pos, mates, depth=0):
        """obj.field: set before pos, in the object's initialiser, or in what the caller hands over"""
        obj = strip_expr(obj)
        while obj[:1] in "&*" and obj:
            obj = strip_expr(obj[1:])
        lost = [(UNRES, f"{obj}.{field}")]
        m = re.fullmatch(r"(?:\w+::)*(\w+)(?:\[[^\]]*\])?", obj)
        if not m or depth > 7:
            return lost
        n = m.group(1)
        for f in unit.scopes(pos):
            body = unit.code[f.start:pos]
            got = re.findall(r"(?<![\w.>])" + n + r"(?:\[[^\]]*\])?(?:\.|->)" + field + r"[ \t]*=[ \t]*([^=;][^;]*);", body)
            vals = self.string(split_top(got[-1])[0], unit, pos - 1, mates, depth + 1) if got else []
            if vals and not all(v[0] == UNRES for v in vals):
                return vals
            got = re.findall(r"(?<![\w.>])" + n + r"[ \t]*=[ \t]*(&?[\w:]+(?:\[[^\]]*\])?)[ \t]*[;,)]", body)
            if got and got[-1].strip("&") != obj:
                return self.member(got[-1], field, unit, pos - 1, mates, depth + 1)
            if n in f.params:
                return [(PARAM, "" if f.lam else f.name, f.params.index(n), f.start, field)]
        for u in (unit, *mates, *self.env.shared):
            t = u.table(n, pos if u is unit else None)
            if t:
                kind, many, body, at = t
                names = self.env.layout(kind, u, mates)
                if field not in names:
                    return lost
                k, out = names.index(field), []
                for r in split_top(body) if many else ["{" + body + "}"]:
                    c = split_top(r[1:-1]) if r.startswith("{") else []
                    if k < len(c):
                        out += self.string(c[k], u, at, mates, depth + 1)
                return uniq(out) or lost
        return lost

    def const(self, n, unit, mates):
        if n in unit.consts:
            return unit.consts[n]
        if n in unit.defines:
            return unit.defines[n]
        if n in self.env.defines:
            return self.env.defines[n]
        for u in (*mates, *self.env.shared):
            if n in u.idents and n in u.consts:
                return u.consts[n]
        return None

    def name(self, n, e, unit, pos, mates, depth):
        for f in unit.scopes(pos):
            body = unit.code[f.start:pos]
            for src in self.loops(n, unit, pos, f):
                got = self.container(src, unit, pos, mates, depth)
                return got or [(UNRES, e)]
            got = self.buffer(n, unit, pos, mates, depth, f)
            if got:
                return got
            decl = re.findall(r"\b" + n + r"[ \t]*=[ \t]*([^=;][^;]*);", body)
            more = re.findall(r"(?<![\w.>])" + n + r"[ \t]*\+=[ \t]*([^;]+);", body)
            if len(decl) == 1 and len(more) == 1:  # std::wstring p = dir; p += L"x.dll";
                first, then = ([(LIT, "".join(STRINGS.findall(x)))] if re.fullmatch(r'L?"[^"]*"', x.strip()) else self.string(x, unit, pos - 1, mates, depth + 1) for x in (split_top(decl[0])[0], more[0]))
                if len(first) == len(then) == 1 and then[0][0] in (LIT, PAT):
                    return self.joined([first[0], then[0]])
            if decl:
                vals = [v for d in decl for v in self.string(split_top(d)[0], unit, pos - 1, mates, depth + 1)]
                if vals and not all(v[0] == UNRES for v in vals):
                    return uniq(vals)
            if more:  # dir += "x.dll"
                vals = [(PAT, "*" + v[1]) for v in self.string(more[-1], unit, pos - 1, mates, depth + 1) if v[0] in (LIT, PAT)]
                if vals:
                    return uniq(vals)
            if n in f.params:
                return [(PARAM, "" if f.lam else f.name, f.params.index(n), f.start, "")]
        v = self.const(n, unit, mates)
        if v is not None:
            return [(LIT, v)]
        u, body = self.env.array(n, unit, mates)
        if body is not None:
            return self.elements(body, u, mates, depth) or [(UNRES, e)]
        return [(UNRES, e)]

    def loops(self, n, unit, pos, frame=None, rows=True):
        """the container n walks: `for (T n : container)`, and with rows `n = container[..];`"""
        frames = [frame] if frame else unit.frames(pos)
        for f in frames:
            m = None
            for m in re.finditer(r"\bfor\s*\([^;()]*?\b" + n + r"\s*:\s*((?:[^()]|\([^()]*\))+?)\)", unit.code[f.start:pos]):
                pass
            if m:
                return [m.group(1).strip()]
            m = None
            for m in () if not rows else re.finditer(r"\b" + n + r"\s*=\s*&?\s*((?:\w+::)*\w+)\s*\[[^\]]*\]\s*;", unit.code[f.start:pos]):
                pass
            if m:
                return [m.group(1)]
        return []

    def container(self, src, unit, pos, mates, depth, field=""):
        src = src.strip()
        if src.startswith("{"):
            return self.elements(src[1:-1], unit, mates, depth, field)
        m = re.fullmatch(r"(?:\w+::)*(\w+)", src)
        if m:
            u, body = self.env.array(m.group(1), unit, mates)
            if body is not None:
                return self.elements(body, u, mates, depth, field)
        return []

    @staticmethod
    def column(field, unit):
        """the position of a struct member, from the struct's definition in the same file"""
        for m in re.finditer(r"\bstruct\b[^{;()]*\{([^{}]*)\}", unit.code):
            names = []
            for d in m.group(1).split(";"):
                for x in split_top(d.split("=")[0]):
                    n = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", x)
                    if n:
                        names.append(n.group(1))
            if field in names:
                return names.index(field)
        return -1

    def elements(self, body, unit, mates, depth, field=""):
        """every string an initialiser names, by literal or by constant; for a table of structs only the wanted member's column"""
        out = []
        field = field.lstrip(".->")
        k = self.column(field, unit) if field else -1
        if k >= 0:
            rows = [r.strip() for r in split_top(body)]
            cells = [split_top(r[1:-1])[k] for r in rows if r.startswith("{") and r.endswith("}") and len(split_top(r[1:-1])) > k]
            if cells:
                body = ", ".join(cells)
        for t in re.finditer(r'(?:L?"(?:\\.|[^"\\\n])*"\s*)+|\b[A-Za-z_]\w*\b', body):
            t = t.group(0)
            v = "".join(STRINGS.findall(t)) if '"' in t else self.const(t, unit, mates)
            if v is not None:
                out.append((LIT, v))
        return uniq(out)

    def buffer(self, n, unit, pos, mates, depth, frame=None):
        """n is a char buffer: the last call before pos that fills it (snprintf, or a helper that takes it as its out argument)"""
        f = frame or next((x for x in unit.scopes(pos)), None)
        if not f:
            return []
        lo = f.start
        found = []
        for m in re.finditer(r"\b(\w+)\s*\(", unit.bare[lo:pos]):
            fn = m.group(1)
            if fn in CTL or not (fn in PRINTF or fn[0].isalpha()):
                continue
            seg_end = unit.bare.find(";", lo + m.end())
            if not re.search(r"\b" + n + r"\b", unit.bare[lo + m.end():seg_end if seg_end > 0 else pos]):
                continue
            args = self.env_args(unit, lo + m.end() - 1)
            heads = [re.sub(r"\[[^\]]*\]$", "", a.strip().lstrip("&")) for a in args]
            if fn in COPIES:
                heads = [re.sub(r"\s*\+.*$", "", heads[0]), *heads[1:]]  # wcscpy(path + n, L"\\x.dll")
            if n not in heads:
                continue
            got = self.fills(fn, args, heads.index(n), unit, lo + m.start(), mates, depth)
            if got:
                found.append((lo + m.start(), got))
        if not found:
            return []
        # a buffer reused for several keys: the fill nearest before the use counts; fills in one if/else chain all count
        last = found[-1][0]
        near = [g for p, g in found if p == last or ("else" in unit.bare[p:last] and "}" not in unit.bare[p:last])]
        return uniq(v for g in near for v in g)

    @staticmethod
    def env_args(unit, i):
        return unit.tl.args_of(unit.code, i)

    def printed(self, fmt, args, unit, pos, mates, depth):
        """a printf format with what goes into its %s"""
        parts, at, k = [], 0, 0
        for m in SPEC_RX.finditer(fmt.replace("%%", "\2")):
            if "*" in m.group(0):
                return [fmt_pattern(fmt)]
            parts.append((LIT, fmt.replace("%%", "\2")[at:m.start()]))
            at = m.end()
            if m.group(1) in "diouxX":
                parts.append((PAT, "#"))
            else:
                parts.append(self.piece(args[k], unit, pos, mates, depth) if m.group(1) in "sS" and k < len(args) else (UNRES, ""))
            k += 1
        parts.append((LIT, fmt.replace("%%", "\2")[at:]))
        return [(*v[:-1], v[-1].replace("\2", "%")) if isinstance(v[-1], str) else v for v in self.joined(parts)]

    def fills(self, fn, args, k, unit, pos, mates, depth):
        """what helper fn writes into its argument k"""
        if fn in PRINTF:
            i = PRINTF[fn]
            if k != 0 or len(args) <= i:
                return []
            if strip_expr(args[i]) in ('"%s"', 'L"%s"', 'L"%ls"') and len(args) > i + 1:
                return self.string(args[i + 1], unit, pos, mates, depth + 1)
            out = []
            for v in self.string(args[i], unit, pos, mates, depth + 1):
                out += self.printed(v[1], args[i + 1:], unit, pos, mates, depth) if v[0] == LIT else [fmt_pattern(v[1]) if v[0] == PAT else v]
            return out
        if fn in CATS and k == 0 and len(args) > 1:
            return [(PAT, "*" + v[1]) for v in self.string(args[-1], unit, pos, mates, depth + 1) if v[0] in (LIT, PAT)]
        if fn in COPIES and k == 0 and len(args) > 1:
            got = self.string(args[-1], unit, pos, mates, depth + 1)
            return [(PAT, "*" + v[1]) for v in got if v[0] in (LIT, PAT)] if "+" in args[0] else got
        if depth > 5:
            return []
        u, f = self.env.functions(fn, unit, mates)
        if not f or k >= len(f.params) or not re.search(r"\bchar\b|\bwchar_t\b", u.code[f.head:f.start]):
            return []
        if re.search(r"\bconst\s+(?:char|wchar_t)\s*\*\s*(?:const\s+)?" + re.escape(f.params[k] or "?") + r"\b", u.code[f.head:f.start]):
            return []  # only read there
        if self.own_name(u, f, k):
            return [(OWN,)]
        out = []
        p = f.params[k]
        body = u.bare[f.start:f.end]
        for m in re.finditer(r"\b(\w+)\s*\(", body):
            g = m.group(1)
            if g == fn or g in CTL:
                continue
            a = self.env_args(u, f.start + m.end() - 1)
            if a and a[0].strip() == p or (len(a) > 1 and p in [x.strip() for x in a] and g not in PRINTF and g not in ("strcmp", "strlen")):
                out += self.fills(g, a, [x.strip() for x in a].index(p), u, f.start + m.start(), mates, depth + 1)
        res = []
        for v in out:
            if v[0] == PARAM and v[1] == fn and v[2] < len(args):  # the helper's format is its own parameter: use the caller's
                for w in self.take(args[v[2]], v[4], unit, pos, mates, depth + 1):
                    res.append(fmt_pattern(w[1]) if w[0] in (LIT, PAT) else w)
            else:
                res.append(v)
        if res:
            return uniq(res)
        # copied by hand: a constant that ends in "." is the prefix of the key
        pre = [v for v in self.elements(u.code[f.start:f.end], u, mates, depth) if v[1].endswith(".") and len(v[1]) > 3]
        return [(PAT, v[1] + "*") for v in pre[:1]]

    @staticmethod
    def own_name(u, f, k):
        """does this helper fill its parameter k with the [Mod] Name of the DLL its own code is in? It asks Windows which DLL holds a
        function of this very file, and reads "Name" from the manifest beside it"""
        body = u.code[f.start:f.end]
        m = re.search(r"GetModuleHandleEx\w*\s*\([^;]*FROM_ADDRESS[^;]*&\s*(\w+)\s*,", body)
        if not m or m.group(1) not in u.defined or "GetModuleFileName" not in body:
            return False
        return bool(re.search(r"\(\s*\w+\s*,\s*L?\"Name\"\s*,\s*" + re.escape(f.params[k]) + r"\s*,", body))

    def field_buffer(self, field, unit, mates, depth):
        """obj.field used as a key: whatever call in this file fills a `.field`"""
        out = []
        for m in re.finditer(r"\b(\w+)\s*\(", unit.bare):
            seg = unit.bare[m.end():m.end() + 240]
            if "." + field not in seg and ">" + field not in seg or m.group(1) in CTL:
                continue
            args = self.env_args(unit, m.end() - 1)
            for k, a in enumerate(args):
                if re.fullmatch(r"&?\w+(?:\(\))?(?:\[[^\]]*\])?(?:\.|->)" + field + r"(?:\[[^\]]*\])?", a.strip()):
                    out += self.fills(m.group(1), args, k, unit, m.start(), mates, depth + 1)
        return uniq(out)

    def returned(self, fn, e, unit, mates, depth, pos=0, args=()):
        """a call of a helper that returns a string"""
        u, f = self.env.functions(fn, unit, mates)
        if not f or f.end - f.start > 6000:
            return [(UNRES, e)]
        out = []
        for m in re.finditer(r"\breturn\s+([^;]+);", u.code[f.start:f.end]):
            p = f.start + m.start()
            if strip_expr(m.group(1)) in ("nullptr", "NULL", "0", '""'):
                continue
            out += [v for v in self.string(m.group(1), u, p, mates, depth + 1)]
        for v in [v for v in out if v[0] == PARAM and "\1" in v[4]]:  # "Nioh3" + n: with what the call gives for n
            got = self.take(args[v[2]], v[4], unit, pos, mates, depth + 1) if v[1] == fn and v[2] < len(args) else []
            _, a, b = v[4].split("\1")
            out += [(PAT, a + "*" + b) if w[0] not in (LIT, PAT) and not (w[0] == PARAM and "\1" in w[4]) else w for w in got or [(UNRES, "")]]
        out = [v for v in uniq(out) if v[0] in (LIT, PAT) or v[0] == PARAM and "\1" in v[4] and v[1] != fn]
        return out or [(UNRES, e)]

    # ---- game addresses
    def address(self, e, unit, pos, mates=(), depth=0):
        """[(lit, rva)] | [(param, ...)] | [(unres, e)] for the address a hook installer is given"""
        e = strip_expr(e)
        hexes = [int(h, 16) for h in re.findall(r"\b0x([0-9A-Fa-f]+)\b", e)]
        big = [h for h in hexes if h >= 0x10000]
        if big:
            m = re.search(r"0x[0-9A-Fa-f]{5,}\s*\)*\s*\+\s*(0x[0-9A-Fa-f]+|\d+)\b", e)
            return [(LIT, big[0] + (int(m.group(1), 0) if m else 0))]
        if depth > 5:
            return [(UNRES, e)]
        for n in re.findall(r"\b[A-Za-z_]\w*\b", e):
            v = unit.nums.get(n)
            if v is None:
                v = next((u.nums[n] for u in (*mates, *self.env.shared) if n in u.nums), None)
            if v and v >= 0x10000:
                return [(LIT, v)]
        for f in unit.frames(pos):
            for n in re.findall(r"\b[A-Za-z_]\w*\b", e):
                got = re.findall(r"\b" + n + r"[ \t]*=[ \t]*([^=;][^;]*);", unit.code[f.start:pos])
                if got:
                    r = self.address(split_top(got[-1])[0], unit, pos, mates, depth + 1)
                    if r and r[0][0] != UNRES:
                        return r
                if n in f.params:
                    return [(PARAM, "" if f.lam else f.name, f.params.index(n), f.start, "")]
        return [(UNRES, e)]

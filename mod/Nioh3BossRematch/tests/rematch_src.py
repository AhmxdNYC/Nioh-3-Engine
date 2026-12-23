"""Not a test: finds a declaration of the boss rematch engine (mod/boss_rematch/rematch.cpp, rematch.h and rm_*) by its name, in whatever file it is.
The offline tests compile those pieces with fake game memory, so no test has to know which file holds what.
    pick('Snap ReadSnap g_attempt')   the source of these types, functions and variables, in this order
    with_readers(code)                a file's variables are read from outside through small functions (int FightRow() { return g_fightRow; }):
                                      adds those the picked code calls, over the variables the test itself declares
    has(text)                         is this text in one of the files (for "this line is still there / is gone")"""
from pathlib import Path
import re

FOLDER = Path(__file__).resolve().parents[2] / 'boss_rematch'
FILES = {p.name: p.read_text(encoding='utf-8') for p in sorted(FOLDER.glob('r*')) if re.fullmatch(r'(rematch|rm_\w+)\.(cpp|h)', p.name)}
CPP = {n: t for n, t in FILES.items() if n.endswith('.cpp')}


def has(text):
    return any(text in t for t in FILES.values())


def _end(t, a, stop):
    """behind the declaration that starts at a: a function's closing brace, else the ; outside of all braces"""
    depth, i = 0, a
    while True:
        c = t[i]
        if c == '/' and t[i + 1] == '/':
            i = t.index('\n', i)
            continue
        if c in '"\'' and not (c == "'" and t[i - 1].isalnum()):
            i += 1
            while t[i] != c:
                i += 2 if t[i] == '\\' else 1
        depth += (c in '{(') - (c in '})')
        i += 1
        if depth == 0 and c == stop:
            return i


def _find(name):
    """(file, begin, end, is it a function) of every definition of this name"""
    n, out = re.escape(name), []
    for f, t in FILES.items():
        for m in re.finditer(r'^(?:struct|enum|class) ' + n + r'\b[^;\n]*\{', t, re.M):
            out.append((f, m.start(), _end(t, m.start(), ';'), False))
        for m in re.finditer(r'^using ' + n + r' = ', t, re.M):
            out.append((f, m.start(), _end(t, m.start(), ';'), False))
        for m in re.finditer(r'^(?!return|using|struct \w+;)[A-Za-z_][^\n;={}()]*\b' + n + r'\((?:[^;{}])*\)\s*\{', t, re.M):
            out.append((f, m.start(), _end(t, m.start(), '}'), True))
        for m in re.finditer(r'^[A-Za-z_}][^\n]*?\b' + n + r'(?=\[|\{|;| =|,|=)', t, re.M):
            head = m[0][:-len(name)]  # a type, or variables of the same line in front of it; never code
            if re.search(r'[(;?]|//', re.sub(r'\{[^{}]*\}', '', head)) or re.match(r'(return|using|struct|enum|namespace|constexpr int \w+ = \w+ [+-])\b', head) or not re.search(r'[\s*&}]$', head):
                continue
            a = m.start()
            if t[a] == '}':  # struct X { ... } g_x;
                a = max(x.start() for x in re.finditer(r'^struct \w', t[:a], re.M))
            out.append((f, a, _end(t, a, ';'), False))
    return sorted(set(out))


def pick(names):
    out, seen = [], set()
    for name in names.split():
        found = _find(name)
        assert len(found) == 1, (name, 'defined %d times' % len(found), found)
        f, a, b, function = found[0]
        if (f, a) in seen:
            continue
        seen.add((f, a))
        if function:  # the default values of its parameters stand in the header
            out += [m[0] for h, t in FILES.items() if h.endswith('.h') for m in re.finditer(r'^[^\n/(]*\b' + re.escape(name) + r'\([^\n]*=[^\n]*\);', t, re.M)]
        out.append(FILES[f][a:b])
    return '\n'.join(out)


def with_readers(code):
    """code with those read functions added, each behind the test's own declaration of the variable"""
    for t in CPP.values():
        for m in re.finditer(r'^[^\n(]*\b(\w+)\(\) \{ return (\w+)(\.load\(\))?; \}$', t, re.M):
            name, var, load = m[1], m[2], m[3]
            at = t.rfind('\nnamespace at {', 0, m.start()) > t.rfind('\n}', 0, m.start())
            if not re.search(r'(?<![\w:])' + ('at::' if at else '') + name + r'\(\)(?! *\{)', code) or re.search(r'\b' + name + r'\(\) *\{', code):
                continue
            line = 'auto%s %s() { return %s%s; }' % ('' if load else '&', name, var, load or '')
            for d in re.finditer(r'(?<![\w.>])' + var + r'\s*(?=[\[{;=,(])', code):
                before = code[:d.start()]
                if before.count('{') == before.count('}'):
                    e = code.index('\n', d.end())
                    while code[:e].count('{') != code[:e].count('}'):  # its value goes over several lines
                        e = code.index('\n', e + 1)
                    code = code[:e + 1] + ('namespace at { ' + line + ' }' if at else line) + '\n' + code[e + 1:]
                    break
    return code

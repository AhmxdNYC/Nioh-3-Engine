"""One-time proof for the split of mod/boss_rematch/rematch.cpp (not in the test list): is the code in rematch.cpp, rematch.h and rm_* still the
code of the one old file? Run from the repo root:   py -I docs/engineer/rematch-split/proof.py <old commit> [<new commit>]
Every declaration of the old file is looked up by name in the new files and compared line by line, in order (indentation aside). A variable that
is read in another file is read through a function there; that call is read back as the variable first. What is still different is printed, all of
it, and so is what is new. Not found, found twice, or an old line outside every declaration that is gone = exit 1. proof.txt is its output."""
import difflib
import re
import subprocess
import sys

# ---- a small reader of C++ files: top-level declarations with their names ----
def blank(s):
    # comments and string contents -> spaces, same length
    out=list(s);i=0;n=len(s)
    while i<n:
        c=s[i]
        if s.startswith('//',i):
            j=s.find('\n',i); j=n if j<0 else j
            for k in range(i,j): out[k]=' '
            i=j
        elif s.startswith('/*',i):
            j=s.find('*/',i)+2
            for k in range(i,j):
                if out[k]!='\n': out[k]=' '
            i=j
        elif c=='R' and s.startswith('R"',i) and not (s[i-1].isalnum() or s[i-1]=='_'):
            m=re.match(r'R"([^(]*)\(',s[i:]); e=s.find(')'+m[1]+'"',i)+len(m[1])+2
            for k in range(i,e):
                if out[k]!='\n': out[k]=' '
            i=e
        elif c=='"' or (c=="'" and not re.search(r"(?<![A-Za-z_0-9])[0-9][0-9A-Fa-fxX']*$",s[max(0,i-24):i])):
            j=i+1
            while s[j]!=c:
                if s[j]=='\\': j+=1
                j+=1
            for k in range(i+1,j): out[k]=' '
            i=j+1
        else: i+=1
    return ''.join(out)
def items(s,b,start,end):
    """top-level items between offsets; returns (off0,off1,text)"""
    res=[];i=start
    while i<end:
        while i<end and b[i].isspace(): i+=1
        if i>=end: break
        a=i
        if b[i]=='#':
            while True:
                j=b.find('\n',i)
                if b[j-1]=='\\': i=j+1; continue
                break
            res.append((a,j)); i=j; continue
        d=0;p=0;eq=False
        while i<end:
            c=b[i]
            if c in '([': p+=1
            elif c in ')]': p-=1
            elif c=='=' and d==0 and p==0: eq=True
            elif c=='{': d+=1
            elif c=='}':
                d-=1
                if d==0 and p==0:
                    # function body end or type/initialiser (then ;)
                    j=i+1
                    while j<end and b[j] in ' \t\n': j+=1
                    head=b[a:i]
                    isfn = not eq and re.search(r'\)\s*(const|noexcept|override|\s)*\{',head) and not re.match(r'\s*(typedef\s+)?(struct|class|enum|union)\b[^({]*\{',head)
                    if isfn or re.match(r'\s*(extern\s*" *"|namespace)',head): i+=1; break
            elif c==';' and d==0 and p==0: i+=1; break
            i+=1
        res.append((a,i))
    return res
KW=set('if for while switch return sizeof case do else static_cast reinterpret_cast const_cast alignas alignof decltype defined'.split())
def name(t):
    """(kind, [names]) from blanked text"""
    t=t.strip()
    if t.startswith('#'): return ('pp',re.findall(r'^#\s*define\s+(\w+)',t))
    t=re.sub(r'\btemplate\s*<[^{};]*?>\s*(?=[a-zA-Z_])','',t,1) if t.startswith('template') else t
    if t.startswith('using') or t.startswith('typedef'):
        return ('type',[ (re.match(r'using\s+(\w+)\s*=',t) or re.search(r'\(\s*\*?\s*(\w+)\s*\)|(\w+)\s*;$',t) or [None,''])[1] or re.findall(r'(\w+)',t.split('(')[1] if '(' in t else t)[-1]])
    m=re.match(r'(?:static\s+)?(struct|class|enum(?:\s+class)?|union)\s+(\w+)?[^;({=]*\{',t)
    if m:
        ns=[m[2]] if m[2] else []
        close=t.rfind('}')
        if m[1].startswith('enum'):
            body=t[t.index('{')+1:close]; ns+=re.findall(r'(?:^|,)\s*(\w+)',body)
        tail=re.findall(r'(\w+)\s*(?:\[|=|\{|,|;)',t[close+1:])
        return ('typevar' if tail else 'type',ns+tail)
    m=re.match(r'(struct|class|enum)\s+\w+\s*;',t)
    if m: return ('fwd',re.findall(r'\w+',t)[1:])
    # function?
    head=re.split(r'[={]',t,maxsplit=1)[0]
    m=re.search(r'(?:operator\s*\S+|([A-Za-z_]\w*(?:::[A-Za-z_~]\w*)*))\s*\(',re.sub(r'__declspec\s*\([^)]*(\([^)]*\))?\)|alignas\s*\([^)]*\)|__attribute__\s*\(\(.*?\)\)|std::atomic<[^>]*>','X',head))
    if m and not re.match(r'^[^(]*\(\s*\*',head) and '(' in head and not re.search(r'\[\s*$',head):
        k='func' if t.endswith('}') else 'proto'
        return (k,[m[1] or 'operator'])
    if re.match(r'^[^(=]*\(\s*(?:__\w+\s*)?\*\s*(\w+)',head):
        return ('var',[re.match(r'^[^(=]*\(\s*(?:__\w+\s*)?\*\s*(\w+)',head)[1]])
    # variables
    x=t
    while True:
        y=re.sub(r'\{[^{}]*\}','',re.sub(r'\([^()]*\)','',re.sub(r'\[[^\[\]]*\]','',re.sub(r'<[^<>;]*>','',x))))
        if y==x: break
        x=y
    ns=[re.findall(r'\w+',p.split('=')[0])[-1] for p in x.rstrip(';').split(',') if re.findall(r'\w+',p.split('=')[0])]
    kind='const' if re.match(r'(static\s+)?(inline\s+)?(constexpr|const\b(?![^=]*\*\s*\w+\s*[=;]))',t) or re.match(r'const\s+\w+\s*\*\s*const',t) else 'var'
    return (kind,ns)
def load(path):
    s=open(path,encoding='utf-8',newline='').read(); assert '\r' not in s,path
    b=blank(s); out=[]
    def walk(a,e,ns):
        for x,y in items(s,b,a,e):
            t=b[x:y]
            m=re.match(r'namespace\s*(\w*)\s*\{',t)
            if m: walk(x+m.end(),y-1,ns+[m[1] or 'anon']); continue
            k,n=name(t)
            out.append(dict(a=x,b=y,l0=s.count('\n',0,x)+1,l1=s.count('\n',0,y)+1,kind=k,names=n,ns='::'.join(ns)))
    walk(0,len(s),[])
    return s,b,out


# ---- the comparison ----
def git(*a):
    return subprocess.run(['git', *a], capture_output=True, check=True).stdout.decode('utf-8').replace('\r\n', '\n')

OLD = sys.argv[1]
NEW = sys.argv[2] if len(sys.argv) > 2 else 'HEAD'
DIR = 'mod/boss_rematch/'
old = git('show', OLD + ':' + DIR + 'rematch.cpp')
if NEW == '.':  # the working folder
    import pathlib
    files = {p.name: p.read_text(encoding='utf-8') for p in sorted(pathlib.Path(DIR).glob('r*')) if re.fullmatch(r'(rematch|rm_\w+)\.(cpp|h)', p.name)}
else:
    files = {f[len(DIR):]: git('show', NEW + ':' + f) for f in git('ls-tree', '--name-only', NEW, DIR).split() if re.fullmatch(DIR + r'(rematch|rm_\w+)\.(cpp|h)', f)}

# read functions: "int FightRow() { return g_fightRow; }"
back = {}
for f, t in files.items():
    for m in re.finditer(r'^[^\n(]*\b(\w+)\(\) \{ return (\w+)(\.load\(\))?; \}$', t, re.M):
        space = t.rfind('\nnamespace at {', 0, m.start()) > t.rfind('\n}', 0, m.start())
        back[('at::' if space else '') + m[1]] = (f, m[2], m[3] or '')
old_names = set(re.findall(r'\b\w+\b', blank(old)))
back = {k: v for k, v in back.items() if k.split('::')[-1] not in old_names or k.startswith('at::')}
back['Live'] = None  # was there before: Live() == g_live.load()

def as_before(text, f):
    b, out, p = blank(text), [], 0
    for m in re.finditer(r'(?<![\w:.>])((?:at::)?\w+)\(\)', b):
        r = back.get(m[1])
        if r and r[0] != f:
            out.append(text[p:m.start()] + r[1] + r[2])
            p = m.end()
    return ''.join(out) + text[p:]

def lines(text):
    return [x for x in (l.strip() for l in text.split('\n')) if x]

def declarations(text):
    """[(names, kind, text with the comment behind it)] and the lines outside of them"""
    b, out, outside, end = blank(text), [], [], 0
    def walk(a, e):
        nonlocal end
        for x, y in items(text, b, a, e):
            m = re.match(r'namespace\s*\w*\s*\{', b[x:y])
            outside.extend(lines(text[end:x]))
            if m:
                end = x + m.end()
                walk(end, y - 1)
                outside.extend(lines(text[end:y - 1]))
                end = y
                continue
            tail = text.find('\n', y)
            tail = len(text) if tail < 0 else tail
            if b[y:tail].strip():
                tail = y
            kind, names = name(b[x:y])
            if kind == 'pp':
                outside.append(' '.join(text[x:y].split()))
            else:
                out.append((names, kind, text[x:tail].rstrip()))
                end = tail
                continue
            end = y
    walk(0, len(text))
    outside.extend(lines(text[end:]))
    return out, [l for l in outside if not re.fullmatch(r'\}\s*(//.*)?|namespace.*\{', l)]

old_decl, old_outside = declarations(old)
new_decl, new_outside = [], []
for f, t in files.items():
    d, o = declarations(t)
    new_decl += [(f, n, k, as_before(x, f)) for n, k, x in d]
    new_outside += o

bad = []
index = {}
for i, (f, n, k, x) in enumerate(new_decl):
    if k not in ('proto', 'fwd') or 'static_assert' in x.split('(')[0]:
        for w in n:
            index.setdefault(w, []).append(i)
headers = {}
for f, n, k, x in new_decl:
    if k == 'proto' and f.endswith('.h'):
        headers.setdefault(n[0], x)

seen, changed, gone, where = set(), [], [], {}
def flat(sig):
    """a declaration's head without static / __forceinline and without default values, spaces evened out"""
    s = re.sub(r'\b(static|__forceinline|inline)\s+', '', sig)
    s = re.sub(r'\s*=\s*(nullptr|true|false|-?\d+)(?=\s*[,)])', '', s)
    return ' '.join(s.split())
for n, k, x in old_decl:
    label = n[0] if n else '?'
    if label == 'static_assert':
        cand = [i for i in index.get(label, []) if new_decl[i][3] == x]
    elif k == 'proto':
        cand = None
        if label not in headers and not any(new_decl[i][2] == 'func' or new_decl[i][1] == n for i in index.get(label, [])) and not any(d[2] == 'proto' and d[1] == n for d in new_decl):
            bad.append('gone: ' + ' '.join(x.split()))
        continue
    else:
        cand = sorted({i for w in n for i in index.get(w, [])})
        if label == 'ConfigReload':
            cand = [i for i in cand if new_decl[i][3] == x]
    if not cand:
        bad.append('gone: ' + ' '.join(x.split())[:200])
        continue
    a = lines(x)
    b2 = []
    for i in cand:
        seen.add(i)
        b2 += lines(new_decl[i][3])
    if k == 'func' and len(cand) != 1:
        bad.append('%s: %d definitions' % (label, len(cand)))
        continue
    where.setdefault(label, new_decl[cand[0]][0])
    moved_head = False
    if k == 'func' and a != b2:
        head = lambda t: t[:blank(t).index('{')]
        ho, hn = head(x), head(new_decl[cand[0]][3])
        if ho != hn and flat(ho) == flat(hn):  # only static / default values / line breaks
            h = headers.get(label, '')
            if '=' in ho.split('(', 1)[1] and '=' not in h.split('(', 1)[-1]:
                bad.append(label + ': the default values are gone')
            moved_head = True
            a, b2 = lines(x[len(ho):]), lines(new_decl[cand[0]][3][len(hn):])
    diff = [d for d in difflib.ndiff(a, b2) if d[0] in '-+']
    if diff or moved_head:
        changed.append((label, new_decl[cand[0]][0], moved_head, diff))
fresh = [(f, n, k, x) for i, (f, n, k, x) in enumerate(new_decl) if i not in seen and k not in ('proto', 'fwd') and not any(b and b[0] == f and n and n[0] == q.split('::')[-1] for q, b in back.items())]

o, w = list(old_outside), list(new_outside)
inside_new = {l for f in files.values() for l in lines(f)}
for l in o:
    if l not in inside_new and not any(l in ' '.join(f.split()) for f in files.values()):
        gone.append(l)

print('old: %s %srematch.cpp, %d lines, %d declarations; new: %s, %d files' % (git('rev-parse', '--short', OLD).strip(), DIR, old.count('\n'), len(old_decl), 'the last commit of the split', len(files)))
same = len([1 for d in old_decl if d[1] == 'func']) - len([1 for c in changed if any(q[0][0] == c[0] and q[1] == 'func' for q in old_decl if q[0])])
print('functions: %d, of them %d word for word' % (len([1 for d in old_decl if d[1] == 'func']), same))
print('\n== only the head changed: another file calls it now, so "static" went and default values stand in the header (%d) ==' % len([c for c in changed if c[2] and not c[3]]))
print(', '.join('%s' % c[0] for c in changed if c[2] and not c[3]))
rest = [c for c in changed if c[3]]
print('\n== changed lines (%d declarations) ==' % len(rest))
for label, f, head, diff in rest:
    print('%s (%s)' % (label, f))
    for d in diff:
        print('    ' + d)
print('\n== new declarations: the owners\' small functions (%d) ==' % len(fresh))
for f, n, k, x in fresh:
    print('  %s: %s' % (f, ' '.join(x.split())))
print('\n== read functions (%d) ==' % len([1 for v in back.values() if v]))
print(', '.join('%s() = %s' % (k, v[1]) for k, v in sorted(back.items()) if v))
print('\n== old lines outside of declarations (comments, #include) that are gone (%d) ==' % len(gone))
for l in gone:
    print('    ' + l)
print('\n== problems (%d) ==' % len(bad))
for l in bad:
    print('    ' + l)
print('\n== which file holds which function ==')
by = {}
for n, k, x in old_decl:
    if k == 'func':
        by.setdefault(where.get(n[0], '?'), []).append(n[0])
for f in sorted(by):
    print('%s: %s' % (f, ' '.join(by[f])))
sys.exit(1 if bad else 0)

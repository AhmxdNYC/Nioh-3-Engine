r"""test_rules.py - user rules 5, 6, 8 and 9, "no mod without a log" and one freezer at a time, as build checks (docs/handoff-228/USER-RULES.md). Reads tracked files, builds nothing.

    py -I tools\fastrel\tests\test_rules.py              all checks; exit 1 on any hit
    py -I tools\fastrel\tests\test_rules.py private ...  only the named ones: private, vendor, calc, rva, log, freeze, exits
    ... --staged                                         private and vendor look only at the files being committed (tools/hooks/pre-commit)

private  no player data in any tracked text file: a real Steam id (made-up ones have a run of zeros or 012345678), a user folder
         (C:\Users\<name>, /home/<name>) or a mail address outside tests, the name of whoever runs this check, a webhook or token.
vendor   shipped mod code that compares a graphics vendor id says why on that line: "vendor-fact: <reason>" (a fact about the game
         or the hardware). Naming a vendor for a log line (return "NVIDIA") is fine.
calc     every *_calc.h is compiled by a test (reached from a file in a tests/ folder through #include) and stays under CALC_MAX lines.
rva      no fixed game address in any mod: tools/check_fixed_rvas.py finds nothing that is not resolved by byte pattern.
log      no mod without a log (mod/shared/start_line.h): every module's manifest gives Version= and a real log, its code writes the start line
         there, and Nioh3Mod_Init never gives up without saying why. No log is emptied at start (mod/common/logprev.h). The mod matrix proves the same on the running files.
freeze   shipped code suspends another thread, or changes the protection of a page of the game, only while it holds the guard of
         mod/shared/freeze_guard.h and has checked that it got it. Two modules that suspend threads at the same time can stop each
         other for good; two that unlock one page lock it again under each other (access violation). A helper takes the guard as
         a parameter (const FreezeGuard&). MiniDumpWriteDump suspends every thread too: it keeps its name, so the check sees the
         call. Sealing a page (PAGE_EXECUTE_READ, no WRITE) is free: that is a page of one's own. There is no list of exceptions.
exits    every exit code other than 0 is a failure. A crashed program ends with a negative code (0xC0000005 = -1073741819) and cmd's
         "errorlevel 1" test means "1 or more", so a crash counted as a pass. Batch files, and batch text written by a script: no
         errorlevel test and no greater / less compare of an exit code; %ERRORLEVEL% only where it is not expanded too early (not in
         a bracketed block, not after another command on its line); every compiler, py and .exe line is followed by || or by a check
         of %ERRORLEVEL% (or is the last line). Write:  build\x_test.exe || (echo ERROR: x_test failed & exit /b 1)
         Python, PowerShell, C#: no greater / less compare of an exit code; in tests and build tools no subprocess.run whose result is
         dropped; in PowerShell the line after a native program looks at $LASTEXITCODE.
Unit cases for the matchers run first, so a check that stopped seeing anything fails too.
"""
import ast
import collections
import getpass
import re
import subprocess
import sys
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import modlist  # noqa: E402

CALC_MAX = 350
TEXT = re.compile(r"\.(c|cpp|h|hpp|inc|py|cs|ps1|psm1|sh|bat|cmd|md|txt|json|ini|tsv|csv|yml|yaml|xaml|xml|html|css|js|mjs|ts|tsx|url|desktop)$", re.I)
TESTISH = re.compile(r"(^|/)tests?/|(^|/)test_|_tests?\.|_harness\.|Selftest\.cs$", re.I)

STEAM = re.compile(r"(?<!\d)7656119\d{10}(?!\d)")
USERDIR = re.compile(r"(?:[A-Za-z]:|/mnt/[a-z]|/[a-z])[\\/]+Users[\\/]+([A-Za-z0-9][\w.\- ]*?)(?=[\\/])|(?<![\w$%.}])/home/([a-z][\w.\-]*)(?=/)", re.I)
MAIL = re.compile(r"[\w.+-]+@([\w-]+(?:\.[\w-]+)*\.[A-Za-z]{2,})\b")
SECRET = re.compile(r"discord(?:app)?\.com/api/webhooks/\d+/[\w-]{20,}|\bgh[pousr]_[A-Za-z0-9]{30,}|\bgithub_pat_\w{30,}|\bsk-[A-Za-z0-9_-]{30,}|-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY")
STOCK_USERS = {"public", "default", "deck", "bazzite", "runneradmin", "runner", "name", "you", "user", "username"}  # stock accounts, placeholders
VENDOR = re.compile(r"(?:==|!=|\bcase\b)\s*0x(?:1002|1022|10DE|8086)\b", re.I)
COMPARE = re.compile(r"\b(?:strstr|StrStrI?[AW]?|wcsstr|strn?cmp|_strn?icmp|_wcsn?icmp|find|contains)\s*\(", re.I)
LITERAL = re.compile(r'"(?:\\.|[^"\\])*"')
VENDOR_WORD = re.compile(r"nvidia|geforce|radeon|\bamd\b|\bintel\b", re.I)
FACT = re.compile(r"vendor-fact:\s*\S+(?:\s+\S+){2,}")
SUSPEND = r"\b(?:Nt|Zw)?(?:Wow64)?Suspend(?:Thread|Process)\b"
DUMP = r"\bMiniDumpWriteDump\b"
FREEZE = re.compile(r"[{};]|\bFreezeGuard\s+(?P<guard>\w+)\s*(?=[;({=])|\bHANDLE\s+(?P<cguard>\w+)\s*=\s*N3FreezeEnter\s*\(|(?P<suspend>" + SUSPEND +
                    r"|" + DUMP + r"\s*\()|(?P<resume>\bResumeThread\b)|(?P<dump>\"MiniDumpWriteDump\")|\b(?P<page>VirtualProtect(?:Ex)?)\s*\(")
NOT_CODE = re.compile(r'//[^\n]*|/\*.*?\*/|R"(\w*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|(?<![0-9a-fA-F])\'(?:\\.|[^\'\\\n]){1,8}\'', re.S)
INCLUDE = re.compile(r"include\s*\\*\"([^\"\\]+)\\*\"")


def made_up_id(s):
    return "00000" in s[7:] or "012345678" in s


def private_hits(rel, text, me=()):
    out = []
    test = bool(TESTISH.search(rel))
    for n, line in enumerate(text.split("\n"), 1):
        for m in STEAM.finditer(line):
            if not made_up_id(m[0]):
                out.append((n, "a Steam id"))
        if SECRET.search(line):
            out.append((n, "a webhook / token / key"))
        low = line.lower()
        if any(x in low for x in me):
            out.append((n, "your own user name or mail"))
        if test:
            continue
        for m in USERDIR.finditer(line):
            if (m[1] or m[2]).strip().lower() not in STOCK_USERS:
                out.append((n, "a user folder"))
        for m in MAIL.finditer(line):
            if not re.search(r"(^|\.)(example\.(com|org|net)|noreply\.github\.com|anthropic\.com)$", m[1], re.I) and not re.match(r"git@", m[0]):
                out.append((n, "a mail address"))
    return out


def vendor_hits(text):
    lines = text.split("\n")
    out = []
    for n, line in enumerate(lines, 1):
        code = re.sub(r"//.*", "", line)
        named = COMPARE.search(code) and any(VENDOR_WORD.search(s) for s in LITERAL.findall(code))
        if not (VENDOR.search(code) or named) or FACT.search(line):
            continue
        rest = code + (lines[n].split("//")[0] if n < len(lines) else "")
        if re.search(r"\bcase\b", code) and re.search(r"return\s+\"", rest):  # id -> name for a log line
            continue
        out.append(n)
    return out


BATCH_OLD = re.compile(r"(?:\b|\\[nr])if\s+(?:/i\s+)?(?:not\s+)?errorlevel\s+\S", re.I)
BATCH_LEVEL = re.compile(r"[%!]+errorlevel[%!]+", re.I)
BATCH_ORDER = re.compile(r"\b(?:gtr|geq|lss|leq)\b", re.I)
BATCH_TOOL = re.compile(r'@?(?:"[^"]*\.exe"|[^\s"]+\.exe\b|(?:py|python|cl|link|ml64|rc|fxc|powershell)\s|%(?:INC|PYX?)%\s)', re.I)
BATCH_LEAD = re.compile(r'(?:@|for\s.*?\sdo\b|else\b|if\s+(?:/i\s+)?(?:not\s+)?(?:exist\s+(?:"[^"]*"|\S+)|defined\s+\S+|(?:"[^"]*"|[^\s=]+)\s*(?:==|\sequ\s|\sneq\s)\s*(?:"[^"]*"|\S+)))\s*', re.I)
CODE_ORDER = re.compile(r"(?:\$LASTEXITCODE|\.ExitCode)\b\s*(?:-(?:gt|ge|lt|le)\b|[<>])|(?:-(?:gt|ge|lt|le)|[<>]=?)\s*(?:\$LASTEXITCODE|\$?[\w.]+\.ExitCode)\b", re.I)
PS_NATIVE = re.compile(r"^\s*(?:\$[\w:]+\s*=\s*)?(?:&\s*(?:\$\w*(?:py|python|csc|exe|cl)\w*\b|[\"']?[^\s\"']*\.exe\b|py\b|python\b)|(?:py|python|cl|link|git|gh)\s)", re.I)
DROP_SCOPE = re.compile(r"^(?:mod|release|symbols|tools/fastrel|tools/testmatrix|gpu-shaders)/")


def batch_lines(text):
    """(line number, line) without comments and empty lines; ^ continuations joined; what follows an unconditional exit or goto is
    skipped up to the next label (Nioh3-Emergency-Capture.cmd carries a PowerShell script there)"""
    out, held, dead, depth = [], "", False, 0
    for n, raw in enumerate(text.replace("\r", "").split("\n"), 1):
        line = held + raw.strip()
        if line.endswith("^") and not line.endswith("^^"):
            held = line[:-1] + " "
            continue
        held = ""
        if not line or re.match(r"@?rem\b|::", line, re.I):
            continue
        if line.startswith(":"):
            dead = False
            continue
        if dead:
            continue
        # quoted text and escaped characters hold no operators
        code = re.sub(r"\^.", "_", re.sub(r'"[^"]*"', lambda m: re.sub(r"[&|<>()^]", "_", m[0]), line))
        code = re.sub(r"\d?>&\d", "", code).replace("echo(", "echo ")
        out.append((n, line, code, depth))
        depth += code.count("(") - code.count(")")
        dead = depth == 0 and bool(re.match(r"@?(?:exit|goto)\b", code, re.I))
    return out, depth


def batch_hits(text):
    out = []
    lines, depth = batch_lines(text)
    if depth:
        out.append((lines[-1][0], "the brackets do not balance: this check cannot read the file"))
    held = {"errorlevel"} | {m[1].lower() for _, _, c, _ in lines for m in re.finditer(r'\bset\s+"?(\w+)=[%!]errorlevel[%!]', c, re.I)}
    level = r'"?[%!](?:' + "|".join(held) + r')[%!]"?'
    equal = re.compile(r"\bif\s+(?:/i\s+)?" + level + r'\s*(?:==|equ)\s*"?(?!0+"?(?:\s|$|\())', re.I)
    for i, (n, line, code, deep) in enumerate(lines):
        if BATCH_OLD.search(line):
            out.append((n, "tests errorlevel for 'N or more': a crash has a negative code and passes. Use  command || (... & exit /b 1)"))
        if BATCH_ORDER.search(code) and re.search(level, code, re.I):
            out.append((n, "compares an exit code by size: a crash has a negative code and passes"))
        if equal.search(code):
            out.append((n, "looks for one failing exit code only: a crash has another one and passes"))
        m = BATCH_LEVEL.search(code)
        if m and (deep or (re.search(r"[&|]", code[:m.start()]) and not re.match(r"@?if\b", code, re.I))):
            out.append((n, "%ERRORLEVEL% is replaced before the block or line runs, so it is an older code. Use ||"))
        parts = re.split(r"(\|\||&&|[&|()])", code)
        for k in range(0, len(parts), 2):
            part = parts[k].strip()
            while (lead := BATCH_LEAD.match(part)) and lead.end():
                part = part[lead.end():]
            if not BATCH_TOOL.match(part + " "):
                continue
            rest = parts[k + 1:]
            while rest and rest[0] == "&&" and "||" in rest:
                rest = rest[rest.index("||"):]
            if rest and rest[0] == "||":
                fail = "".join(rest[1:])
                if not re.search(r"\b(?:exit|goto)\b|\bWARNING\b", fail) or re.search(r"\bexit\s+/b\s+0\b", fail, re.I):
                    out.append((n, "what follows || neither fails nor prints a WARNING"))
                continue
            after = lines[i + 1] if i + 1 < len(lines) else None
            if "".join(rest).strip(" )"):
                out.append((n, "the exit code of a program in the middle of a line is lost. Put || (... & exit /b 1) behind it"))
            elif after is None and not deep:
                pass  # the last line: its code is the script's
            elif not (after and after[3] == deep and re.match(r"@?(?:if|set|exit)\b", after[2], re.I) and BATCH_LEVEL.search(after[2])):
                out.append((n, "nothing looks at the exit code. Put || (... & exit /b 1) behind it"))
    return out


def exits_py(rel, text):
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            tree = ast.parse(text.lstrip("\ufeff"))
    except SyntaxError:
        return []
    code = lambda node: any(isinstance(x, ast.Attribute) and x.attr == "returncode" for x in ast.walk(node))
    names = set()  # names that hold a return code
    for a in ast.walk(tree):
        if isinstance(a, ast.Assign) and len(a.targets) == 1:
            t, v = a.targets[0], a.value
            pairs = zip(t.elts, v.elts) if isinstance(t, ast.Tuple) and isinstance(v, ast.Tuple) else [(t, v)]
            names |= {x.id for x, y in pairs if isinstance(x, ast.Name) and isinstance(y, ast.Attribute) and y.attr == "returncode"}
    out = []
    for a in ast.walk(tree):
        if isinstance(a, ast.Compare):
            sides = [a.left, *a.comparators]
            for op, x, y in zip(a.ops, sides, sides[1:]):
                if isinstance(op, (ast.Gt, ast.GtE, ast.Lt, ast.LtE)) and any(code(s) or isinstance(s, ast.Name) and s.id in names for s in (x, y)):
                    out.append((a.lineno, "compares a return code by size: a crash is negative on Linux. Use != 0"))
        elif isinstance(a, ast.Expr) and isinstance(a.value, ast.Call) and ast.unparse(a.value.func) in ("subprocess.run", "subprocess.call", "os.system"):
            checked = any(k.arg == "check" and isinstance(k.value, ast.Constant) and k.value.value is True for k in a.value.keywords)
            if not checked and (DROP_SCOPE.search(rel) or TESTISH.search(rel)):
                out.append((a.lineno, "drops the exit code of a program: use check=True or look at returncode"))
    return out


def exits_ps(text):
    out, held, first, native = [], "", 0, 0
    for n, raw in enumerate(text.replace("\r", "").split("\n") + ["$end"], 1):
        first = first or n
        if raw.endswith("`"):  # goes on in the next line
            held += raw[:-1]
            continue
        line, start, held, first = held + raw, first, "", 0
        if not line.strip() or line.strip().startswith("#"):
            continue
        if native and "$LASTEXITCODE" not in line:
            out.append((native, "the line after a native program does not look at $LASTEXITCODE"))
        native = start if PS_NATIVE.search(line) and "$LASTEXITCODE" not in line else 0
    return out


def exits_hits(rel, text):
    ext = rel.rsplit(".", 1)[-1].lower()
    if ext in ("bat", "cmd"):
        return batch_hits(text)
    out = [(n, "batch text that tests errorlevel for 'N or more': a crash passes. Use  command || exit /b 1")
           for n, line in enumerate(text.split("\n"), 1)
           if BATCH_OLD.search(line) or (BATCH_LEVEL.search(line) and BATCH_ORDER.search(line))]
    if ext in ("ps1", "psm1", "cs"):
        out += [(n, "compares an exit code by size: a crash is negative and passes") for n, line in enumerate(text.split("\n"), 1) if CODE_ORDER.search(line)]
    if ext in ("ps1", "psm1"):
        out += exits_ps(text)
    if ext == "py":
        out += exits_py(rel, text)
    return out


def tracked():
    r = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True)
    return [f for f in r.stdout.decode("utf-8").split("\0") if f and (ROOT / f).is_file()]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def me():
    """The person running this: home folder name, login and git mail. Never written anywhere, only looked for."""
    names = {Path.home().name, getpass.getuser()}
    r = subprocess.run(["git", "config", "user.email"], cwd=ROOT, capture_output=True, text=True)
    mail = r.stdout.strip()
    if mail and "noreply" not in mail:
        names.add(mail)
    return tuple(n.lower() for n in names if len(n) >= 6 and n.lower() not in STOCK_USERS)


def check_private(files):
    who = me()
    return [f"{f}:{n} {what}" for f in files if TEXT.search(f) for n, what in private_hits(f, read(f), who)]


def check_vendor(files):
    src = [f for f in files if f.startswith("mod/") and re.search(r"\.(c|cpp|h|hpp|inc)$", f) and not TESTISH.search(f)]
    return [f"{f}:{n} compares a graphics vendor id without 'vendor-fact: <reason>'" for f in src for n in vendor_hits(read(f))]


def call_args(code, at):
    """The arguments of the call whose "(" is just before `at`."""
    out, depth, start = [], 0, at
    for i in range(at, len(code)):
        c = code[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if not depth:
                return out + [code[start:i].strip()]
            depth -= 1
        elif c == "," and not depth:
            out.append(code[start:i].strip())
            start = i + 1
    return out


def freeze_hits(text):
    """Lines that suspend a thread (by call, or by name for GetProcAddress) or change a page's protection outside the scope of a
    FreezeGuard, or whose guard nobody asks."""
    def blank(m):  # comments go; strings stay readable but lose what would look like code structure
        s = m[0]
        return re.sub(r"[^\n]", " ", s) if s.startswith("/") else re.sub(r"[{};]", " ", s)
    code = NOT_CODE.sub(blank, text.replace("\r\n", "\n"))
    line = lambda at: code.count("\n", 0, at) + 1
    out = []
    blocks = [{"guard": False, "suspends": False, "close": False}]  # innermost last; a block sees the guards of the ones around it
    asked = []  # (block depth, name, position) of the declared guards still in scope
    head = 0
    for m in FREEZE.finditer(code):
        if m[0] == "{":
            blocks.append({"guard": blocks[-1]["guard"] or bool(re.search(r"\bFreezeGuard\s*(?:const\s*)?&", code[head:m.start()])),
                           "suspends": blocks[-1]["suspends"],
                           "close": blocks[-1]["close"] or bool(re.search(r"\bN3Page\s*\*", code[head:m.start()]))})
        elif m[0] == "}":
            for g in [g for g in asked if g[0] == len(blocks)]:
                asked.remove(g)
                if not re.search(rf"!\s*{g[1]}\b|\b{g[1]}\s*&&", code[g[2]:m.start()]):
                    out.append((line(g[2]), "a FreezeGuard nobody checks (it can time out)"))
            if len(blocks) > 1:
                gone = blocks.pop()
                blocks[-1]["suspends"] |= gone["suspends"] and len(blocks) > 1
        elif m["guard"] or m["cguard"]:
            blocks[-1]["guard"] = True
            asked.append((len(blocks), m["guard"] or m["cguard"], m.end()))
        elif m["dump"]:
            if not re.search(DUMP + r"\s*=[^;]*GetProcAddress[^;]*$", code[head:m.start()]):
                out.append((line(m.start()), "MiniDumpWriteDump suspends every thread: keep the pointer under that name"))
        elif m["page"]:
            args = call_args(code, m.end())
            if len(args) < 4:
                continue  # the name in a log line
            prot = args[-2]
            if "PAGE_" in prot and "WRITE" not in prot:
                continue  # sealing a page of one's own
            if not blocks[-1]["guard"] and not (blocks[-1]["close"] and "PAGE_" not in prot):  # an N3Page* holds the guard already
                out.append((line(m.start()), "changes a page's protection without a FreezeGuard (use codepatch::PageUnlock / N3PageOpen)"))
        elif m["suspend"]:
            blocks[-1]["suspends"] = True
            if not blocks[-1]["guard"]:
                out.append((line(m.start()), "suspends a thread without a FreezeGuard"))
        elif m["resume"] and blocks[-1]["suspends"] and not blocks[-1]["guard"]:
            out.append((line(m.start()), "resumes after its FreezeGuard is gone"))
        if m[0] in "{};":
            head = m.end()
    return out


def check_freeze(files):
    src = [f for f in files if re.match(r"(mod|launcher)/", f) and re.search(r"\.(c|cpp|h|hpp|inc|cs)$", f) and not TESTISH.search(f)]
    out = []
    for f in src:
        text = read(f)
        if re.search(SUSPEND + "|" + DUMP + r"|\bFreezeGuard\b|\bN3FreezeEnter\b|\bVirtualProtect", text):
            out += [f"{f}:{n} {what}" for n, what in freeze_hits(text)]
    return out


def untested(texts):
    """texts: {path: text}. The *_calc.h files no file in a tests/ folder reaches by #include (matched by name and path tail)."""
    by = collections.defaultdict(list)
    for f in texts:
        by[f.rsplit("/", 1)[-1]].append(f)
    seen = {f for f in texts if "/tests/" in f}
    todo = list(seen)
    while todo:
        for inc in INCLUDE.findall(texts[todo.pop()]):
            tail = "/" + re.sub(r"^(?:\.\.?/)+", "", inc)
            for g in by.get(inc.rsplit("/", 1)[-1], []):
                if g not in seen and ("/" + g).endswith(tail):
                    seen.add(g)
                    todo.append(g)
    return sorted(f for f in texts if f.endswith("_calc.h") and f not in seen)


def check_calc(files):
    texts = {f: read(f) for f in files if f.startswith("mod/") and re.search(r"\.(c|cpp|h|hpp|inc|py)$", f)}
    out = [f"{f} has no test (no file in a tests/ folder includes it)" for f in untested(texts)]
    for f, t in texts.items():
        if f.endswith("_calc.h") and t.count("\n") > CALC_MAX:
            out.append(f"{f} has {t.count(chr(10))} lines (max {CALC_MAX}): split it")
    return out


def check_exits(files):
    return [f"{f}:{n} {what}" for f in files if re.search(r"\.(bat|cmd|py|ps1|psm1|cs|sh|ya?ml|json|md)$", f, re.I) for n, what in exits_hits(f, read(f))]


def check_rva(_files):
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "check_fixed_rvas.py")], cwd=ROOT, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if r.returncode == 0:
        return []
    return [l.strip() for l in r.stdout.split("\n") if re.search(r"\b(RAW|UNLST)\b +(literal|const|table|helper)", l)] or [r.stdout[-500:] + r.stderr[-500:]]


LOGGED = re.compile(r"\b\w*log\w*\s*\(|\bWRN\(|N3_CANNOT_WORK\(", re.I)
CORE_LOG = "Nioh3Engine.log"


def no_comments(s):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", s, flags=re.S)


def silent_exits(src):
    """the lines of Nioh3Mod_Init that leave with "return 0;" and log nothing in that branch"""
    src, out = no_comments(src), []
    for m in re.finditer(r"\bNioh3Mod_Init\s*\([^)]*\)\s*\{", src):
        depth, end = 1, m.end()
        while end < len(src) and depth:
            depth += {"{": 1, "}": -1}.get(src[end], 0)
            end += 1
        body = src[m.end():end]
        for r in re.finditer(r"return\s+0\s*;", body):
            branch = body[:r.start()]
            ifs = [x.start() for x in re.finditer(r"\bif\s*\(", branch)]
            before = branch[ifs[-1]:] if ifs else branch
            # "ok = publish(); Log(ok ...); if (!ok) return 0;": the line above says it
            above = branch[:ifs[-1]].rstrip().rsplit(";", 2)[-2] if ifs and branch[:ifs[-1]].count(";") > 1 else ""
            if not LOGGED.search(before) and not LOGGED.search(above):
                out.append(re.sub(r"\s+", " ", before + r[0])[-110:])
    return out


def log_problems(keys, code, own=""):
    """what one module lacks; keys = its manifest's [Mod] block (lower case), code = the text of every source of its DLL, own = of the
    ones in its own folder"""
    out, code = [], no_comments(code)
    log = keys.get("log", "")
    core = log.lower() == CORE_LOG.lower()
    start, macro = (r"\bN3_START_CORE\s*\(", "N3_START_CORE(api);") if core else (r"\bN3_START_LOG\s*\(", "N3_START_LOG(Log, api);")
    if not keys.get("version"):
        out.append("its manifest has no Version=: add Version=1.0")
    if log.lower() == "none":
        out.append(f"Log=none: a mod must have a log. With a log file of its own delete the line (or name the file); without one write "
                   f"Log={CORE_LOG} and LogIn=root and log through Core")
    elif core and keys.get("login", "").lower() != "root":
        out.append(f"Log={CORE_LOG} needs LogIn=root")
    if core:  # a report finds a module's lines in Core's log by this tag
        out += [f'it logs through Core as "{t}": use its Name={keys.get("name", "")}, or a report misses those lines'
                for t in sorted(set(re.findall(r'(?:->|\.)log\(\s*"([^"]+)"', no_comments(own)))) if t != keys.get("name")]
    if not re.search(start, code):
        out.append(f"it never writes its start line: add {macro} at the top of Nioh3Mod_Init (mod/shared/start_line.h)")
    out += [f"Nioh3Mod_Init gives up without a word ({x}): use return N3_CANNOT_WORK(api, \"why\");" for x in silent_exits(code)]
    return out


def wiped_logs(src):
    """statements that open a log file and empty it: the session before (a crash, a hang) is lost at the next start"""
    out, src = [], no_comments(src) if "CREATE_ALWAYS" in src else ""
    for m in re.finditer(r"\bCreateFile[AW]\s*\(", src):
        call = src[m.start():src.find(";", m.end())]
        before = src[max(0, m.start() - 80):m.start()]
        if "CREATE_ALWAYS" in call and (re.search(r"(?i)log\w*\s*=\s*(?:::)?$", before) or re.match(r"(?i)[^,]*log", call)):
            out.append(" ".join(call.split())[:90])
    return out


def check_log(_files):
    import importlib.util
    spec = importlib.util.spec_from_file_location("fastrel", ROOT / "tools/fastrel/fastrel.py")
    fr = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fr)
    out, bats = [], fr.modules()
    for m in modlist.mods():
        src = {p.relative_to(ROOT).as_posix() for p in m.path.rglob("*")}
        src |= set(fr.module_inputs(m.folder, bats[m.folder])) if m.folder in bats else set()
        src = [f for f in sorted(src) if re.search(r"\.(c|cpp|h|inc)$", f) and "/tests/" not in f and "/build/" not in f and f != "mod/shared/start_line.h"]
        out += [f"mod/{m.folder}: {x}" for x in log_problems(m.keys, "\n".join(read(f) for f in src), "\n".join(read(f) for f in src if f.startswith(f"mod/{m.folder}/")))]
        out += [f"{f}: this wipes the log of the session before: open it with logprev::Open(path) (mod/common/logprev.h): {x}" for f in src for x in wiped_logs(read(f))]
    return sorted(set(out))


def unit_exits():
    """(kind, text, hits wanted). "{old}" and "{level}" stand for the errorlevel test, so that this file does not hold it itself."""
    old, bat = "if error" + "level", "a.bat"
    return [(exits_hits(f, t.replace("{old}", old).replace("{level}", "%ERRORLEVEL%")), n) for f, t, n in [
        # bad: the old form and its relatives
        (bat, "x.exe\r\n{old} 1 exit /b 1\r\necho ok", 2), (bat, "call :a\n{old} 1 (echo no & exit /b 1)", 1), (bat, "call :a\nIF NOT ERROR" + "LEVEL 1 goto :ok", 1),
        (bat, "cd x\nif {level} GEQ 1 exit /b 1", 1), (bat, "cd x\nif {level} GTR 0 exit /b 1", 1), (bat, "cd x\nif {level} LSS 1 echo ok", 1),
        (bat, "x.exe\nset RC={level}\nif %RC% GTR 0 exit /b 1", 1), (bat, 'x.exe\nif "{level}"=="1" exit /b 1', 1), (bat, "x.exe\nif {level} equ 1 exit /b 1", 1),
        (bat, 'if exist a (\n  x.exe\n  if not "%ERRORLEVEL%"=="0" exit /b 1\n)', 1), (bat, "for %%a in (1 2) do (\n  x.exe\n  echo ran\n)", 1),
        (bat, "x.exe & exit /b %ERRORLEVEL%", 2), (bat, "x.exe\necho done", 1), (bat, "x.exe & echo done", 1), (bat, "x.exe | more", 1), (bat, "x.exe | more || exit /b 1", 1),
        (bat, "build\\x_test.exe a b >out.txt\nexit /b 0", 1), (bat, '"%~dp0build\\x.exe"\nexit /b 0', 1), (bat, "cl /c ^\n  a.c\nlink a.obj || exit /b 1", 1),
        (bat, "py -I t.py\nendlocal", 1), (bat, "x.exe || echo failed", 1), (bat, "x.exe || exit /b 0", 1), (bat, "where py >nul && py t.py\nexit /b 0", 1), (bat, "if exist a (", 1),
        # good
        (bat, "x.exe || exit /b 1\necho ok", 0), (bat, "x.exe >a.txt 2>&1 || (type a.txt & echo ERROR: x failed & exit /b 1)", 0), (bat, "py -I t.py || echo WARNING: stale", 0),
        (bat, 'x.exe\nif not "%ERRORLEVEL%"=="0" exit /b 1', 0), (bat, 'x.exe\nif not "%ERRORLEVEL%"=="0" (echo no & exit /b %ERRORLEVEL%)\necho ok', 0),
        (bat, "x.exe\nset RC=%ERRORLEVEL%\npopd\nif not %RC%==0 exit /b %RC%", 0), (bat, "if %RC%==0 cl a.c\nif %RC%==0 set RC=%ERRORLEVEL%", 0), (bat, "@echo off\nx.exe", 0),
        (bat, "x.exe\nexit /b %errorlevel%", 0), (bat, "where py >nul 2>nul && py t.py || exit /b 1", 0), (bat, "where py >nul 2>nul && (py t.py || exit /b 1)", 0),
        (bat, "for %%m in (a b) do x.exe %%m || exit /b 1", 0), (bat, "for %%m in (a b) do (\n  x.exe %%m || (echo no & exit /b 1)\n)", 0), (bat, "cl /c ^\n  a.c || exit /b 1", 0),
        (bat, "rem {old} 1 is wrong\necho x", 0), (bat, 'choice /C YN\nif not "%ERRORLEVEL%"=="1" exit /b 0', 0), (bat, "exit /b 0\n### {old} 1", 0), (bat, "set DUMPS=C:\\x.exe", 0),
        # batch text inside a script
        ("t.py", "b.write_text('cl a.c\\n{old} 1 exit /b 1\\n')", 1), ("t.ps1", "$b = '{old} 1 exit /b 1'", 1), ("t.py", "b.write_text('cl a.c || exit /b 1\\n')", 0),
        # Python
        ("a.py", "if r.returncode > 0: bad()", 1), ("a.py", "ok = r.returncode < 1", 1), ("a.py", "ok = 1 <= p.returncode", 1), ("a.py", "rc = r.returncode\nif rc >= 1: bad()", 1),
        ("a.py", "rc, out = r.returncode, r.stdout\nif rc > 0: bad()", 1), ("mod/a/tests/run_x.py", "subprocess.run([exe])", 1), ("mod/a/tests/run_x.py", "subprocess.run([exe], check=False)", 1),
        ("a.py", "if r.returncode != 0 or n > 1: bad()", 0), ("a.py", "if r.returncode: bad()", 0), ("a.py", "rc, n = r.returncode, len(x)\nif n > 0: ok()", 0),
        ("mod/a/tests/run_x.py", "subprocess.run([exe], check=True)", 0), ("mod/a/tests/run_x.py", "sys.exit(subprocess.run([exe]).returncode)", 0),
        # PowerShell, C#
        ("a.ps1", "& $exe a\nif ($LASTEXITCODE -gt 0) { throw 'x' }", 1), ("a.ps1", "& py -3 t.py\nWrite-Host ok", 1), ("a.ps1", "& $python a `\n  b\nWrite-Host ok", 1), ("a.ps1", "& $exe a", 1),
        ("a.ps1", "if ($p.ExitCode -ge 1) { throw 'x' }", 1), ("a.cs", "if (p.ExitCode > 0) Fail();", 1),
        ("a.ps1", "& $exe a `\n  b\n# why\nif ($LASTEXITCODE -ne 0) { throw 'x' }", 0), ("a.ps1", "& $exe a\nif ($LASTEXITCODE) { throw 'x' }", 0), ("a.cs", "if (p.ExitCode != 0) Fail();", 0),
    ]]


def unit():
    real = "7656119" + "8123456789"
    bs = "\\"
    want = [
        (private_hits("a.txt", "id " + real), 1), (private_hits("a.txt", "id 76561198000000001"), 0),
        (private_hits("a.txt", "C:" + bs + "Users" + bs + "Kate Smith" + bs + "x"), 1), (private_hits("mod/x/tests/a.txt", "C:/Users/Kate/x"), 0),
        (private_hits("a.txt", "C:/Users/<you>/x %USERPROFILE%"), 0), (private_hits("a.txt", "/home/kate/x"), 1), (private_hits("a.txt", "/home/deck/x"), 0), (private_hits("a.txt", "/home/bazzite/x"), 0),
        (private_hits("a.txt", "mail kate@" + "gmail.com"), 1), (private_hits("a.txt", "x@example.com"), 0),
        (private_hits("a.txt", "https://discord.com/api/web" + "hooks/123/" + "a" * 40), 1), (private_hits("mod/x/tests/a.txt", "by KATESMITH", ("katesmith",)), 1),
        (vendor_hits("if (v == 0x10DE) fast();"), 1), (vendor_hits("if (v == 0x10DE) fast(); // vendor-fact: the game does it"), 0),
        (vendor_hits("if (v == 0x10DE) fast(); // vendor-fact:"), 1), (vendor_hits('case 0x10DE: return "NVIDIA";'), 0),
        (vendor_hits('if (strstr(name, "Radeon")) x();'), 1), (vendor_hits("// vendor == 0x1002"), 0),
        (vendor_hits('if (!strcmp(op, "hidegauge")) GaugeForceHide("cmd");'), 0),
        (log_problems({"version": "1.0"}, "int Nioh3Mod_Init(const void* api) {\n N3_START_LOG(Log, api);\n return 7;\n}"), 0),
        (log_problems({}, "int Nioh3Mod_Init(const void* api) { return 7; } // N3_START_LOG(Log, api);"), 2),
        (log_problems({"version": "1", "log": "none"}, "N3_START_CORE(api);"), 2),
        (log_problems({"version": "1", "log": "Nioh3Engine.log", "login": "root"}, "N3_START_CORE(api);"), 0),
        (log_problems({"version": "1", "log": "Nioh3Engine.log"}, "N3_START_LOG(Log, api);"), 2),
        (log_problems({"name": "A", "version": "1", "log": "Nioh3Engine.log", "login": "root"}, "N3_START_CORE(api);", 'c->log("A", 1, "x"); c->log("B", 1, "x"); // c->log("C"'), 1),
        (wiped_logs("g_logFile = CreateFileW(p, GENERIC_WRITE, 0,\n 0, CREATE_ALWAYS, 0, 0);"), 1), (wiped_logs("h = CreateFileW(logPath.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);"), 1),
        (wiped_logs("h = CreateFileW(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); g_logFile = logprev::Open(p);"), 0),
        (silent_exits("int Nioh3Mod_Init(const void* api) {\n N3_START_CORE(api);\n if (!api) return 0;\n return 7;\n}"), 1),
        (silent_exits("int Nioh3Mod_Init(const void* api) {\n if (!api) return N3_CANNOT_WORK(api, \"x\");\n return 7;\n}"), 0),
        (silent_exits("int Nioh3Mod_Init(const void* api) {\n if (!api) { Log(\"no\"); return 0; }\n return 7;\n}"), 0),
        (silent_exits("int Nioh3Mod_Init(const void* api) {\n int a = 1;\n Log(a ? \"y\" : \"n\");\n if (!a) return 0;\n return 7;\n}"), 0),
        (untested({"mod/a/a_calc.h": "", "mod/a/tests/t.cpp": '#include "../a_calc.h"'}), 0),
        (untested({"mod/a/a_calc.h": "", "mod/a/a.h": '#include "a_calc.h"', "mod/a/tests/t.cpp": '#include "../a.h"'}), 0),
        (untested({"mod/a/a_calc.h": "", "mod/a/a.cpp": '#include "a_calc.h"', "mod/a/tests/t.cpp": "// a_calc.h"}), 1),
        (freeze_hits("void f() { SuspendThread(h); ResumeThread(h); }"), 2),
        (freeze_hits("void f() { const codepatch::FreezeGuard g; if (!g) return; for (;;) { SuspendThread(h); } ResumeThread(h); }"), 0),
        (freeze_hits("void f() { const FreezeGuard g; SuspendThread(h); }"), 1),  # not checked
        (freeze_hits("void f() { { FreezeGuard g(5); if (!g) return; } SuspendThread(h); }"), 1),  # gone before the suspend
        (freeze_hits("void f() { { FreezeGuard g(5); if (!g) return; SuspendThread(h); } ResumeThread(h); }"), 1),  # gone before the resume
        (freeze_hits("void f() { SuspendThread(h); FreezeGuard g; if (!g) return; }"), 1),  # too late
        (freeze_hits("void f() { FreezeGuard(5); SuspendThread(h); }"), 1),  # a temporary guards nothing
        (freeze_hits("void g() { FreezeGuard g; if (!g) return; }\nvoid f() { SuspendThread(h); }"), 1),  # another function's
        (freeze_hits("void f(const codepatch::FreezeGuard&, HANDLE h) { if (h) { SuspendThread(h); } }"), 0),
        (freeze_hits("void f(const FreezeGuard& g);\nvoid h() { SuspendThread(t); }"), 1),
        (freeze_hits("if (const FreezeGuard g(9); g && SuspendThread(h) != -1) { ResumeThread(h); }"), 0),
        (freeze_hits('auto p = GetProcAddress(nt, "NtSuspendThread");'), 1), (freeze_hits('auto p = GetProcAddress(nt, "NtSuspendProcess");'), 1),
        (freeze_hits("// FreezeGuard g; if (!g)\nvoid f() { SuspendThread(h); }"), 1),
        (freeze_hits("// SuspendThread\n/* SuspendThread */ void f() { h = CreateThread(CREATE_SUSPENDED); ResumeThread(h); }"), 0),
        (freeze_hits("void f() { DWORD o; VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &o); *p = 1; VirtualProtect(p, 5, o, &o); }"), 2),
        (freeze_hits("void f() { DWORD o; VirtualProtect(p, 8, PAGE_READWRITE, &o); }"), 1),
        (freeze_hits("void f() { FreezeGuard g; if (!g) return; VirtualProtect(p, F(1, 2), PAGE_EXECUTE_READWRITE, &o); VirtualProtect(p, 5, o, &o); }"), 0),
        (freeze_hits("void f() { { FreezeGuard g; if (!g) return; VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &o); } VirtualProtect(p, 5, o, &o); }"), 1),
        (freeze_hits("int f() { HANDLE g = N3FreezeEnter(9); if (!g) return 0; VirtualProtect(p, 5, PAGE_READWRITE, &o); }"), 0),
        (freeze_hits("int f() { HANDLE g = N3FreezeEnter(9); VirtualProtect(p, 5, PAGE_READWRITE, &o); }"), 1),  # not checked
        (freeze_hits("void f(N3Page* p) { VirtualProtect(p->at, p->n, p->old, &t); }"), 0),
        (freeze_hits("void f(N3Page* p) { VirtualProtect(p->at, p->n, PAGE_READWRITE, &t); }"), 1),
        (freeze_hits("void f() { VirtualProtect(mine, 4096, PAGE_EXECUTE_READ, &o); log(\"VirtualProtect failed\"); }"), 0),
        (freeze_hits('void f() { auto MiniDumpWriteDump = (M)GetProcAddress(d, "MiniDumpWriteDump"); MiniDumpWriteDump(p, 1); }'), 1),
        (freeze_hits('void f() { auto MiniDumpWriteDump = (M)GetProcAddress(d, "MiniDumpWriteDump"); FreezeGuard g(9); if (!g) return; MiniDumpWriteDump(p, 1); }'), 0),
        (freeze_hits('void f() { if (auto fn = (M)GetProcAddress(d, "MiniDumpWriteDump")) fn(p, 1); }'), 1),
        (freeze_hits("void f() { FreezeGuard g; if (!g) return; log(\"}\"); c = '}'; SuspendThread(h); }"), 0),
    ]
    want += unit_exits()
    return [f"unit case {i}: {len(got)} hits, want {n}" for i, (got, n) in enumerate(want, 1) if len(got) != n]


CHECKS = {"private": check_private, "vendor": check_vendor, "calc": check_calc, "rva": check_rva, "log": check_log, "freeze": check_freeze, "exits": check_exits}


def main(argv):
    staged = "--staged" in argv
    argv = [a for a in argv if a != "--staged"]
    if any(a not in CHECKS for a in argv):
        print(__doc__)
        return 2
    bad = unit()
    for b in bad:
        print("FAIL", b)
    files = tracked()
    if staged:
        r = subprocess.run(["git", "diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"], cwd=ROOT, capture_output=True, check=True)
        changed = [f for f in r.stdout.decode("utf-8").split("\0") if f and (ROOT / f).is_file()]
    for name in argv or CHECKS:
        hits = CHECKS[name](changed if staged and name in ("private", "vendor") else files)
        bad += hits
        for h in hits[:60]:
            print(f"FAIL {name}: {h}")
        print(f"{name}: {len(hits)} hit(s)")
    print("test_rules: OK" if not bad else f"test_rules: {len(bad)} failure(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

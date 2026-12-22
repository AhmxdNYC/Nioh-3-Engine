r"""test_rules.py - user rules 5, 6, 8 and 9, and one freezer at a time, as build checks (docs/handoff-228/USER-RULES.md). Reads tracked files, builds nothing.

    py -I tools\fastrel\tests\test_rules.py              all checks; exit 1 on any hit
    py -I tools\fastrel\tests\test_rules.py private ...  only the named ones: private, vendor, calc, rva, freeze
    ... --staged                                         private and vendor look only at the files being committed (tools/hooks/pre-commit)

private  no player data in any tracked text file: a real Steam id (made-up ones have a run of zeros or 012345678), a user folder
         (C:\Users\<name>, /home/<name>) or a mail address outside tests, the name of whoever runs this check, a webhook or token.
vendor   shipped mod code that compares a graphics vendor id says why on that line: "vendor-fact: <reason>" (a fact about the game
         or the hardware). Naming a vendor for a log line (return "NVIDIA") is fine.
calc     every *_calc.h is compiled by a test (reached from a file in a tests/ folder through #include) and stays under CALC_MAX lines.
rva      no fixed game address in any mod: tools/check_fixed_rvas.py finds nothing that is not resolved by byte pattern.
freeze   shipped code suspends another thread, or changes the protection of a page of the game, only while it holds the guard of
         mod/shared/freeze_guard.h and has checked that it got it. Two modules that suspend threads at the same time can stop each
         other for good; two that unlock one page lock it again under each other (access violation). A helper takes the guard as
         a parameter (const FreezeGuard&). MiniDumpWriteDump suspends every thread too: it keeps its name, so the check sees the
         call. Sealing a page (PAGE_EXECUTE_READ, no WRITE) is free: that is a page of one's own. There is no list of exceptions.
Unit cases for the matchers run first, so a check that stopped seeing anything fails too.
"""
import collections
import getpass
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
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


def check_rva(_files):
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "check_fixed_rvas.py")], cwd=ROOT, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if r.returncode == 0:
        return []
    return [l.strip() for l in r.stdout.split("\n") if re.search(r"\b(RAW|UNLST)\b +(literal|const|table|helper)", l)] or [r.stdout[-500:] + r.stderr[-500:]]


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
    return [f"unit case {i}: {len(got)} hits, want {n}" for i, (got, n) in enumerate(want, 1) if len(got) != n]


CHECKS = {"private": check_private, "vendor": check_vendor, "calc": check_calc, "rva": check_rva, "freeze": check_freeze}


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

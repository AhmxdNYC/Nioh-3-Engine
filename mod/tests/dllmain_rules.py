"""What every DLL may do in its DllMain, read from the source, with everything it calls there.

Windows and Wine hold the loader lock during a DllMain. Whatever waits there for another thread can wait forever, because that thread
may need the same lock: to start, to load a DLL and, on Wine / Proton, for a mere GetModuleHandle. The game then hangs before its window
(Training's DllMain called the Trips tool, whose worker had one of its locks). So in a DllMain, directly or through a function:
  - no wait and no Sleep, no LoadLibrary / FreeLibrary, no window, no COM
  - no call into another module of ours: no service, no Core table, no tool. The mod's own thread or Nioh3Mod_Init does that.
Its own locks are fine as long as no thread asks the loader under them: the second check goes over every lock a DllMain takes.
Test of the hang itself: tools/reports/tests/skip_loader_lock_test.c.
"""
import re
import sys
from pathlib import Path

MOD = Path(__file__).resolve().parents[1]
sys.stdout.reconfigure(encoding="utf-8", errors="replace")

WAIT = (r"WaitFor(?:Single|Multiple)Objects?(?:Ex)?|WaitOnAddress|SleepConditionVariable\w+|MsgWaitFor\w+|Sleep(?:Ex)?|(?:Load|Free)Library\w*|SendMessage\w*|"
        r"CreateWindow\w*|CoInitialize\w*|CoCreateInstance|ShellExecute\w*|CreateProcess\w*|TerminateThread")
OTHER = r"svc_\w+|tick_add|hook_claim|N3Tool\w+|N3SvcGet|N3Mod[AW]|Nioh3Core_GetApi|N3Abort_Install|TripsHostApi|CoreTable"
LOADER = r"GetModuleHandle\w*|GetModuleFileName\w*|GetProcAddress|LoadLibrary\w*|FreeLibrary\w*|CreateThread|N3P_Engine\w+|N3Mod[AW]"
LOCK = re.compile(r"\b(?:AcquireSRWLock(?:Exclusive|Shared)|EnterCriticalSection)\s*\(\s*&?\s*([\w.>\-]+)\s*\)")
FREE = r"\b(?:ReleaseSRWLock(?:Exclusive|Shared)|LeaveCriticalSection)\s*\(\s*&?\s*%s\s*\)"
CALL = re.compile(r"\b(?:(\w+)::)?([A-Za-z_]\w*)\s*\(")
DEFN = re.compile(r"^(?![#\s/}])[^;{}=\n]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{", re.M)
SKIP_DIRS = {"tests", "build", "third_party", "__pycache__", "plug"}

# (function, call) that is right where it is, with the reason.
DLLMAIN_OK = {
    ("N3P_Get", "Sleep"): "waits for another thread of the same DLL, and none runs before its DllMain is done",
    ("append_engine_log", "Sleep"): "at most 25 x 2 ms while the log file is busy, no thread is waited for",
}


def strip(text):
    """Comments and the inside of strings away, line numbers kept."""
    def blank(m):
        s = m.group(0)
        return '""' if s[0] == '"' else "''" if s[0] == "'" else "\n" * s.count("\n")
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'', blank, text, flags=re.S)


def body_at(text, brace):
    depth = 0
    for m in re.compile(r"[{}]").finditer(text, brace):
        depth += 1 if m.group() == "{" else -1
        if not depth:
            return text[brace:m.end()]
    return text[brace:]


class Source:
    def __init__(self, files):
        self.defs = {}
        self.mains = []
        self.spaces = {}
        for path, raw in files:
            text = strip(raw)
            self.spaces[path] = set(re.findall(r"\bnamespace\s+(\w+)", text))
            for m in DEFN.finditer(text):
                name = m.group(1)
                if name in ("if", "for", "while", "switch", "namespace", "__attribute__", "__declspec"):
                    continue
                item = (path, body_at(text, m.end() - 1))
                if name == "DllMain":
                    self.mains.append(item)
                else:
                    self.defs.setdefault(name, []).append(item)

    def find(self, name, user, space=""):
        """The definitions a file can mean: its own folder's (or a parent's), else the shared ones. Training's code is in two folders."""
        have = self.defs.get(name, [])
        if space:
            have = [d for d in have if space in self.spaces[d[0]]]
        near = [d for d in have if d[0].split("/")[:-1] == user.split("/")[:-1]]
        if near:
            return near
        top = [d for d in have if d[0].split("/")[:1 + (user.startswith("tools/"))] == user.split("/")[:1 + (user.startswith("tools/"))]]
        return top or [d for d in have if d[0].split("/")[0] in ("common", "shared")]

    def bodies(self, path, body):
        seen, todo = [], [(path, body)]
        while todo:
            at, text = todo.pop()
            seen.append((at, text))
            for space, name in sorted({m.groups("") for m in CALL.finditer(text)}):
                todo += [d for d in self.find(name, at, space) if d not in seen and d not in todo]
        return seen

    def reach(self, path, body, wanted, ok, own=None):
        """Every wanted call from this body, through all functions we have: (chain, call)."""
        out, seen, todo = [], set(), [(path, body, [own] if own else [])]
        want = re.compile(rf"\b({wanted})\s*\(")
        while todo:
            at, text, chain = todo.pop()
            for m in want.finditer(text):
                if (chain[-1] if chain else "DllMain", m.group(1)) not in ok:
                    out.append((chain, m.group(1)))
            for space, name in sorted({m.groups("") for m in CALL.finditer(text)}):
                for d in self.find(name, at, space):
                    if d not in seen:
                        seen.add(d)
                        todo.append((*d, chain + [name]))
        return out


def attach(body):
    """The part for DLL_PROCESS_DETACH is another matter: the other threads are gone by then."""
    m = re.search(r"\belse\s+if\s*\([^{]*DETACH[^{]*\)\s*\{", body)
    body = body.replace(body_at(body, m.end() - 1), "{}") if m else body
    return re.sub(r"if\s*\(reason == DLL_PROCESS_DETACH[^;]*;", "", body)


def dllmain_faults(src):
    return [f"{p}: DllMain{''.join(' -> ' + c for c in chain)} -> {call}"
            for p, body in src.mains for chain, call in src.reach(p, attach(body), WAIT + "|" + OTHER, DLLMAIN_OK)]


def main_locks(src):
    """The locks a DllMain takes itself or through a function (with the file they are taken in)."""
    out = set()
    for path, body in src.mains:
        for at, text in src.bodies(path, attach(body)):
            out |= {(at, m.group(1)) for m in LOCK.finditer(text)}
    return out


def lock_faults(src):
    out, taken = [], main_locks(src)
    for name, items in src.defs.items():
        for path, body in items:
            for m in LOCK.finditer(body):
                if (path, m.group(1)) not in taken:
                    continue
                rest = body[m.end():]
                end = re.search(FREE % re.escape(m.group(1)), rest)
                held = rest[:end.start()] if end else rest
                for chain, call in src.reach(path, held, LOADER, {}, name):
                    out.append(f"{path}: {name} holds {m.group(1)}{''.join(' -> ' + c for c in chain[1:])} -> {call}")
    return sorted(set(out))


def self_test():
    def one(text, more=()):
        return Source([("a/a.c", text), *more])
    bad = one("static void Bind(void) { x->svc_get(1); }\nBOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {\n if (reason) { Bind(); }\n}\n")
    assert dllmain_faults(bad) == ["a/a.c: DllMain -> Bind -> svc_get"], dllmain_faults(bad)
    good = one("static DWORD WINAPI Go(void* p) {\n Sleep(1);\n}\nBOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {\n CreateThread(0, 0, Go, 0, 0, 0); // Sleep(1)\n}\n")
    assert good.mains and not dllmain_faults(good)
    mainf = "BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {\n Note();\n}\n"
    assert not lock_faults(one("static void Note(void) {\n AcquireSRWLockExclusive(&g.lock);\n Path();\n ReleaseSRWLockExclusive(&g.lock);\n}\n", [("shared/p.h", "static void Path(void) { GetModuleHandleExW(1, 2, 3); }\n")]))
    lock = mainf + "static void Note(void) {\n AcquireSRWLockExclusive(&g.lock);\n Path();\n ReleaseSRWLockExclusive(&g.lock);\n}\n"
    assert lock_faults(one(lock, [("shared/p.h", "static void Path(void) { GetModuleHandleExW(1, 2, 3); }\n")])) == ["a/a.c: Note holds g.lock -> Path -> GetModuleHandleExW"]
    assert not lock_faults(one(mainf + "static void Note(void) {\n Path();\n AcquireSRWLockExclusive(&g.lock);\n ReleaseSRWLockExclusive(&g.lock);\n Path();\n}\n", [("shared/p.h", "static void Path(void) { GetModuleHandleExW(1, 2, 3); }\n")]))


def main():
    self_test()
    files = []
    for p in sorted(MOD.rglob("*")):
        rel = p.relative_to(MOD)
        if p.suffix in (".c", ".cpp", ".h", ".hpp", ".inc") and not SKIP_DIRS & set(rel.parts[:-1]) and p.is_file():
            files.append((rel.as_posix(), p.read_text(encoding="utf-8", errors="replace")))
    src = Source(files)
    faults = dllmain_faults(src) + lock_faults(src)
    if len(src.mains) < 30:
        faults.append(f"only {len(src.mains)} DllMains found: the check does not read the sources right")
    print("\n".join(faults))
    print(f"{'FAIL' if faults else 'PASS'}: dllmain_rules ({len(src.mains)} DLLs, {len(faults)} faults)")
    return bool(faults)


if __name__ == "__main__":
    sys.exit(main())

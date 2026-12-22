r"""abi_lock.py - field lock for the tool service ABIs (tools plan 4.1 / G2, tools/README-tools.md).

    py -I tools\abi_lock.py --check     exit 1 when a locked ABI changed in a way that breaks a built user
    py -I tools\abi_lock.py --update    record every ABI struct as it is now into tools\abi_lock.json

Locked headers: every mod/shared/abi/*.h, plus the Core table mod/n3engine/src/core_api.h. For each struct (typedef struct X {..} /
struct X {..}) the lock keeps its fields in order with their types, and the header's *_VERSION macros.
Rules (--check): a locked field may never be removed, renamed, retyped or moved; fields may only be appended, and an append
needs a *_VERSION macro of that header to go up; a version never goes down; a locked struct never disappears; a struct or
header that is not in the lock fails until --update records it (in the same commit as the header).
Parsing is textual (comments stripped, declarations split at ';' and top-level ','), so keep ABI structs plain C: fixed-width
ints, pointers, function pointers, fixed arrays.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK = ROOT / "tools" / "abi_lock.json"
EXTRA = ("mod/n3engine/src/core_api.h",)

STRUCT_RX = re.compile(r"\b(?:typedef\s+)?struct\s+(\w+)\s*\{", re.S)
VER_RX = re.compile(r"^\s*#\s*define\s+(\w+_VERSION)\s+\(?\s*(\d+)[uU]?\s*\)?\s*$", re.M)


def strip_comments(t: str) -> str:
    t = re.sub(r"/\*.*?\*/", " ", t, flags=re.S)
    return re.sub(r"//[^\n]*", " ", t)


def split_top(s: str, sep: str) -> list:
    out, depth, cur = [], 0, []
    for ch in s:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == sep and depth == 0:
            out.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
    out.append("".join(cur))
    return out


def norm(s: str) -> str:
    s = re.sub(r"\s+", " ", s).strip()
    s = re.sub(r"\s*([*(),\[\]])\s*", r"\1", s)
    return s


KW = {"int", "char", "long", "short", "unsigned", "signed", "void", "float", "double", "const", "volatile"}


def params_no_names(args: str) -> str:
    """'(const char*key,int a,void(*cb)(void*ctx,int n))' -> '(const char*,int,void(*)(void*,int))': parameter names are not ABI"""
    inner = args[1:-1]
    out = []
    for prm in split_top(inner, ","):
        prm = prm.strip()
        fm = re.match(r"^(.*?)\(\*\w*\)(\(.*\))$", prm)
        if fm:
            out.append(f"{fm[1]}(*){params_no_names(fm[2])}")
            continue
        m = re.match(r"^(.*[\w*\s\]])\b(\w+)((?:\[[^\]]*\])*)$", prm)
        if m and m[1].strip() and m[2] not in KW and not re.fullmatch(r"(?:const|volatile|struct|enum)\s*", m[1].strip() + " "):
            prm = m[1].strip() + m[3]
        out.append(norm(prm))
    return "(" + ",".join(out) + ")"


def decl_fields(decl: str) -> list:
    """[(name, type)] for one declaration (several declarators share the base type)"""
    decl = norm(decl)
    if not decl:
        return []
    m = re.match(r"^(.*?)\(\*(\w+)\)(\(.*\))$", decl)  # function pointer
    if m:
        return [(m[2], f"{m[1]}(*){params_no_names(m[3])}")]
    parts = split_top(decl, ",")
    m = re.match(r"^(.*?)([*\s]*)(\w+)((?:\[[^\]]*\])*)$", parts[0])
    if not m:
        return [("?" + decl, decl)]
    base = m[1].strip()
    out = [(m[3], norm(f"{base}{m[2].strip()}{m[4]}"))]
    for p in parts[1:]:
        q = re.match(r"^([*\s]*)(\w+)((?:\[[^\]]*\])*)$", p.strip())
        out.append((q[2], norm(f"{base}{q[1].strip()}{q[3]}")) if q else ("?" + p, p))
    return out


def parse(text: str) -> dict:
    """{"versions": {macro: int}, "structs": {name: [[field, type], ...]}}"""
    t = strip_comments(text)
    structs = {}
    for m in STRUCT_RX.finditer(t):
        i, depth = m.end(), 1
        while i < len(t) and depth:
            depth += {"{": 1, "}": -1}.get(t[i], 0)
            i += 1
        body = t[m.end():i - 1]
        fields = []
        for d in split_top(body, ";"):
            fields += [[n, ty] for n, ty in decl_fields(d)]
        structs[m[1]] = fields
    return {"versions": {k: int(v) for k, v in VER_RX.findall(t)}, "structs": structs}


def headers() -> list:
    hs = sorted(p.relative_to(ROOT).as_posix() for p in (ROOT / "mod" / "shared" / "abi").glob("*.h"))
    return hs + [h for h in EXTRA if (ROOT / h).is_file()]


def current() -> dict:
    return {h: parse((ROOT / h).read_text(encoding="utf-8", errors="replace")) for h in headers()}


def compare(lock: dict, cur: dict) -> list:
    errs = []
    for h, L in lock.items():
        if h.startswith("_"):
            continue
        C = cur.get(h)
        if C is None:
            errs.append(f"{h}: locked ABI header is gone (a published ABI never disappears; keep it or rename the service)")
            continue
        for k, v in L.get("versions", {}).items():
            if k not in C["versions"]:
                errs.append(f"{h}: version macro {k} removed")
            elif C["versions"][k] < v:
                errs.append(f"{h}: {k} went down ({v} -> {C['versions'][k]})")
        bumped = any(C["versions"].get(k, v) > v for k, v in L.get("versions", {}).items())
        for s, lf in L.get("structs", {}).items():
            cf = C["structs"].get(s)
            if cf is None:
                errs.append(f"{h}: locked struct {s} is gone")
                continue
            for i, (n, ty) in enumerate(lf):
                if i >= len(cf):
                    errs.append(f"{h}: {s}.{n} (field {i}) removed")
                    break
                if cf[i] != [n, ty]:
                    errs.append(f"{h}: {s} field {i} was '{ty} {n}', now '{cf[i][1]} {cf[i][0]}' (fields are append-only)")
                    break
            else:
                if len(cf) > len(lf) and not bumped:
                    errs.append(f"{h}: {s} gained {len(cf) - len(lf)} field(s) ({', '.join(n for n, _ in cf[len(lf):])}) without a "
                                f"*_VERSION bump")
                elif len(cf) > len(lf):
                    errs.append(f"{h}: {s} appended {', '.join(n for n, _ in cf[len(lf):])} (version bumped): run "
                                f"py -I tools/abi_lock.py --update in this commit")
        for s in C["structs"]:
            if s not in L.get("structs", {}):
                errs.append(f"{h}: struct {s} is not locked: run py -I tools/abi_lock.py --update in this commit")
        if not L.get("structs") and not C["structs"]:
            continue
    for h in cur:
        if h not in lock:
            errs.append(f"{h}: ABI header is not locked: run py -I tools/abi_lock.py --update in this commit")
    return errs


def main(argv) -> int:
    cur = current()
    if "--update" in argv:
        old = json.loads(LOCK.read_text(encoding="utf-8")) if LOCK.is_file() else {}
        bad = [e for e in compare(old, cur) if "run py -I tools/abi_lock.py --update" not in e]
        if bad:
            for e in bad:
                print("REFUSED " + e)
            print("abi_lock: not updated (a locked field changed; a breaking change takes a new service name)")
            return 1
        cur["_comment"] = "tools/abi_lock.py: ABI fields in order with types, and *_VERSION macros. Append only."
        LOCK.write_text(json.dumps(cur, indent=1, sort_keys=True) + "\n", encoding="utf-8", newline="\n")
        print(f"abi_lock.json written: {len(cur) - 1} headers, {sum(len(v['structs']) for k, v in cur.items() if not k.startswith('_'))} structs")
        return 0
    lock = json.loads(LOCK.read_text(encoding="utf-8")) if LOCK.is_file() else {}
    errs = compare(lock, cur)
    for e in errs:
        print("FAIL " + e)
    print(f"abi_lock: {len(cur)} headers, " + ("OK" if not errs else f"{len(errs)} failures"))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

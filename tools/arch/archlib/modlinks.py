"""modlinks.py - no mod may use another mod directly unless the project owner said yes to that one link.

The yes is an entry in tools/arch/mod_links.json, and the commit that adds it needs a User-approved line (ask.py). Two lists:
  approved         one entry per link, with the date and the owner's own words
  not_yet_decided  the links that were there when this rule started. Nobody approved them; the list only gets shorter
An entry is one link: its kind, both ends and its name, compared letter for letter. There are no wildcards; a * in a name is a * that the
scan itself put there. An entry whose link is gone is a problem too, so that no old yes waits for a new link.

Not looked at here: a link to a tool or to Core, two mods at one game address (kind hook: nobody uses anybody), and a lookup whose target is only
known at run time (the summary line counts those).
"""
import collections
import json
import re

FILE = "tools/arch/mod_links.json"
APPROVED, OPEN = "approved", "not_yet_decided"
FIELDS = ("from", "to", "kind", "name")
NOT_DIRECT = ("hook",)
WHY = "a mod may not use another mod directly, also not when the link is declared: the project owner has not said yes to this link"
FIX = "let a shared tool offer it and have both mods use the tool (Uses=), or ask the project owner (" + FILE + ")"
AI = "If you are an AI: stop here. Do not approve this yourself and do not work around it. Ask your human, show them this link, and wait for their answer."


def key(e):
    return tuple(e[f] for f in ("kind", "from", "to", "name"))


def entry(x, **more):
    """the entry of a link, as one line for the file"""
    return json.dumps({**{f: x[f] for f in FIELDS}, **more}, ensure_ascii=False)


def read(text):
    """({key: (list, entry)}, [what is wrong with the file: (entry or {}, text)])"""
    try:
        d = json.loads(text)
        lists = [(n, d.get(n, [])) for n in (APPROVED, OPEN)]
        if set(d) - {"_about", APPROVED, OPEN} or not all(isinstance(xs, list) for _, xs in lists):
            raise ValueError(f"it holds two lists, {APPROVED} and {OPEN}, and nothing else")
    except (ValueError, AttributeError) as e:
        return {}, [({}, f"the file cannot be read, so no link is approved: {e}")]
    out, bad = {}, []
    for n, xs in lists:
        for e in xs:
            want = set(FIELDS) | ({"date", "words"} if n == APPROVED else set())
            if not isinstance(e, dict) or set(e) != want or not all(isinstance(v, str) and v.strip() for v in e.values()):
                bad.append((e if isinstance(e, dict) else {}, f"an entry in {n} has exactly these fields, none empty: {', '.join(sorted(want))}"))
            elif n == APPROVED and not re.fullmatch(r"20\d\d-[01]\d-[0-3]\d", e["date"]):
                bad.append((e, "the date is written YYYY-MM-DD"))
            elif n == APPROVED and e["words"].lstrip().startswith("<"):
                bad.append((e, "words holds what the project owner really said"))
            elif key(e) in out:
                bad.append((e, "the link is listed twice"))
            else:
                out[key(e)] = (n, e)
    return out, bad


def direct(links, modules):
    """[link] where one mod uses another, in any form. Engine Fix's extra DLLs count as Engine Fix"""
    whole = {k: m["part_of"] or k for k, m in modules.items() if m["role"] == "mod"}
    return [x for x in links if x["kind"] not in NOT_DIRECT and whole.get(x["from"]) and whole.get(x["to"]) and whole[x["from"]] != whole[x["to"]]]


def gate(links, modules, text, make):
    """marks every link in links (state "blocked", or mark = its list) and returns the problems of the file itself, made with make (engine.link)"""
    known, wrong = read(text) if text.strip() else ({}, [])
    seen = set()
    for x in direct(links, modules):
        k = x.key
        seen.add(k)
        if k in known:
            x["yes"] = known[k][0]
        elif x["state"] in ("declared", "odd"):
            x.update(state="blocked", why=WHY, fix=FIX)
    line = lambda e: next((n for n, ln in enumerate(text.splitlines(), 1) if e and all(json.dumps(e.get(f, ""), ensure_ascii=False) in ln for f in FIELDS)), 1)
    out = [make("approval", str(e.get("from", "")), str(e.get("to", "")), str(e.get("name", "")) or FILE, FILE, line(e), "broken", why, "correct the entry") for e, why in wrong]
    for k, (n, e) in known.items():
        if k not in seen:
            out.append(make("approval", e["from"], e["to"], e["name"], FILE, line(e), "broken", f"an entry in {n} for a link that is not in the code",
                            "delete the entry: py -I tools/arch/arch.py approvals --drop-gone"))
            out[-1]["gone"] = True
    return out


def drop(text, links):
    """the file without the entries of these problems; the other lines stay as they are"""
    gone = {(x["from"], x["to"], x["name"]) for x in links if x.get("gone")}
    d = json.loads(text)
    live = {key(x) for x in links if x["kind"] != "approval"}
    for n in (APPROVED, OPEN):
        d[n] = [e for e in d.get(n, []) if key(e) in live or (e["from"], e["to"], e["name"]) not in gone]
    return write(d)


def write(d):
    """one entry a line, sorted: two branches then rarely change the same line"""
    rows = lambda xs: ",\n".join("  " + json.dumps(e, ensure_ascii=False) for e in sorted(xs, key=lambda e: (e["from"].lower(), e["to"].lower(), e["kind"], e["name"])))
    lists = ",\n".join(f' "{n}": [\n{rows(d[n])}\n ]' if d.get(n) else f' "{n}": []' for n in (APPROVED, OPEN))
    return "{\n" + (f' "_about": {json.dumps(d["_about"], ensure_ascii=False)},\n' if d.get("_about") else "") + lists + "\n}\n"


def summary(cur):
    """the line every check prints, also when nothing is wrong"""
    xs = direct(cur.links, cur.modules)
    if not xs:
        return "Links from one mod to another: none"
    c = collections.Counter("blocked" if x["state"] == "blocked" else "undeclared" if x["state"] == "undeclared" else x.get("yes", "") for x in xs)
    pairs = dict.fromkeys(f"{x['from']} -> {x['to']}" for x in sorted(xs, key=lambda x: (x["state"] not in ("blocked", "undeclared"), x["from"].lower(), x["to"].lower())))
    mods = {k for k, m in cur.modules.items() if m["role"] == "mod"}
    dark = sum(x["state"] == "unresolved" and not x["to"] and x["from"] in mods and x["kind"] in ("ctx", "service", "dll", "export") for x in cur.links)
    return (f"Links from one mod to another: {len(xs)} ({c['blocked'] + c['undeclared']} blocked, {c[APPROVED]} approved, {c[OPEN]} old and not yet decided): {', '.join(pairs)}"
            + (f". Not known: {dark} lookups in mods whose target is only decided at run time" if dark else ""))

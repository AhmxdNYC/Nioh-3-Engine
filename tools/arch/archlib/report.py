"""report.py - the words for a link, what is new since a commit, the health line and `explain`. Every front end uses these."""
import collections

from . import modlinks
from .ask import STOP
from .engine import KINDS, PROBLEM

SHARED = "(shared code)"  # the start of a link that shared code makes for several modules: x["mods"] has them
ORDER = {"undeclared": 0, "blocked": 0, "broken": 1, "unresolved": 3, "odd": 4, "offered": 5, "declared": 6}


def end(x, side):
    n = x[side]
    if n and n != SHARED:
        return n.replace("feature:", "")
    if x["state"] == "unresolved" and side == "from" and x.get("mods"):
        return ", ".join(x["mods"])
    return {"broken": "(nobody)", "odd": "(nobody)", "offered": "(other modders)", "undeclared": "(nothing)"}.get(x["state"], "(unknown)")


def what(x):
    return f"{end(x, 'from')} -> {end(x, 'to')} ({KINDS[x['kind']]}: {x['name']})"


def message(x, new=False):
    """one line an editor's problem matcher can read: file:line: warning|note: text"""
    bad = x["state"] in PROBLEM
    head = {"undeclared": "UNDECLARED link", "blocked": "BLOCKED link", "broken": "link with a missing end", "unresolved": "link that cannot be resolved from the source",
            "odd": "odd link", "offered": "offered to others", "declared": "link"}[x["state"]]
    s = f"{x['file'] or '?'}:{max(1, x['line'])}: {'warning' if bad else 'note'}: {'NEW ' if new else ''}{head}: {what(x)}: {x['why']}"
    if x["fix"] and (bad or x["state"] == "odd"):
        s += f". Fix: {x['fix']}"
    return s


def stop(links, cur):
    """the lines above undeclared and blocked links: what they are, why they are stopped, and what has to be asked. None for a link to a tool: Uses= needs no question"""
    xs = [x for x in links if x["state"] in ("undeclared", "blocked") and cur.modules.get(x["to"], {}).get("role") != "tool"]
    if not xs:
        return []
    by = collections.defaultdict(dict)
    for x in xs:
        by[(end(x, "from"), end(x, "to"))][f"{KINDS[x['kind']]} {x['name']}"] = 1
    out = [STOP]
    for (a, b), what_ in by.items():
        out.append(f'  Ask the user: "{a} wants to use something from {b} ({", ".join(list(what_)[:4])}{", ..." if len(what_) > 4 else ""}), because <why>. May it?"')
    direct = {id(x) for x in modlinks.direct(xs, cur.modules)}
    mods = [x for x in xs if id(x) in direct]
    for x in mods:
        out.append(f"  Blocked: {what(x)}, at {x['file']}:{x['line']}")
    if mods:
        out += ["  Why: mods work alone. One mod may not use another one directly in any form, also not when the link is declared, until the project owner",
                "       has said yes to exactly this link. Otherwise every new mod quietly ties itself to an old one.",
                "  Without a question: a shared tool (mod/tools, Tool=1) offers what both need, and each mod names the tool in Uses=. Or take the link out.",
                "  " + modlinks.AI,
                f"  After a yes of the project owner: declare the link, put this line into \"{modlinks.APPROVED}\" in {modlinks.FILE} with the date and their own words,",
                "  and commit it with the line User-approved: <what they said>"]
        out += [f"    {modlinks.entry(x, date='<YYYY-MM-DD>', words='<what the project owner said>')}" for x in mods]
        return out
    return out + ["  Taking the link out needs no question. Declaring it does."]


def news(cur, base):
    """(added, gone) between two snapshots. A link is its kind, both ends and its name; moving the line is not a new link, losing
    its declaration is."""
    now, old = cur.by_key(), base.by_key()
    added = [x for k, x in now.items() if k not in old or (x["state"] in PROBLEM and old[k]["state"] not in PROBLEM)]
    gone = [x for k, x in old.items() if k not in now]
    added.sort(key=lambda x: (ORDER[x["state"]], x["from"].lower(), x["file"], x["line"]))
    return added, gone


def problems(cur, added=()):
    """what `check` fails on: every problem there is, plus those of a comparison that are not in this snapshot"""
    keys = {x.key for x in cur.problems()}
    return cur.problems() + [x for x in added if x["state"] in PROBLEM and x.key not in keys]


def count(links):
    c = collections.Counter(x["state"] for x in links)
    return c


def plural(n, word):
    return f"{n} {word}{'' if n == 1 else 's'}"


def health(cur, added=(), base=""):
    c, bad = count(cur.links), len(problems(cur, added))
    since = f"; {len(added)} new since {base}" if base else ""
    if bad:
        parts = [f"{c[s]} {t}" for s, t in (("undeclared", "undeclared"), ("blocked", "from mod to mod without the owner's yes"), ("broken", "with a missing end")) if c[s]]
        return f"{plural(bad, 'problem')} in {len(cur.links)} links ({', '.join(parts)}){since}"
    return f"No undeclared or blocked links. {len(cur.links)} links checked{since}"


def new_lines(added, base, cur, limit=40):
    """what the guards, the hook and fastrel print"""
    if not added:
        return [f"links added since {base}: none"]
    bad = [x for x in added if x["state"] in PROBLEM]
    out = stop(bad, cur) + [f"links added since {base}: {len(added)}" + (f", {len(bad)} of them a problem" if bad else ", no problem")]
    out += ["  " + message(x, True) for x in bad]
    rest = [x for x in added if x["state"] not in PROBLEM]
    out += ["  " + message(x, True) for x in rest[:limit]]
    if len(rest) > limit:
        out.append(f"  ... and {len(rest) - limit} more without a problem (py -I tools/arch/arch.py diff {base})")
    return out


# ---------------------------------------------------------------- mod to mod
def mod_links(cur):
    """[(mod, mod, link)] where both ends are mods. Not here: Core, tools (the menu that draws a mod's page is one) and shared code.
    A part of a mod (Engine Fix's DLLs) counts as that mod."""
    whole = {k: m["part_of"] or k for k, m in cur.modules.items() if m["role"] == "mod"}
    out = []
    for x in cur.links:
        a, b = whole.get(x["from"]), whole.get(x["to"])
        if not a or not b or a == b or x["kind"] == "approval":
            continue
        out.append((a, b, x))
    return out


GROUPS = {"problem": "Problems", "combo": "Declared combos", "other": "Linked without a combo"}


def mod_pairs(cur):
    """one entry per pair of mods: {a, b, group (GROUPS), gives: [what the player gets, from Combo=], bad, links}; problems first"""
    by = collections.defaultdict(list)
    for a, b, x in mod_links(cur):
        by[tuple(sorted((a, b), key=str.lower))].append(x)
    out = []
    for (a, b), xs in by.items():
        xs.sort(key=lambda x: (ORDER[x["state"]], x["kind"], x["file"], x["line"]))
        combos = [x for x in xs if x["kind"] == "manifest" and x["name"].startswith("Combo=")]
        bad = sum(x["state"] in PROBLEM for x in xs)
        gives = [x["gives"] for x in combos if x.get("gives")]
        out.append(dict(a=a, b=b, group="problem" if bad else "combo" if combos else "other", combo=bool(combos), gives=gives, bad=bad, links=xs))
    out.sort(key=lambda p: (list(GROUPS).index(p["group"]), -p["bad"], p["a"].lower(), p["b"].lower()))
    return out


def mods_line(pairs):
    n = collections.Counter(p["group"] for p in pairs)
    bad = sum(p["bad"] for p in pairs)
    if bad:
        return f"{plural(bad, 'problem')} between mods, in {plural(n['problem'], 'pair')}"
    rest = f"; {plural(n['other'], 'pair')} linked without a combo" if n["other"] else ""
    return f"No problems between mods. {plural(n['combo'], 'declared combo')}{rest}"


# ---------------------------------------------------------------- explain
def find(cur, name):
    low = name.lower()
    for k, m in cur.modules.items():
        if low in (k.lower(), m["title"].lower(), m["folder"].rsplit("/", 1)[-1].lower()):
            return k
    return None


def off_text(kind, links, me, user):
    names = ", ".join(sorted({x["name"] for x in links}))
    at = f"{links[0]['file']}:{links[0]['line']}"
    return {
        "service": f"{user} gets no answer when it asks Core for {names} and has to work without it ({at})",
        "ctx": f"{user} reads its own default for {names} ({at})",
        "page": f"{user} has no {names} to draw: that tab or block is not shown",
        "dll": f"{user}'s lookup of {me}'s DLL finds nothing; the code at {at} has to handle that",
        "export": f"{user} cannot call {names}; the code at {at} has to handle that",
        "switch": f"{user} asks Core whether {me} is on and reads no or no answer ({at})",
        "file": f"{user} still looks for {names}; when the file is not there it needs a default ({at})",
        "source": f"{user} keeps working ({me}'s code is compiled into it), but a change to those files rebuilds {user}",
        "manifest": "",
        "hook": f"{user} keeps its own hook at {names}",
    }.get(kind, "")


def explain(cur, k):
    """[(heading, [(text, link or None)])]"""
    m = cur.modules[k]
    out = []
    mine = [x for x in cur.links if x["from"] == k and x["kind"] != "manifest"]
    users = [x for x in cur.links if x["to"] == k and x["kind"] != "manifest" and x["from"] in cur.modules]
    role = {"core": "the core loader", "tool": "a tool: hidden, always loaded, has no switch", "mod": "a mod" + (f" ({m['category']})" if m["category"] else "")}[m["role"]]
    out.append((f"{m['title']} ({k})", [(f"{role}; source in {m['folder']}" + (f", manifest {m['manifest']}" if m["manifest"] else ", no manifest.ini"), None)]
                + ([(m["about"], None)] if m["about"] else [])))

    def rows(links, side):
        got = []
        by = collections.defaultdict(list)
        for x in links:
            by[(x[side], x["kind"], x["state"])].append(x)
        for (o, kind, state), xs in sorted(by.items(), key=lambda i: (i[0][0].lower(), i[0][1])):
            names = sorted({x["name"] for x in xs})
            mark = "" if state == "declared" else f" [{state}]"
            many = f", {len(names)} of them at {len(xs)} places" if kind in ("dll", "export") and len(xs) > 1 else ""
            got.append((f"{o or end(xs[0], side)}: {KINDS[kind]}{many}: {', '.join(names[:6])}{' ...' if len(names) > 6 else ''}{mark}", xs[0]))
        return got
    out.append(("What it needs", rows([x for x in mine if x["to"] or x["state"] == "broken"], "to") or [("nothing from another module", None)]))
    out.append(("What needs it", rows(users, "from") or [("nothing", None)]))
    off = []
    if m["role"] == "core":
        off.append(("Nothing loads without it.", None))
    by = collections.defaultdict(list)
    for x in users:
        by[(x["from"], x["kind"])].append(x)
    for (u, kind), xs in sorted(by.items(), key=lambda i: (i[0][0].lower(), i[0][1])):
        t = off_text(kind, xs, k, u)
        if t:
            off.append((t, xs[0]))
    for x in cur.links:
        if x["kind"] == "manifest" and x["name"].startswith("Combo=") and k in (x["from"], x["to"]) and x["to"]:
            other = x["to"] if x["from"] == k else x["from"]
            off.append((f"the bonus with {other} goes away: {x['why']}", x))
    title = "What happens when it is off" if m["role"] == "mod" else "What happens when it is missing"
    out.append((title, off or [("nothing changes for any other module", None)]))
    un = [x for x in cur.links if k in (x.get("mods") or [x["from"]]) and x["state"] in ("unresolved", "odd", "broken")]
    if un:
        out.append(("Worth a look", [(f"{x['why']}: {x['name']}", x) for x in un]))
    return out

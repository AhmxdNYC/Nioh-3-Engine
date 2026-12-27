r"""arch.py - the links between the modules of this repo: list them, check them, and hear at once when one appears.

    py -I tools\arch\arch.py links [--mods] [--module M] [--kind K] [--state S] [--json]   every link; --mods: mod to mod only
    py -I tools\arch\arch.py check [--base REF] [--json]                            exit 1 on a problem
    py -I tools\arch\arch.py diff [REF] [--json]                                    links added and removed since REF
    py -I tools\arch\arch.py watch [--base REF] [--no-notify]                       recheck on every save
    py -I tools\arch\arch.py explain MODULE                                         what it needs, what needs it, what if it is off
    py -I tools\arch\arch.py checks [--json]                                        what protects the code, and the last test run
    py -I tools\arch\arch.py approvals [--base REF] [--json]                        what waits for the user's yes, and every yes given; --drop-gone deletes entries of links that are gone
    py -I tools\arch\arch.py snapshot [list | show NAME | compare A B | make]        the architecture of old versions beside today's
    py -I tools\arch\arch.py ui                                                     the same as an app window

On Linux: python3 -I tools/arch/arch.py ... Standard library only. "New" always means compared with git: REF, by default where this
branch left the main branch (docs/engineer/ARCH-TOOL.md says how that is found). Only
`snapshot make` writes to the repo: the data files of the old versions.
"""
import argparse
import collections
import json
import os
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
ROOT = HERE.parents[1]

from archlib import ask, modlinks, report  # noqa: E402
from archlib.engine import KINDS, PROBLEM, Engine  # noqa: E402
from archlib.tree import GitError, git  # noqa: E402

STATES = ("undeclared", "blocked", "broken", "odd", "unresolved", "offered", "declared")


def paint(s, code):
    return f"\x1b[{code}m{s}\x1b[0m" if sys.stdout.isatty() and not os.environ.get("NO_COLOR") else s


def say(x, new=False):
    s = report.message(x, new)
    print(paint(s, "1;31") if x["state"] in PROBLEM else s, flush=True)


def with_base(eng, ref):
    """(links now, base snapshot, its name)"""
    cur = eng.worktree()
    sha, name = eng.repo.base(ref)
    old = eng.scan(eng.repo.ref(sha))
    old.label = name
    return cur, old, name


# ---------------------------------------------------------------- for the guards, fastrel and the hook
def new_since(root, base=None):
    """(links now, added since the base, base name)"""
    cur, old, name = with_base(Engine(root), base)
    return cur, report.news(cur, old)[0], name


def print_new(root, kinds=None):
    """a guard's last lines: the links added since the base branch. Returns the problems among today's links of those kinds."""
    try:
        cur, added, name = new_since(root)
    except GitError as e:  # an exported tree without git: the guard's own verdict stands, only "new" cannot be told
        print(f"links added: not known here ({e})")
        return []
    pick = lambda xs: [x for x in xs if not kinds or x["kind"] in kinds]
    for ln in report.new_lines(pick(added), name, cur):
        print(ln)
    return pick(report.problems(cur, added))


def hook(root):
    """pre-commit: what this commit adds, staged files against HEAD. Refused: any problem in what would be committed, also one
    that was there before or comes with a merged branch. The fix is committable when it leaves none. "New" in a merge is
    only what is in none of the branches it joins."""
    old_hook = ask.installed_hooks(root)
    if old_hook:
        print("\n".join(ask.text(old_hook)))
        return 3
    eng = Engine(root)
    cur = eng.scan(eng.repo.index())
    try:
        old = eng.scan(eng.repo.ref("HEAD"))
    except GitError:
        print("first commit: nothing to compare with")
        return 0
    old.label = name = "HEAD"
    added = report.news(cur, old)[0]
    for sha in eng.repo.merging():
        side = eng.scan(eng.repo.ref(sha))
        side.label = sha[:9]
        name += " and " + side.label
        fresh = {x.key for x in report.news(cur, side)[0]}
        added = [x for x in added if x.key in fresh]
    for ln in report.new_lines(added, name, cur):
        print(ln)
    print(modlinks.summary(cur))
    bad = report.problems(cur, added)
    keys = {x.key for x in added}
    older = [x for x in bad if x.key not in keys]
    if older:
        print(f"{report.plural(len(older), 'older problem')}, not from this commit. It is refused until there is none left:")
        for x in older:
            print("  " + report.message(x))
        for ln in report.stop(older, cur):
            print(ln)
    return 1 if bad else 0


# ---------------------------------------------------------------- commands
def show_mods(cur, xs):
    """links --mods: one block per pair of mods, problems first"""
    keep, group = {id(x) for x in xs}, ""
    pairs = report.mod_pairs(cur)
    print(report.mods_line(pairs))
    print(modlinks.summary(cur))
    for p in pairs:
        links = [x for x in p["links"] if id(x) in keep]
        if not links:
            continue
        if p["group"] != group:
            group = p["group"]
            print("\n" + paint(report.GROUPS[group], "1"))
        name = lambda k: cur.modules[k]["title"]
        print(f"  {name(p['a'])} + {name(p['b'])}: " + ("; ".join(p["gives"]) or ("a combo without a text" if p["combo"] else "no combo declared")))
        for x in links:
            if x["state"] in PROBLEM:
                print("    " + paint(report.message(x), "1;31"))
        rest = collections.Counter(f"{KINDS[x['kind']]}{'' if x['state'] == 'declared' else ' [' + x['state'] + ']'}" for x in links if x["state"] not in PROBLEM and x["kind"] != "manifest")
        if rest:
            print("    " + ", ".join(f"{n} {k}" for k, n in rest.items()))
    return 0


def cmd_links(o):
    eng = Engine(ROOT)
    cur = eng.scan(eng.repo.ref(o.at)) if o.at else eng.worktree()
    xs = cur.links
    if o.module:
        k = report.find(cur, o.module) or o.module
        xs = [x for x in xs if k.lower() in (x["from"].lower(), x["to"].lower())]
    if o.kind:
        xs = [x for x in xs if x["kind"] in o.kind]
    if o.state:
        xs = [x for x in xs if x["state"] in o.state]
    if o.mods:
        ours = {id(x) for _, _, x in report.mod_links(cur)}
        xs = [x for x in xs if id(x) in ours]
    if o.json:
        print(json.dumps(xs, indent=1))
        return 0
    if o.mods:
        return show_mods(cur, xs)
    for x in xs:
        s = f"{x['state']:<10} {x['kind']:<8} {report.end(x, 'from')} -> {report.end(x, 'to')}  {x['name']}  {x['file']}:{x['line']}"
        print(paint(s, "1;31") if x["state"] in PROBLEM else s)
    c = report.count(xs)
    print(f"{len(xs)} links: " + (", ".join(f"{c[s]} {s}" for s in STATES if c[s]) or "none"))
    return 0


def cmd_check(o):
    try:
        cur, old, name = with_base(Engine(ROOT), o.base)
        added = report.news(cur, old)[0]
    except GitError as e:
        print(f"cannot compare with git: {e}", file=sys.stderr)
        return 2
    bad = report.problems(cur, added)
    if o.json:
        print(json.dumps(dict(ok=not bad, base=name, problems=bad, new=added, links=len(cur.links), mods=modlinks.summary(cur)), indent=1))
        return 1 if bad else 0
    new = {x.key for x in added}
    if o.new:
        old_bad, bad = [x for x in bad if x.key not in new], [x for x in bad if x.key in new]
    for ln in report.stop(bad, cur):
        print(paint(ln, "1;31"))
    for x in bad:
        say(x, x.key in new)
    n = [x for x in added if x["state"] not in PROBLEM]
    if n:
        print(f"{report.plural(len(n), 'other new link')} since {name} (arch.py diff lists them)")
    print(report.health(cur, added, name))
    print(modlinks.summary(cur))
    if o.new and old_bad:
        print(f"{report.plural(len(old_bad), 'problem')} {'was' if len(old_bad) == 1 else 'were'} there at {name} already and do not fail this run (arch.py check lists them)")
    return 1 if bad else 0


def cmd_diff(o):
    cur, old, name = with_base(Engine(ROOT), o.ref)
    added, gone = report.news(cur, old)
    if o.json:
        print(json.dumps(dict(base=name, added=added, removed=gone), indent=1))
        return 0
    if o.brief:
        for ln in report.new_lines(added, name, cur):
            print(ln)
        left = len(report.problems(cur, added)) - sum(x["state"] in PROBLEM for x in added)
        print(f"links with a problem from before {name}: {left}" + (" (py -I tools/arch/arch.py check lists them)" if left else ""))
        print(modlinks.summary(cur))
        return 0
    for ln in report.stop(added, cur):
        print(paint(ln, "1;31"))
    for x in added:
        say(x, True)
    for x in gone:
        print(f"- gone: {report.what(x)}, was at {x['file']}:{x['line']}")
    print(f"since {name}: {len(added)} added ({sum(x['state'] in PROBLEM for x in added)} a problem), {len(gone)} removed")
    return 0


def cmd_watch(o):
    from archlib import notify
    from archlib.live import Live
    print("[arch] reading the sources ...", flush=True)
    live = Live(ROOT, o.base)

    def board():
        """every problem of the working tree, for an editor that rebuilds its list from each run (VS Code)"""
        print("[arch] check started", flush=True)
        for ln in report.stop(live.uncommitted(), live.cur):
            print(ln, flush=True)
        for x in report.problems(live.cur, live.uncommitted()):
            print(report.message(x), flush=True)
        print("[arch] check finished", flush=True)
    if o.vscode:
        board()
    else:
        for ln in report.stop(live.uncommitted(), live.cur):
            print(paint(ln, "1;31"), flush=True)
        for x in live.uncommitted():
            say(x, True)
    print(f"[arch] {report.health(live.cur, live.since_base()[0], live.base_name)}. Watching; Ctrl+C stops.", flush=True)
    while True:
        time.sleep(0.25)
        ch = live.step()
        if ch is None:
            continue
        at = time.strftime("%H:%M:%S")
        if ch.error:
            print(f"[arch] {at} cannot check yet: {ch.error}", flush=True)
            continue
        if o.vscode:
            board()
        loud = [x for x in ch.added if x["state"] in PROBLEM]
        stop = report.stop(loud, live.cur)
        for ln in [] if o.vscode else stop:
            print(paint(ln, "1;31"), flush=True)
        for x in ch.added:
            if x in loud:
                print(paint(f"[arch] {at} WARNING: this save made a link that breaks a rule\a", "1;31"), flush=True)
            say(x, True)
        if ch.gone and not ch.added:
            print(f"[arch] {at} {report.plural(len(ch.gone), 'new link')} gone again. {report.health(live.cur)}", flush=True)
        if loud and not o.no_notify:
            notify.send(("Ask the user first: " if stop else "") + f"{report.plural(len(loud), 'link')} without a declaration" if len(loud) > 1 else ("Ask the user first: " if stop else "") + "Undeclared link",
                        f"{report.what(loud[0])}\n{loud[0]['file']}:{loud[0]['line']}")
        elif ch.added and not o.no_notify:
            notify.send("New link", f"{report.what(ch.added[0])}\n{ch.added[0]['file']}:{ch.added[0]['line']}")


def cmd_explain(o):
    cur = Engine(ROOT).worktree()
    k = report.find(cur, o.name)
    if not k:
        print(f"no module called {o.name}. Modules: {', '.join(sorted(cur.modules, key=str.lower))}")
        return 2
    for title, rows in report.explain(cur, k):
        print(paint(title, "1"))
        for text, x in rows:
            print(f"  {text}" + (f"  ({x['file']}:{x['line']})" if x and f"{x['file']}:{x['line']}" not in text else ""))
        print()
    print("Read from the source: what each kind of link promises. The code at the line decides what really happens.")
    return 0


def cmd_checks(o):
    from archlib import checks
    d = checks.collect(ROOT)
    if o.json:
        print(json.dumps(d, indent=1))
        return 0
    print(d["head"])
    print(paint(d["state"], "1;31") if d["bad"] else d["state"])
    print(f"Commit check: {d['hook']}.")
    for g in d["groups"]:
        print("\n" + paint(f"{g['title']} ({len(g['rows'])})", "1"))
        for r in g["rows"]:
            res = checks.result_text(r)
            print(f"  {r['protects'] or 'NO TEXT: add protects beside it in tools/fastrel/suites.json'}")
            print(f"      {r['id']}; {', '.join(r['when'])}; " + (paint(res, "1;31") if r["result"] and r["result"]["bad"] else res))
        if not g["rows"]:
            print("  No check for this yet.")
    print("\n" + paint("Not protected: only a real game run can show this", "1"))
    for x in d["only_in_game"]:
        print("  " + x)
    if d["not_run"]:
        print("\n" + paint("Tests that exist but are not run", "1"))
        for x in d["not_run"]:
            print("  " + x)
    return 0


def cmd_approvals(o):
    """exit 1 while something that needs the user's yes does not have it (guard:ask_user in a test run)"""
    if o.drop_gone:
        p, cur = ROOT / modlinks.FILE, Engine(ROOT).worktree()
        n = sum(bool(x.get("gone")) for x in cur.links)
        if n:
            p.write_text(modlinks.drop(p.read_text(encoding="utf-8"), cur.links), encoding="utf-8", newline="\n")
        print(f"{n} {'entry' if n == 1 else 'entries'} of links that are gone deleted from {modlinks.FILE}")
        return 0
    sha, name = Engine(ROOT).repo.base(o.base)
    bad, yes = ask.problems(ROOT, sha), ask.approved(ROOT)
    if o.json:
        print(json.dumps(dict(ok=not bad, base=name, problems=bad, approved=yes), indent=1))
        return 1 if bad else 0
    if bad:
        for ln in ask.text(bad):
            print(paint(ln, "1;31"))
        return 1
    print(f"Nothing since {name} waits for the user's yes. Commits that say the user agreed: {len(yes)}")
    for x in yes:
        print(f"  {x['commit']} {x['date']} {x['by']}: {x['title']}\n      \"{x['words']}\"")
    return 0


def cmd_snapshot(o):
    from archlib import snapshots as sn
    eng, want = Engine(ROOT), o.names
    need = {"list": 0, "show": 1, "compare": 2}.get(o.what)
    if need is not None and len(want) != need:
        print(f"snapshot {o.what} takes {report.plural(need, 'name')}: {', '.join(sn.names())}", file=sys.stderr)
        return 2
    if o.what == "make":
        for s in sn.specs():
            if not want or s["id"] in want:
                n = sn.make(eng, s)["numbers"]
                print(f"{s['id']}: {s['ref']}, {n['modules']} modules, {n['links']} links", flush=True)
        return 0
    ds = [sn.get(eng, k) for k in (want or sn.names())]
    if o.json:
        print(json.dumps(sn.compare(*ds) if o.what == "compare" else ds[0] if o.what == "show" else [{k: d[k] for k in ("id", "label", "commit", "date", "numbers")} for d in ds], indent=1))
        return 0
    if o.what == "list":
        for d in ds:
            print(paint(f"{d['id']:<10} {d['label']}", "1") + f"  {d['date'] or 'measured just now'}, commit {d['commit'][:9]}")
            print("           " + "; ".join(f"{w}: {v}" for w, v, _ in sn.rows(d)))
        return 0
    if o.what == "show":
        d = ds[0]
        print(paint(d["label"], "1") + f"  {d['date'] or 'measured just now'}, commit {d['commit'][:9]}\n{d['what']}")
        if d["why"]:
            print("Why this commit: " + d["why"])
        print()
        for w, v, small in sn.rows(d):
            print(f"  {w:<22} {v:>14}  {small}")
        print("\nModules by lines of source:")
        for m in sorted(d["modules"].values(), key=lambda m: -m["lines"]):
            print(f"  {m['lines']:>7,}  {m['title']}" + ("" if m["role"] == "mod" else f" ({m['role']})"))
        print("\nWhat it cannot tell:")
        for t in sn.unknown(d):
            print("  " + t)
        return 0
    c = sn.compare(*ds)
    print(f"{'':<22} {ds[0]['label']:>24} {ds[1]['label']:>24}")
    for w, x, y in c["numbers"]:
        print(f"{w:<22} {x:>24} {y:>24}")
    for t, k in (("Modules added", "added"), ("Modules gone", "gone")):
        print(f"\n{t} ({len(c[k])}): " + (", ".join(c[k]) or "none"))
    for t, k in (("Newly linked", "pairs_added"), ("No longer linked", "pairs_gone")):
        print(f"\n{t} ({len(c[k])}):" + ("" if c[k] else " none"))
        for a, b, n in c[k]:
            print(f"  {a} and {b}, {report.plural(n, 'link')}")
    return 0


def cmd_ui(o):
    from archlib import server
    return server.run(ROOT, o.base, open_window=not o.no_open, port=o.port, keep=o.keep, toast=not o.no_notify)


def main(argv=None):
    for s in (sys.stdout, sys.stderr):
        if hasattr(s, "reconfigure"):
            s.reconfigure(encoding="utf-8", errors="replace")
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = a.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("links", help="every link")
    p.add_argument("--mods", action="store_true", help="only links between two mods, by pair, with what each combo gives the player")
    p.add_argument("--module", "-m")
    p.add_argument("--kind", "-k", action="append", choices=list(KINDS))
    p.add_argument("--state", "-s", action="append", choices=STATES)
    p.add_argument("--at", metavar="REF", help="as of a commit instead of the working tree")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_links)
    p = sub.add_parser("check", help="exit 1 on a problem")
    p.add_argument("--base", metavar="REF")
    p.add_argument("--json", action="store_true")
    p.add_argument("--new", action="store_true", help="exit 1 only for problems added since the base; the older ones are counted")
    p.set_defaults(fn=cmd_check)
    p = sub.add_parser("diff", help="links added and removed since a commit")
    p.add_argument("ref", nargs="?")
    p.add_argument("--brief", action="store_true", help="every problem, but only the first notes (fastrel's summary)")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_diff)
    p = sub.add_parser("watch", help="recheck on every save")
    p.add_argument("--base", metavar="REF")
    p.add_argument("--no-notify", action="store_true", help="terminal lines only")
    p.add_argument("--vscode", action="store_true", help="print the whole problem list after each save (the VS Code task uses this)")
    p.set_defaults(fn=cmd_watch)
    p = sub.add_parser("explain", help="one module: needs, users, what if it is off")
    p.add_argument("name")
    p.set_defaults(fn=cmd_explain)
    p = sub.add_parser("checks", help="everything that stops a change from breaking the code, and its last result")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_checks)
    p = sub.add_parser("approvals", help="what waits for the user's yes, and every yes a commit says it has")
    p.add_argument("--base", metavar="REF")
    p.add_argument("--json", action="store_true")
    p.add_argument("--drop-gone", action="store_true", help="delete the entries of links that are not in the code any more")
    p.set_defaults(fn=cmd_approvals)
    p = sub.add_parser("snapshot", help="old versions beside today's")
    p.add_argument("what", nargs="?", default="list", choices=("list", "show", "compare", "make"))
    p.add_argument("names", nargs="*", metavar="NAME", help="show: one; compare: two; make: those only")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_snapshot)
    p = sub.add_parser("ui", help="the app window")
    p.add_argument("--base", metavar="REF")
    p.add_argument("--no-open", action="store_true", help="print the address only")
    p.add_argument("--no-notify", action="store_true", help="no desktop notification")
    p.add_argument("--port", type=int, default=0)
    p.add_argument("--keep", action="store_true", help="keep running after the window is closed")
    p.set_defaults(fn=cmd_ui)
    p = sub.add_parser("hook", help="for tools/hooks/pre-commit: staged files against HEAD")
    p.set_defaults(fn=lambda o: hook(ROOT))
    o = a.parse_args(argv)
    try:
        return o.fn(o)
    except (GitError, ask.NoGit) as e:
        print(f"arch: {e}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())

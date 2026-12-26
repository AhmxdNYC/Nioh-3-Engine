"""ask.py - what only the user may decide, and where their yes is kept.

Three things need one: a new Combo= between two mods, a new entry in the list of approved links (modlinks.py), and any change to what stops
undeclared links (the guards below). The yes is a line
in the commit message: "User-approved: <what the user said>". The commit-msg hook asks for it, and `arch.py approvals` (guard:ask_user in
a test run, the Protection tab) reads the commits again, so a commit made with --no-verify is found too. It cannot prove that the user
said it: every such line is listed for the user to read.

Standard library only and no import from beside it: the hook runs the copy in HEAD, so an edit that is not approved yet decides nothing.
"""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ME = "tools/arch/archlib/ask.py"  # a commit is checked when it or a parent has this file: that is where the rule starts
STOP = "STOP: ASK THE USER. Do not go around this, and do not declare the link just to make it pass."
YES = ('When the user has said yes, add a line of its own to the commit message:\n    User-approved: <what the user said>\n'
       "Write it only when the user really said it; an agent's word is not enough. The user sees every such line (arch.py ui, Protection).")
LINE = re.compile(r"^User-approved:[ \t]*(?!<)(\S.*?)\s*$", re.M)
# Everything that stops a link, whatever the change does: nobody guesses here what makes a guard weaker.
GUARD = re.compile(r"""^tools/(arch|hooks)/ | ^tools/(abi_lock|check_fixed_rvas|build_link_check|test_build_link_check|gen_build_calls)\.py$ | ^tools/fastrel/(fastrel\.py|quarantine\.json)$
                     | ^tools/fastrel/tests/ | ^mod/tests/mod_matrix/ | ^mod/shared/(feature_deps\.json|link_check\.bat)$ | (^|/)[^/]*allow[^/]*\.(txt|json|ini|csv|tsv)$""", re.X | re.I)
LINKS = "tools/arch/mod_links.json"  # taking an entry out needs no question, putting one in does
SUITES = "tools/fastrel/suites.json"  # only its guard suites count
GUARD_SUITE = re.compile(r"^(guard|matrix):|^build:link_check$")
MANIFEST = re.compile(r"^mod/(.*/)?manifest(\.hold)?\.ini$", re.I)
PATHS = ("tools", "mod/tests/mod_matrix", "mod/shared/feature_deps.json", "mod/shared/link_check.bat", ":(glob,icase)**/*allow*", ":(glob,icase)mod/**/manifest.ini", ":(glob,icase)mod/**/manifest.hold.ini")
HOOKS = ("pre-commit", "commit-msg")


class NoGit(Exception):
    pass


def git(root, *args, ok=False, data=None):
    """what git says; ok: None instead of an error"""
    r = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=root, input=data, capture_output=True, creationflags=0x08000000 if os.name == "nt" else 0)
    if r.returncode:
        if ok:
            return None
        raise NoGit(r.stderr.decode("utf-8", "replace").strip() or f"git {args[0]} failed")
    return r.stdout.decode("utf-8", "replace").replace("\r\n", "\n")


# ---------------------------------------------------------------- one change, against all its parents
def guard_suites(text):
    if text is None:
        return {}
    try:
        return {s["id"]: json.dumps(s, sort_keys=True) for s in json.loads(text).get("suites", []) if GUARD_SUITE.match(s["id"])}
    except (ValueError, KeyError, TypeError, AttributeError):
        return {"(the file cannot be read)": text}


def combos(files, read):
    """{(mod, mod) in order: (who declares it, its line, file)}"""
    out = {}
    for f in files:
        t = read(f) or ""
        m = re.search(r"^\s*Name\s*=\s*(.+?)\s*$", t, re.M | re.I)
        me = m.group(1) if m else f.split("/")[-2]
        for c in re.finditer(r"^\s*Combo\s*=\s*([^|\n]+?)\s*(?:\|.*)?$", t, re.M | re.I):
            out[tuple(sorted((me.lower(), c.group(1).lower())))] = (me, c.group(1), c.group(0).strip(), f)
    return out


def entries(text):
    """{one entry of mod_links.json, whole: (list, entry)}; None when it cannot be read"""
    try:
        d = json.loads(text)
        return {(n, json.dumps(e, sort_keys=True)): (n, e) for n in ("approved", "not_yet_decided") for e in d.get(n, []) if e["from"] and e["to"] and e["kind"] and e["name"]}
    except (ValueError, KeyError, TypeError, AttributeError):
        return None


def needs(files, new, olds, edited=None):
    """[{what, ask}] of what needs the user in one change. new, olds: path -> text or None. Only what is in no parent counts.
    edited: the files a merge changed by hand; None: all of them"""
    out = []
    for pair, (me, other, line, f) in combos([f for f in files if MANIFEST.match(f)], new).items():
        if not any(pair in combos([f for f in files if MANIFEST.match(f)], old) for old in olds):
            out.append(dict(what=f"New combo between two mods: {me} and {other} ({f}: {line})",
                            ask=f'"{me} wants to use {other}, because <why>. The player gets: {line.partition("|")[2].strip() or "<what>"}. May the two be linked?"'))
    parts, listed = [], None
    if LINKS in files and new(LINKS) is not None:
        listed = entries(new(LINKS))
        was = [entries(o(LINKS) or "{}") or {} for o in olds]
        for k, (n, e) in (listed or {}).items():
            if any(k in w for w in was):
                continue
            link = f"{e['from']} -> {e['to']} ({e['kind']}: {e['name']})"
            if n == "approved":
                out.append(dict(what=f"A link from one mod to another is marked as approved: {link}, with the words: {e.get('words', '')}",
                                ask=f'"{e["from"]} wants to use {e["to"]} directly ({e["kind"]} {e["name"]}), because <why>. A shared tool instead would mean <what>. May it?"'))
            else:
                out.append(dict(what=f"A link from one mod to another is added to the old ones that nobody decided on: {link}. That list only gets shorter",
                                ask=f'"{e["from"]} uses {e["to"]} directly ({e["kind"]} {e["name"]}) and is not approved. May it, or shall I take it out?"'))
    for f in files:
        if f == LINKS and listed is not None:  # judged entry by entry above
            continue
        if GUARD.search(f) and (edited is None or f in edited):
            parts.append(f"{f} ({'removed' if new(f) is None else 'new' if all(o(f) is None for o in olds) else 'changed'})")
    if SUITES in files:
        now, was = guard_suites(new(SUITES)), [guard_suites(o(SUITES)) for o in olds]
        for k in sorted(set(now).union(*was)):
            if not any(w.get(k) == now.get(k) for w in was):
                parts.append(f"test {k} in {SUITES} ({'removed' if k not in now else 'new' if not any(k in w for w in was) else 'changed'})")
    if parts:
        out.append(dict(what="A change to what stops undeclared links: " + ", ".join(parts),
                        ask='"I want to change the check that stops undeclared links: <what changes, in plain words>, because <why>. After it, the check is <stricter / the same / weaker>. May I?"'))
    return out


def at(root, sha):
    return lambda f: git(root, "cat-file", "blob", f"{sha}:{f}", ok=True)


def by_hand(root, sha):
    """the files in which a merge has lines that are in none of its parents"""
    t = git(root, "diff-tree", "--cc", "-p", "--no-commit-id", "--no-renames", "-r", sha, "--", *PATHS)
    return set(re.findall(r"^diff --(?:cc|combined) (.+)$", t, re.M))


def commit_needs(root, sha, parents, files):
    return needs(files, at(root, sha), [at(root, p) for p in parents] or [lambda f: None], by_hand(root, sha) if len(parents) > 1 else None)


# ---------------------------------------------------------------- the hook, the commits since the base, the open changes
def next_commit(root):
    """the commit git is about to make, as an object nothing points to: then a merge is read like any other"""
    p = Path(root) / git(root, "rev-parse", "--git-path", "MERGE_HEAD").strip()
    head = git(root, "rev-parse", "--verify", "-q", "HEAD", ok=True)
    parents = ([head.strip()] if head else []) + (p.read_text(encoding="utf-8").split() if p.is_file() else [])
    tree = git(root, "write-tree").strip()
    return git(root, "-c", "user.name=x", "-c", "user.email=x", "-c", "commit.gpgsign=false", "commit-tree", tree, *[a for p in parents for a in ("-p", p)], data=b"x").strip()


def log(root, *what):
    """[(commit, parents, message, files)]; of a merge the files that differ from every parent"""
    out = []
    for rec in git(root, "log", "--full-history", "--no-renames", "-c", "--root", "--name-only", "--format=%x01%H%x02%P%x02%B%x02", *what, "--", *PATHS).split("\x01")[1:]:
        sha, parents, body, files = rec.split("\x02", 3)
        out.append((sha, parents.split(), body, [f for f in files.split("\n") if f]))
    return out


def under_the_rule(root, rows):
    """the commits that have this file, or whose parent has it"""
    ids = [(sha, x) for sha, parents, _, _ in rows for x in (sha, *parents)]
    if not ids:
        return set()
    got = git(root, "cat-file", "--batch-check", data="".join(f"{x}:{ME}\n" for _, x in ids).encode()).splitlines()
    return {sha for (sha, _), ln in zip(ids, got) if not ln.endswith(" missing")}


def commit_msg(root, file):
    """commit-msg hook: 1 = refused"""
    bad = installed_hooks(root)
    sha = next_commit(root)
    for last, parents, _, files in log(root, "-1", sha):  # an older commit when this one touches no such file
        if last == sha and not LINE.search(Path(file).read_text(encoding="utf-8", errors="replace")):
            bad += commit_needs(root, sha, parents, files)
    if bad:
        print("\n".join(text(bad)), file=sys.stderr)
        print("commit-msg: commit refused.", file=sys.stderr)
    return 1 if bad else 0


_seen = {}  # the last answer of commits() and of approved(), each with what it was for


def commits(root, base):
    """[{what, ask, where}]: the commits since base that needed the user's yes and do not say they have it"""
    key = (str(root), base, git(root, "rev-parse", "HEAD").strip())
    if _seen.get("commits", ("",))[0] != key:
        later = " ".join(x["words"] for x in approved(root))  # a yes given afterwards names the commit
        rows, out = [r for r in log(root, "HEAD", "^" + base) if not LINE.search(r[2]) and r[0][:9] not in later], []
        rule = under_the_rule(root, rows)
        for sha, parents, body, files in rows:
            if sha in rule:
                out += [dict(x, where=f"commit {sha[:9]}, {body.splitlines()[0] if body.strip() else 'no message'}") for x in commit_needs(root, sha, parents, files)]
        _seen["commits"] = (key, out)
    return _seen["commits"][1]


def open_changes(root):
    """the same for what is changed and not committed. In the middle of a merge the commit itself is checked, not this"""
    if git(root, "cat-file", "-e", "HEAD:" + ME, ok=True) is None or (Path(root) / git(root, "rev-parse", "--git-path", "MERGE_HEAD").strip()).is_file():
        return []
    files = git(root, "diff", "--no-renames", "--name-only", "HEAD", "--", *PATHS).split("\n") + git(root, "ls-files", "-o", "--exclude-standard", "--", *PATHS).split("\n")

    def disk(f):
        p = Path(root) / f
        return p.read_text(encoding="utf-8", errors="replace") if p.is_file() else None
    return [dict(x, where="not committed yet") for x in needs(sorted({f for f in files if f}), disk, [at(root, "HEAD")])]


def version(t):
    m = re.search(r"^# hook version: (\d+)", t, re.M)
    return int(m.group(1)) if m else 0


def installed_hooks(root):
    """[{what, ask, where}] when a git hook of this clone is missing, older than the one in HEAD, or not the same. A newer one is
    right: the clone's hooks serve every branch checked out from it"""
    out = []
    for name in HOOKS:
        want = git(root, "cat-file", "blob", f"HEAD:tools/hooks/{name}", ok=True)
        if want is None or not version(want):  # from before this rule
            continue
        p = Path(root) / git(root, "rev-parse", "--git-path", "hooks/" + name).strip()
        have = p.read_text(encoding="utf-8", errors="replace") if p.is_file() else None
        state = "is not installed" if have is None else "is an old version" if version(have) < version(want) else \
            "was changed after it was installed" if version(have) == version(want) and have.split() != want.split() else ""
        if state:
            out.append(dict(what=f"The commit check is not whole: the {name} hook of this clone {state}", where=str(p),
                            ask='"The commit check of this clone is missing or old. May I put it back with sh tools/hooks/install.sh?"', hook=True))
    return out


def problems(root, base):
    return installed_hooks(root) + open_changes(root) + commits(root, base)


def approved(root):
    """every User-approved line in the history of HEAD, newest first: [{commit, date, by, title, words}]"""
    key = (str(root), git(root, "rev-parse", "HEAD").strip())
    if _seen.get("approved", ("",))[0] == key:
        return _seen["approved"][1]
    out = []
    for rec in git(root, "log", "--grep=^User-approved:", "--format=%x01%H%x02%as%x02%an%x02%s%x02%B", "HEAD").split("\x01")[1:]:
        sha, date, by, title, body = rec.split("\x02", 4)
        out += [dict(commit=sha[:9], date=date, by=by, title=title, words=w) for w in LINE.findall(body)]
    _seen["approved"] = (key, out)
    return out


def text(items):
    out = [STOP]
    for x in items:
        out += ["  " + x["what"] + (f" [{x['where']}]" if x.get("where") else ""), "  Ask the user: " + x["ask"]]
    if any(not x.get("hook") for x in items):
        out.append(YES)
    if any(str(x.get("where", "")).startswith("commit ") for x in items):
        out.append("A commit named above went in without that line. After a no, take its change out again. After a yes, put the line in a new commit and name the\n"
                   "commit in it: git commit --allow-empty, with User-approved: <commit>: <what the user said>")
    return out


if __name__ == "__main__":  # ask.py commit-msg <repo> <message file>
    try:
        sys.exit(commit_msg(sys.argv[2], sys.argv[3]))
    except NoGit as e:
        print(f"git: {e}", file=sys.stderr)
        sys.exit(70)
    except Exception:  # not 1: that means "refused, ask the user"
        import traceback
        traceback.print_exc()
        sys.exit(70)

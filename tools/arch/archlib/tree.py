"""tree.py - the repo's files as they are on disk, in the git index, or at a git ref, all through one in-memory view.

The guards (tools/fastrel/tests/test_isolation.py, test_links.py) and the build planner (tools/fastrel/fastrel.py) walk the
repo with pathlib. VPath answers the calls they make from a Tree, so the very same code runs on the working tree and on any
commit, without a checkout. Only text the checks need is loaded, and only once.
"""
import fnmatch
import os
import re
import subprocess
from pathlib import Path

# what the engine reads: everything under mod/, the tables that say who owns what, and the list of approved links
SCOPE = ("mod/", "tools/fastrel/owners.json", "tools/arch/mod_links.json")
NO_WINDOW = 0x08000000 if os.name == "nt" else 0  # no console flashes up when the UI (no console of its own) runs git


class GitError(Exception):
    pass


def git(root, *args, data=None, text=True):
    try:
        r = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=root, input=data, capture_output=True, creationflags=NO_WINDOW)
    except OSError as e:
        raise GitError(f"git does not run: {e}")
    if r.returncode:
        raise GitError(r.stderr.decode("utf-8", "replace").strip() or f"git {args[0]} failed")
    return r.stdout.decode("utf-8", "replace") if text else r.stdout


def in_scope(f: str) -> bool:
    return f.startswith(SCOPE)


def built(f: str) -> bool:
    """build output (as test_isolation.mod_files leaves it out)"""
    parts = f.split("/")
    return "build" in parts[2:4] or "bin" in parts[2:4]


class Tree:
    """label: what the user sees ("working tree", a ref). files: real repo-relative paths. read(f) -> text."""

    def __init__(self, label, files, reader):
        self.label = label
        self.old = False  # True: a commit, not what is being worked on
        self.files = sorted(f for f in files if in_scope(f) and not built(f))
        self._reader = reader
        self._text = {}
        self._low = {f.lower(): f for f in self.files}
        self._dirs = {}
        for f in self.files:
            self._dirs.setdefault(f.rsplit("/", 1)[0].lower(), []).append(f)

    def read(self, f):
        t = self._text.get(f)
        if t is None:
            t = self._text[f] = self._reader(f)
        return t

    def has(self, f):
        return f.lower() in self._low

    def real(self, f):
        return self._low.get(f.lower(), f)

    def under(self, d):
        d = d.lower().rstrip("/") + "/"
        return [f for k, f in self._low.items() if k.startswith(d)]

    def root(self):
        return VPath(self, "")


def norm(p: str) -> str:
    p = p.replace("\\", "/")
    if "." not in p and "//" not in p:
        return p.strip("/")
    out = []
    for x in p.split("/"):
        if x in ("", "."):
            continue
        if x == ".." and out and out[-1] != "..":
            out.pop()
        else:
            out.append(x)
    return "/".join(out)


class VPath:
    """the part of pathlib.Path the guards use, over a Tree. Paths are repo-relative; one that leaves the repo is no file."""
    __slots__ = ("t", "p")

    def __init__(self, tree, p):
        self.t, self.p = tree, p

    def __truediv__(self, o):
        o = str(o)
        if re.match(r"[A-Za-z]:|/", o):
            return VPath(self.t, "../" + o)  # absolute: outside
        return VPath(self.t, norm(self.p + "/" + o))

    @property
    def parent(self):
        return VPath(self.t, self.p.rpartition("/")[0])

    @property
    def name(self):
        return self.p.rpartition("/")[2]

    @property
    def suffix(self):
        n = self.name
        i = n.rfind(".")
        return n[i:] if i > 0 else ""

    @property
    def parts(self):
        return tuple(self.p.split("/")) if self.p else ()

    def is_file(self):
        return self.p.lower() in self.t._low

    exists = is_file

    def read_text(self, encoding=None, errors=None):
        f = self.t._low.get(self.p.lower())
        if f is None:
            raise FileNotFoundError(self.p)
        t = self.t.read(f)
        return t[1:] if encoding == "utf-8-sig" and t[:1] == "\ufeff" else t

    def resolve(self):
        return VPath(self.t, self.t._low.get(self.p.lower(), self.p))

    def relative_to(self, o):
        base = o.p
        if not base:
            if self.p.startswith(".."):
                raise ValueError(self.p)
            return self
        if not self.p.lower().startswith(base.lower() + "/"):
            raise ValueError(self.p)
        return VPath(self.t, self.p[len(base) + 1:])

    def as_posix(self):
        return self.p

    def rglob(self, _pat):
        return [VPath(self.t, f) for f in self.t.under(self.p)]

    def glob(self, pat):
        n = pat.count("/")
        if "**" in pat:
            return []  # only used for build output, which no Tree holds
        pre = self.p + "/" if self.p else ""
        return [VPath(self.t, f) for f in self.t.under(self.p) if f[len(pre):].count("/") == n and fnmatch.fnmatchcase(f[len(pre):], pat)]

    def __str__(self):
        return self.p

    def __eq__(self, o):
        return isinstance(o, VPath) and o.p == self.p

    def __hash__(self):
        return hash(self.p)

    def __lt__(self, o):
        return self.p < o.p


# ---------------------------------------------------------------- the three sources
def decode(b: bytes) -> str:
    t = b.decode("utf-8", "replace")
    return t.replace("\r\n", "\n") if "\r" in t else t


class Repo:
    """one checkout; keeps file texts between scans (path -> (mtime_ns, size, text)) so a rescan reads only what was saved"""

    def __init__(self, root):
        self.root = Path(root).resolve()
        self._disk = {}
        self._blob = {}
        self.seen = None  # {path: (mtime_ns, size)} from the watcher's own look at the folders: then a rescan asks the disk nothing else

    def disk_text(self, f):
        p = self.root / f
        try:
            c = self._disk.get(f)
            if c and self.seen is not None and self.seen.get(f) == c[:2]:
                return c[2]
            st = p.stat()
            if c and c[0] == st.st_mtime_ns and c[1] == st.st_size:
                return c[2]
            t = decode(p.read_bytes())
        except OSError:
            return ""  # deleted between the listing and the read: the next scan no longer lists it
        if c and c[2] == t:
            t = c[2]  # the same object, so every cache keyed by it still hits
        self._disk[f] = (st.st_mtime_ns, st.st_size, t)
        return t

    def _blobs(self, shas):
        want = [s for s in dict.fromkeys(shas) if s not in self._blob]
        if not want:
            return
        out = git(self.root, "cat-file", "--batch", data=("\n".join(want) + "\n").encode(), text=False)
        i = 0
        while i < len(out):
            j = out.index(b"\n", i)
            head = out[i:j].split()
            i = j + 1
            if len(head) < 3:
                continue
            n = int(head[2])
            self._blob[head[0].decode()] = decode(out[i:i + n])
            i += n + 1

    def list_files(self):
        out = git(self.root, "ls-files", "-co", "--exclude-standard", "-z", "--", *SCOPE)
        return [f for f in dict.fromkeys(out.split("\0")) if f]

    def look(self):
        """{path: (mtime_ns, size)} of what is under mod/ and the tables now, build output left out. Cheap enough to repeat."""
        out = {}

        def walk(d, rel):
            try:
                with os.scandir(d) as it:
                    for e in it:
                        r = rel + e.name
                        if e.is_dir(follow_symlinks=False):
                            if not (e.name in ("build", "bin") and r.count("/") <= 3) and e.name not in ("__pycache__", ".git"):
                                walk(e.path, r + "/")
                        else:
                            s = e.stat()
                            out[r] = (s.st_mtime_ns, s.st_size)
            except OSError:
                pass  # a folder that is being renamed: the next look has it
        walk(self.root / "mod", "mod/")
        for f in SCOPE[1:]:
            try:
                s = (self.root / f).stat()
                out[f] = (s.st_mtime_ns, s.st_size)
            except OSError:
                pass
        return out

    def worktree(self, files=None):
        there = self.seen.__contains__ if self.seen is not None else lambda f: (self.root / f).is_file()
        files = [f for f in (files if files is not None else self.list_files()) if there(f)]
        return Tree("working tree", files, self.disk_text)

    def _tree(self, label, entries, same_as_disk):
        """entries: {path: blob sha}. A file git calls unchanged is read from disk, the rest in one cat-file batch."""
        read_now = [sha for f, sha in entries.items() if f not in same_as_disk and re.search(r"\.(c|cpp|h|inc|hpp|asm|rc|bat|ini|json|def)$", f, re.I)]
        self._blobs(read_now)

        def reader(f):
            if f in same_as_disk:
                return self.disk_text(f)
            sha = entries[f]
            self._blobs([sha])
            t = self._blob.get(sha, "")
            c = self._disk.get(f)
            return c[2] if c and c[2] == t else t
        return Tree(label, entries, reader)

    def index(self):
        """what the next commit will hold"""
        ent = {}
        for rec in git(self.root, "ls-files", "-s", "-z", "--", *SCOPE).split("\0"):
            if rec:
                meta, f = rec.split("\t", 1)
                ent[f] = meta.split()[1]
        dirty = set(git(self.root, "diff", "--name-only", "-z", "--", *SCOPE).split("\0"))
        return self._tree("staged", ent, set(ent) - dirty)

    def ref(self, ref):
        sha = self.commit(ref)
        ent = {}
        for rec in git(self.root, "ls-tree", "-r", "-z", sha, "--", "mod", *SCOPE[1:]).split("\0"):
            if rec:
                meta, f = rec.split("\t", 1)
                kind, blob = meta.split()[1:3]
                if kind == "blob":
                    ent[f] = blob
        dirty = set(git(self.root, "diff", "--no-renames", "--name-only", "-z", sha, "--", *SCOPE).split("\0"))
        t = self._tree(ref, ent, set(ent) - dirty)
        t.old = True
        return t

    def commit(self, ref):
        try:
            return git(self.root, "rev-parse", "--verify", "--quiet", ref + "^{commit}").strip()
        except GitError:
            raise GitError(f"no such commit: {ref}")

    def merging(self):
        """the commits being merged into HEAD right now (git's MERGE_HEAD, one a line); none outside a merge"""
        p = self.root / git(self.root, "rev-parse", "--git-path", "MERGE_HEAD").strip()
        return p.read_text(encoding="utf-8").split() if p.is_file() else []

    def base(self, want=None):
        """(commit, how it was chosen). want: a ref given by the user ("new" = since that ref's merge base with HEAD). Otherwise the
        main branch; where HEAD shares no history with it, the branch this one started from, else the newest release tag."""
        def mb(ref):
            try:
                return git(self.root, "merge-base", "HEAD", ref).strip()
            except GitError:
                return ""
        want = want or os.environ.get("ARCH_BASE", "").strip()
        if want:
            got = mb(want)
            return (got, want) if got else (self.commit(want), want)
        here = self._quiet("symbolic-ref", "--short", "-q", "HEAD")
        head = self.commit("HEAD")
        cand = [self._quiet("symbolic-ref", "--short", "-q", "refs/remotes/origin/HEAD"), "origin/main", "main", "origin/master", "master"]
        up = self._quiet("rev-parse", "--abbrev-ref", "--symbolic-full-name", "@{upstream}")
        if up and up.split("/", 1)[-1] != here:
            cand.append(up)
        for c in dict.fromkeys(x for x in cand if x):
            got = mb(c)
            if got:
                return got, c
        tag = self._quiet("describe", "--tags", "--abbrev=0", "--match", "v*")
        if tag:
            return self.commit(tag), tag
        return head, "HEAD"

    def _quiet(self, *args):
        try:
            return git(self.root, *args).strip()
        except GitError:
            return ""

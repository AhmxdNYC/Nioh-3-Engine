"""live.py - watches the sources and says which links appeared. Used by `arch.py watch` and by the UI."""
import os
import time

from .engine import Engine
from .report import news
from .tree import GitError, git


class Change:
    def __init__(self, added, gone, secs, error=""):
        self.added, self.gone, self.secs, self.error = added, gone, secs, error


class Live:
    """cur: the links now. since_base: (added, gone) against the base commit. New links are compared with HEAD, so switching to a
    branch or pulling one is not reported as if you had just written its links."""

    def __init__(self, root, base=None):
        self.eng = Engine(root)
        self.repo = self.eng.repo
        self.want = base
        self.head_file = self.repo.root / git(self.repo.root, "rev-parse", "--git-path", "logs/HEAD").strip()
        self._look()
        self.files = self.repo.list_files()
        self.cur = self.eng.worktree(self.files)
        self._refs()
        self.told = {self._id(x) for x in news(self.cur, self.head)[0]}

    @staticmethod
    def _id(x):
        return (*x.key, x["state"])

    def _look(self):
        self.repo.seen = self.repo.look()

    def _stamp(self):
        try:
            return os.stat(self.head_file).st_mtime_ns
        except OSError:
            return 0

    def _refs(self):
        self.stamp = self._stamp()
        sha, self.base_name = self.repo.base(self.want)
        self.base_sha = sha
        self.head_sha = self.repo.commit("HEAD")
        self.head = self.eng.scan(self.repo.ref(self.head_sha))
        self.head.label = "HEAD"
        self.base = self.head if sha == self.head_sha else self.eng.scan(self.repo.ref(sha))
        self.base.label = self.base_name

    def cur_files(self):
        return self._set if getattr(self, "_from", None) is self.files else self._index()

    def _index(self):
        self._from, self._set = self.files, frozenset(self.files)
        return self._set

    def uncommitted(self):
        return news(self.cur, self.head)[0]

    def since_base(self):
        return news(self.cur, self.base)

    def step(self):
        """None when nothing was saved, else a Change"""
        t0 = time.time()
        now, moved = self.repo.look(), self._stamp() != self.stamp
        if now == self.repo.seen and not moved:
            return None
        fresh = now.keys() != self.repo.seen.keys()
        self.repo.seen = now
        try:
            if fresh or moved:
                self.files = self.repo.list_files()
            self.cur = self.eng.worktree(self.files)
            if moved:
                self._refs()
        except (ValueError, GitError, OSError) as e:  # a json table saved half way: say so, keep the last good result
            return Change([], [], time.time() - t0, str(e))
        added = news(self.cur, self.head)[0]
        ids = {self._id(x) for x in added}
        new = [] if moved else [x for x in added if self._id(x) not in self.told]
        gone = self.told - ids
        self.told = ids
        return Change(new, gone, time.time() - t0)

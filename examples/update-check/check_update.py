#!/usr/bin/env python3
"""Check whether a newer Nioh 3 Engine release exists (stdlib only, Python 3.8+).

Usage:  python check_update.py 1.8.98
Prints  "update: yes" or "update: no", then the version, date, link and a one-line summary.
Exit code: 0 = no update, 10 = update available, 2 = could not check (offline or blocked).

Sources, in order (the first that answers wins):
  1. GitHub releases API  https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest
  2. Mirror               https://nioh3-mod-feedback.vercel.app/version.json  (same version, built from GitHub)
Check once at startup, or at most once every 10 minutes: GitHub allows 60 unauthenticated
requests per hour per IP address.
"""

import json
import re
import sys
import urllib.request

GITHUB = "https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest"
MIRROR = "https://nioh3-mod-feedback.vercel.app/version.json"
RELEASES = "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest"
HEADERS = {"User-Agent": "nioh3-update-check-example/1", "Accept": "application/vnd.github+json"}
TIMEOUT = 8  # seconds; keep it short and fail quietly (slow networks, China)


def version_tuple(v):
    """'v1.8.100' -> (1, 8, 100). Numeric, so 1.8.100 is newer than 1.8.99."""
    m = re.search(r"(\d+)\.(\d+)\.(\d+)", v or "")
    if not m:
        raise ValueError("not a version: %r" % v)
    return tuple(int(x) for x in m.groups())


def summary(body):
    """First plain sentence of the release notes (skips headings), good for a popup."""
    for line in (body or "").splitlines():
        line = line.strip()
        if line and not line.startswith(("#", "|", "```", ">")):
            line = re.sub(r"^[-*+]\s+", "", line)
            line = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", line)
            return re.sub(r"[*_`]", "", line)[:300]
    return ""


def get_json(url):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=TIMEOUT) as r:
        return json.loads(r.read(1 << 20).decode("utf-8"))


def latest():
    """Returns {version, date, url, summary, source}; raises if every source failed."""
    errors = []
    try:
        d = get_json(GITHUB)
        return {"version": d["tag_name"].lstrip("v"), "date": d.get("published_at", ""),
                "url": d.get("html_url") or RELEASES, "summary": summary(d.get("body")),
                "source": "github"}
    except Exception as e:  # blocked, rate-limited (403), offline ...
        errors.append("github: %s" % e)
    try:
        d = get_json(MIRROR)
        return {"version": d["version"], "date": "", "url": RELEASES,
                "summary": (d.get("notes") or "")[:300], "source": "mirror"}
    except Exception as e:
        errors.append("mirror: %s" % e)
    raise RuntimeError("; ".join(errors))


def main(argv):
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[2])
        return 2
    current = argv[1]
    try:
        info = latest()
    except Exception as e:
        print("update: unknown (%s)" % e)
        return 2
    newer = version_tuple(info["version"]) > version_tuple(current)
    print("update: %s" % ("yes" if newer else "no"))
    print("latest: v%s  (you have v%s)" % (info["version"], current.lstrip("v")))
    if info["date"]:
        print("released: %s" % info["date"])
    print("link: %s" % info["url"])
    print("notes: %s" % info["summary"])
    print("source: %s" % info["source"])
    return 10 if newer else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

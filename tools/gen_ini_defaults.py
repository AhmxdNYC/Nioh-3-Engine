# gen_ini_defaults.py - TASK #142228 (human #142225 "U didn't publish our stuff right").
# The updater never overwrites a player's ini, so a default that changed (or a key that was added) never reaches an updated install.
# mod/shared/ini_defaults.h moves such keys forward at start-up; this script writes its per-mod table.
#
#   py -I tools/gen_ini_defaults.py --collect DIR   DIR/<tag>/<Mod>.ini = the inis each public full-install zip shipped (vX.Y.Z dirs)
#                                                   -> added to release/ini_defaults_history.json (one entry per change of each key's
#                                                   value); releases that are in it already are left alone
#   py -I tools/gen_ini_defaults.py                 history + the source ini that ships next -> the tables the builds compile (OUT below)
#   py -I tools/gen_ini_defaults.py --check         exit 1 when a generated header is stale (source ini changed, header not rebuilt)
#
# Release step: after a public release, fetch its inis (gh release download vX.Y.Z -R AhmxdNYC/Nioh-3-Engine-Mod-Forge -D DIR/vX.Y.Z
# -p Nioh3Training.ini -p Nioh3BossRematch.ini), run --collect DIR, then regenerate.
# --check (release/check_release.py runs it) fails while the public Latest tag is missing from the history or a header is stale
# (source ini or MOD_VERSION changed).
# The parse follows GetPrivateProfileString: first [section]/key wins, names case-insensitive, value trimmed, one pair of "" removed,
# ; or # at the start of a line is a comment (an inline ; is part of the value).
import argparse, json, os, re, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
HIST = os.path.join(ROOT, "release", "ini_defaults_history.json")
MODS = ("Nioh3BossRematch", "Nioh3Training")
# The tables the builds compile (2.0.x feature folders): Training's src/training.c includes mod/common/ini_defaults_gen.h,
# Boss Rematch's main.cpp mod/bossrush/one/common/ini_defaults_gen.h. The old mod/<Mod>/src copies are not built.
OUT = {"Nioh3Training": ("mod", "common", "ini_defaults_gen.h"),
       "Nioh3BossRematch": ("mod", "bossrush", "one", "common", "ini_defaults_gen.h")}
# The ini that ships next. Boss Match is a part of Boss Rush now, with its old keys (mod/bossrush/ship.ini).
SRC = {"Nioh3Training": ("mod", "Nioh3Training", "Nioh3Training.ini"), "Nioh3BossRematch": ("mod", "bossrush", "Nioh3BossRematch.ini")}


def ver_int(tag):
    m = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)", tag)
    return int(m.group(1)) * 10000 + int(m.group(2)) * 100 + int(m.group(3)) if m else None


def parse(text):
    out, order, sec = {}, [], ""
    for line in text.splitlines():
        s = line.strip()
        if not s or s[0] in ";#":
            continue
        if s.startswith("[") and "]" in s:
            sec = s[1:s.index("]")].strip()
            continue
        if "=" not in s:
            continue
        k, v = s.split("=", 1)
        k, v = k.strip(), v.strip()
        if len(v) >= 2 and v[0] == v[-1] == '"':
            v = v[1:-1]
        key = (sec.lower(), k.lower())
        if key not in out:
            out[key] = (sec, k, v)
            order.append(key)
    return out, order


def read(path):
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        return f.read()


def collect(d):
    tags = sorted((t for t in os.listdir(d) if ver_int(t)), key=ver_int)
    old = json.load(open(HIST, encoding="utf-8")) if os.path.isfile(HIST) else {}
    hist = {}
    for mod in MODS:
        keys, seen = old.get(mod, {}).get("keys", {}), old.get(mod, {}).get("releases", [])
        for t in tags:
            p = os.path.join(d, t, mod + ".ini")
            if not os.path.isfile(p) or ver_int(t) in seen:
                continue
            if seen and ver_int(t) < seen[-1]:
                raise SystemExit("%s is older than the history's newest release %d: it cannot be added after it" % (t, seen[-1]))
            seen.append(ver_int(t))
            vals, _ = parse(read(p))
            for key, (sec, k, v) in vals.items():
                keys.setdefault("%s\x1f%s" % key, {"sec": sec, "key": k, "hist": []})
            for name, e in keys.items():
                cur = vals.get(tuple(name.split("\x1f")))
                v = cur[2] if cur else None
                if cur:
                    e["sec"], e["key"] = cur[0], cur[1]
                if not e["hist"] or e["hist"][-1][1] != v:
                    e["hist"].append([ver_int(t), v])
        for e in keys.values():  # a key first seen after the first release was missing before it
            if seen and e["hist"][0][0] != seen[0]:
                e["hist"].insert(0, [seen[0], None])
        hist[mod] = {"releases": seen, "keys": {n: keys[n] for n in sorted(keys)}}
    with open(HIST, "w", encoding="utf-8", newline="\n") as f:
        json.dump(hist, f, indent=1, sort_keys=True)
        f.write("\n")
    return hist


def mod_rev():
    """Pack release version (from release/VERSION, fallback dllmain.cpp MOD_VERSION)."""
    vfile = os.path.join(ROOT, "release", "VERSION")
    if os.path.isfile(vfile):
        v = ver_int(read(vfile).strip())
        if v is not None:
            return v
    src = read(os.path.join(ROOT, "mod", "Nioh3EngineFix", "src", "dllmain.cpp"))
    m = re.search(r'#define MOD_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"', src)
    if not m:
        raise SystemExit("release/VERSION and MOD_VERSION not found")
    return ver_int(m.group(1))


def public_latest():
    """Newest public release tag (gh), or None when gh / the network is not available."""
    import subprocess
    try:
        r = subprocess.run(["gh", "release", "view", "-R", "AhmxdNYC/Nioh-3-Engine-Mod-Forge", "--json", "tagName", "-q", ".tagName"],
                           capture_output=True, text=True, timeout=30)
        return r.stdout.strip() if r.returncode == 0 and ver_int(r.stdout.strip()) else None
    except Exception:
        return None


def wlit(s):
    out = []
    for ch in s:
        o = ord(ch)
        if ch in '\\"':
            out.append("\\" + ch)
        elif 32 <= o < 127:
            out.append(ch)
        else:
            out.append("\\x%04X" % o)
    return 'L"' + "".join(out) + '"'


def table(mod, hist):
    now, order = parse(read(os.path.join(ROOT, *SRC[mod])))
    h = hist[mod]
    rows = []
    # Content-based revision: only bump INI_DEFAULTS_REV to mod_rev() when THIS mod's shipped ini actually
    # differs from its last recorded history (new key or changed default). Otherwise pin to the latest
    # revision where this mod's defaults actually changed so unrelated releases never rebuild this DLL.
    has_unrecorded_change = False
    last_change_rev = max((x[0] for e in h["keys"].values() for x in e["hist"]), default=max(h["releases"]))
    for key in order:
        sec, k, v = now[key]
        e = h["keys"].get("%s\x1f%s" % key)
        if not e:
            has_unrecorded_change = True
            hv = [[min(h["releases"]), None]]  # new in the source: missing in every release
        else:
            hv = e["hist"]
            if hv[-1][1] != v:
                has_unrecorded_change = True
        # The newest entry is what ships next: nothing to move forward, and without it a default that stays gives the same table after every
        # release, so the mod is not built again. Up to 2.0.31 the entry was written; those stay, or the tables of 3.0.0 would change.
        hv = hv[:-1] if len(hv) > 1 and hv[-1][1] == v and hv[-1][0] >= 30000 else hv
        if all(x[1] == v for x in hv):
            continue
        rows.append((sec, k, v, hv))
    rev = mod_rev() if has_unrecorded_change else last_change_rev
    lines = ["// GENERATED by tools/gen_ini_defaults.py from release/ini_defaults_history.json + %s - do not edit." % "/".join(SRC[mod]),
             "// TASK #142228: keys whose shipped default changed or that a release did not ship (mod/shared/ini_defaults.h moves them forward).",
             "#pragma once",
             '#include "%s"' % "/".join([".."] * (len(OUT[mod]) - 2) + ["shared", "ini_defaults.h"]),
             "#define INI_DEFAULTS_REV %d  /* latest revision that changed this mod's defaults */" % rev]
    for i, (sec, k, v, hv) in enumerate(rows):
        lines.append("static const IniDefHist kIniDefH%d[] = {%s};" % (i, ", ".join("{%d, %s}" % (a, wlit(b) if b is not None else "0") for a, b in hv)))
    lines.append("static const IniDefKey kIniDefaults[] = {")
    for i, (sec, k, v, hv) in enumerate(rows):
        lines.append("    {%s, %s, %s, kIniDefH%d, %d}," % (wlit(sec), wlit(k), wlit(v), i, len(hv)))
    if not rows:
        lines.append("    {0, 0, 0, 0, 0},")
    lines.append("};")
    lines.append("#define INI_DEFAULTS_N %d" % len(rows))
    return "\n".join(lines) + "\n", len(rows), rev


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--collect")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.collect:
        collect(a.collect)
        print("history written", HIST)
    hist = json.load(open(HIST, encoding="utf-8"))
    stale = 0
    newest = min(max(hist[m]["releases"]) for m in MODS)
    if newest > mod_rev():
        print("STALE history: newest release %d is newer than MOD_VERSION %d" % (newest, mod_rev()))
        stale += 1
    if a.check:  # every shipped release must be in the history, or a default it changed cannot be told from a player's choice
        latest = public_latest()
        if latest is None:
            print("note: public latest tag not checked (gh unavailable)")
        elif ver_int(latest) > newest:
            print("STALE history: public %s is not in release/ini_defaults_history.json (fetch its full-install inis, run --collect)" % latest)
            stale += 1
        else:
            print("ok history includes public %s" % latest)
    for mod in MODS:
        text, n, rev = table(mod, hist)
        out = os.path.join(ROOT, *OUT[mod])
        old = read(out) if os.path.isfile(out) else ""
        if a.check:
            if old != text:
                stale += 1
                print("STALE %s (run py -I tools/gen_ini_defaults.py)" % out)
            else:
                print("ok %s: %d keys, rev %d" % (mod, n, rev))
            continue
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print("%s: %d keys, rev %d -> %s" % (mod, n, rev, out))
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main())

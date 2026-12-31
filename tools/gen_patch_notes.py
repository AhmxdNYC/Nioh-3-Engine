# gen_patch_notes.py - TASK #150390 (human #150388): the mod menu 'Patch notes' tab.
# Every release's GitHub notes (the changelog publish_github.py posts) become short bullets in the menu, and a change that answers a
# player report (GH issue / report reference "#N", or "report REF") gets a highlighted tag: "Fixed: your report" or
# "More logging for your report", with the report title.
#
#   py -I tools/gen_patch_notes.py --fetch [--repo R] [--count N]   public GitHub releases -> release/patch_notes.json (issue titles too)
#   py -I tools/gen_patch_notes.py --notes NOTES.md --tag vX.Y.Z     add / replace the upcoming release from its notes file
#   py -I tools/gen_patch_notes.py                                   release/patch_notes.json -> mod/overlay/patchnotes_gen.h
#   py -I tools/gen_patch_notes.py --check                           exit 1 (STALE ...) when the header is not the json's render, or the
#                                                                    json has no entry for MOD_VERSION (release/check_release.py runs it)
#
# Release step (before the RC build): write the release notes file, run --notes NOTES.md --tag vX.Y.Z (then the plain run). The same
# notes file then goes to publish_github.py --notes, so the menu and GitHub say the same thing.
# Notes format (the one releases already use): '## vX.Y.Z — summary', then '### New' / '### Fixes' with '- ' bullets; '### Notes' and
# '### How to Install' are left out. Older: '# vX.Y.Z', a one-paragraph summary, '- ' bullets, optional 'Details:' with more bullets.
# Top bullets are the menu bullets (cut to one short line). Any bullet that names '#N' / 'GH #N' / 'report ref REF' (the reference the report site answered) links that
# report; a bullet about logging ("log", "logging", "logs") makes it 'More logging', anything else 'Fixed'.
import argparse, datetime, json, os, re, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
DATA = os.path.join(ROOT, "release", "patch_notes.json")
HEADER = os.path.join(ROOT, "mod", "overlay", "patchnotes_gen.h")
DAT = os.path.join(ROOT, "mod", "tools", "menu", "patchnotes.dat")
VERSION_FILE = os.path.join(ROOT, "release", "VERSION")
DLLMAIN = os.path.join(ROOT, "mod", "Nioh3EngineFix", "src", "dllmain.cpp")
PUBLIC = "AhmxdNYC/Nioh-3-Engine-Mod-Forge"
KEEP = 15          # releases in the menu
MAX_BULLETS = 8    # menu bullets per release
LINE = 240         # one bullet (the menu wraps it to the panel)
SKIP_SECTIONS = re.compile(r"notes?|how to|install|download|update", re.I)  # "### ..." headings whose bullets are no changes
BOILER = ("for a fresh installation", "builds:", "everything from", "has the new features", "is rebuilt with version",
          "only nioh3", "updater and data files")


def ver_key(tag):
    m = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)", tag or "")
    return tuple(int(x) for x in m.groups()) if m else (0, 0, 0)


def plain(s):
    s = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", s)        # [text](url) -> text
    s = s.replace("**", "").replace("__", "").replace("`", "")
    return re.sub(r"\s+", " ", s).strip()


def short(s):
    s = plain(s)
    if len(s) > LINE:
        ends = [m.start() for m in re.finditer(r"[.;](?=\s|$)", s) if 20 <= m.start() <= LINE]  # the whole sentences that fit
        if ends:
            s = s[:ends[-1]]
    if len(s) > LINE:
        cut = s.rfind(" ", 0, LINE - 3)
        s = s[:cut if cut > 40 else LINE - 3].rstrip(" ,;:-") + "..."
        return s
    return s.rstrip(".")


REF_RE = re.compile(r"(?:\bGH\s*)?#(\d{2,6})\b|\breport\s+ref[:\s]+([A-Za-z0-9][\w./:-]{3,})", re.I)
LOG_RE = re.compile(r"\blog(s|ged|ging)?\b", re.I)
FIX_RE = re.compile(r"\b(fix|fixed|fixes|crash|no longer|works again)\b", re.I)


def refs_in(line):
    out = []
    for m in REF_RE.finditer(line):
        out.append("#" + m.group(1) if m.group(1) else m.group(2))
    # 'GH #180, #184, #186': the bare numbers after the first also match the regex above
    return out


def kind_of(line):
    return "logging" if LOG_RE.search(line) and not FIX_RE.search(line) else "fixed"


def change_text(text):
    # the bullet without its report numbers ('... crash fix covers GH #180, #184' -> '... crash fix')
    t = plain(re.sub(r"\(?(\bGH\s*)?#\d+((,|\s+and)\s*#\d+)*\)?", "", text))
    t = re.sub(r"(\s+(covers|cover|for|fixes|closes|see|in|from|of|with|and))+\s*$", "", t.strip(" ,;:-"), flags=re.I)
    return short(t.strip(" ,;:-"))


def parse_notes(tag, body, date=""):
    lines = body.replace("\r\n", "\n").split("\n")
    summary, bullets, details, mode = [], [], [], "head"
    for raw in lines:
        s = raw.strip()
        head = re.match(r"(#+)\s+(.*)", s)
        if head:
            title = re.match(r"v?\d+\.\d+\.\d+\s*(?:[\u2014\u2013:-]+\s*(.+))?$", plain(head.group(2)))
            if title:
                if title.group(1):
                    summary.append(title.group(1))
                    mode = "bullets"
            else:
                mode = "skip" if SKIP_SECTIONS.match(plain(head.group(2))) else "bullets"
            continue
        if mode == "skip":
            continue
        if re.fullmatch(r"(\*\*)?details:?(\*\*)?:?", s, re.I):
            mode = "details"
            continue
        if s.startswith(("- ", "* ")):
            text = s[2:].strip()
            if any(b in text.lower() for b in BOILER):
                continue
            (details if mode == "details" else bullets).append(text)
            if mode == "head":
                mode = "bullets"
            continue
        if not s:
            if mode == "head" and summary:
                mode = "bullets"
            continue
        if mode == "head" and not any(b in s.lower() for b in BOILER):
            summary.append(s)
    reports, seen = [], set()
    for text in bullets + details:
        for ref in refs_in(text):
            if ref in seen:
                continue
            seen.add(ref)
            reports.append({"ref": ref, "kind": kind_of(text), "change": change_text(text)})
    top = [short(b) for b in bullets][:MAX_BULLETS]
    if not top:  # a release with only details: its first details bullets are the short list
        top = [short(b) for b in details][:MAX_BULLETS]
    return {"tag": tag, "date": date[:10], "summary": short(" ".join(summary)) if summary else "", "bullets": top, "reports": reports}


def clean_title(t):
    t = re.sub(r"^\(superseded by #\d+\)\s*", "", t or "").strip()
    if re.search(r"0x[0-9a-f]+|\.asi\+", t, re.I):
        return "Crash report"
    return short(t)[:60]


def gh_json(args):
    r = subprocess.run(["gh", *args], capture_output=True, text=True, encoding="utf-8")
    if r.returncode:
        raise RuntimeError(r.stderr.strip()[-300:])
    return json.loads(r.stdout or "null")


def load():
    if os.path.exists(DATA):
        with open(DATA, encoding="utf-8") as f:
            return json.load(f)
    return {"releases": [], "titles": {}}


def save(d):
    d["releases"].sort(key=lambda r: ver_key(r["tag"]), reverse=True)
    with open(DATA, "w", encoding="utf-8", newline="\n") as f:
        json.dump(d, f, indent=1, ensure_ascii=False)
        f.write("\n")


def fill_titles(d, repo):
    # public issue titles only (a private report issue's title can hold the player's own text). A pull request is a change, not a
    # player report: its number goes to d["prs"] and gets no tag.
    d.setdefault("prs", [])
    for r in d["releases"]:
        for rep in r["reports"]:
            ref = rep["ref"]
            if ref in d["titles"] or ref in d["prs"] or not re.fullmatch(r"#\d{1,5}", ref):
                continue
            try:
                it = gh_json(["api", f"repos/{repo}/issues/{ref[1:]}"])
            except Exception:
                d["titles"][ref] = ""
                continue
            if it.get("pull_request"):
                d["prs"].append(ref)
            else:
                d["titles"][ref] = clean_title(it.get("title", ""))


def upsert(d, entry):
    d["releases"] = [r for r in d["releases"] if r["tag"] != entry["tag"]] + [entry]


def title_of(d, p):
    t = d["titles"].get(p["ref"], "")
    return t if t and t != "Crash report" else (p["change"] or t)


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def render(d):
    rels = sorted(d["releases"], key=lambda r: ver_key(r["tag"]), reverse=True)[:KEEP]
    out = ["// patchnotes_gen.h - GENERATED by tools/gen_patch_notes.py from release/patch_notes.json (the GitHub release notes).",
           "// Do not edit by hand: change the release notes and re-run the script. release/check_release.py fails when it is stale.",
           "#pragma once", '#include "patchnotes.h"', "namespace patchnotes {"]
    for i, r in enumerate(rels):
        out.append(f"inline const char* const kB{i}[] = {{{', '.join(cstr(b) for b in r['bullets']) or cstr('')}}};")
        reps = [f"{{{cstr(p['ref'])}, {1 if p['kind'] == 'logging' else 0}, {cstr(title_of(d, p))}, {cstr(p['change'])}}}"
                for p in r["reports"] if p["ref"] not in d.get("prs", [])]
        out.append(f"inline const Report kR{i}[] = {{{', '.join(reps) or '{nullptr, 0, nullptr, nullptr}'}}};")
    out.append("inline const Release kReleases[] = {")
    for i, r in enumerate(rels):
        out.append(f"    {{{cstr(r['tag'])}, {cstr(r['date'])}, {cstr(r['summary'])}, kB{i}, {len(r['bullets']) if r['bullets'] else 0}, "
                   f"kR{i}, {sum(p['ref'] not in d.get('prs', []) for p in r['reports'])}}},")
    out.append("};")
    out.append(f"constexpr int kReleaseN = {len(rels)};")
    out.append("}  // namespace patchnotes")
    return "\n".join(out) + "\n"


def _tsv(s):
    return (s or "").replace("\t", " ").replace("\r", " ").replace("\n", " ").strip()


def render_dat(d):
    """Runtime patch notes table (mod/tools/menu/patchnotes.dat) read by Nioh3Menu.dll without recompiling."""
    rels = sorted(d["releases"], key=lambda r: ver_key(r["tag"]), reverse=True)[:KEEP]
    out = ["# patchnotes.dat - GENERATED by tools/gen_patch_notes.py from release/patch_notes.json"]
    for r in rels:
        out.append(f"R\t{_tsv(r['tag'])}\t{_tsv(r['date'])}\t{_tsv(r['summary'])}")
        for b in r["bullets"]:
            if _tsv(b):
                out.append(f"B\t{_tsv(b)}")
        for p in r["reports"]:
            if p["ref"] in d.get("prs", []):
                continue
            out.append(f"P\t{_tsv(p['ref'])}\t{1 if p['kind'] == 'logging' else 0}\t{_tsv(title_of(d, p))}\t{_tsv(p['change'])}")
    return "\n".join(out) + "\n"


def mod_version():
    if os.path.isfile(VERSION_FILE):
        v = open(VERSION_FILE, encoding="utf-8", errors="replace").read().strip()
        if re.fullmatch(r"\d+\.\d+\.\d+", v):
            return v
    m = re.search(r'#define MOD_VERSION "([^"]+)"', open(DLLMAIN, encoding="utf-8", errors="replace").read())
    return m.group(1) if m else ""


def main(argv=None):
    a = argparse.ArgumentParser()
    a.add_argument("--fetch", action="store_true")
    a.add_argument("--repo", default=PUBLIC)
    a.add_argument("--count", type=int, default=KEEP)
    a.add_argument("--notes")
    a.add_argument("--tag")
    a.add_argument("--date", default="")
    a.add_argument("--header", action="store_true", help="also regenerate the compiled fallback header mod/overlay/patchnotes_gen.h")
    a.add_argument("--check", action="store_true")
    o = a.parse_args(argv)
    d = load()
    if o.check:
        bad = []
        ver = mod_version()
        if not any(r["tag"].lstrip("v") == ver for r in d["releases"]):
            bad.append(f"STALE no patch notes for release version {ver}: run tools/gen_patch_notes.py --notes NOTES.md --tag v{ver}")
        have_dat = open(DAT, encoding="utf-8").read() if os.path.exists(DAT) else ""
        if have_dat != render_dat(d):
            bad.append("STALE mod/tools/menu/patchnotes.dat is not release/patch_notes.json's render: run tools/gen_patch_notes.py")
        for b in bad:
            print(b)
        if not bad:
            print(f"ok patch notes: {len(d['releases'])} releases, newest {d['releases'][0]['tag'] if d['releases'] else '-'}")
        return 1 if bad else 0
    if o.fetch:
        rels = gh_json(["release", "list", "-R", o.repo, "-L", str(o.count), "--json", "tagName,publishedAt"])
        for r in rels:
            body = gh_json(["release", "view", r["tagName"], "-R", o.repo, "--json", "body"])["body"]
            upsert(d, parse_notes(r["tagName"], body, r["publishedAt"]))
        fill_titles(d, o.repo)
    if o.notes:
        if not o.tag:
            a.error("--notes needs --tag")
        body = open(o.notes, encoding="utf-8").read()
        upsert(d, parse_notes(o.tag, body, o.date or datetime.date.today().isoformat()))
        try:
            fill_titles(d, o.repo)
        except Exception:
            pass
    if o.fetch or o.notes:
        save(d)
    with open(DAT, "w", encoding="utf-8", newline="\n") as f:
        f.write(render_dat(d))
    if o.header:
        with open(HEADER, "w", encoding="utf-8", newline="\n") as f:
            f.write(render(d))
    print(f"wrote {os.path.relpath(DAT, ROOT)}: {min(len(d['releases']), KEEP)} releases, "
          f"{sum(p['ref'] not in d.get('prs', []) for r in d['releases'][:KEEP] for p in r['reports'])} linked player reports")
    return 0


if __name__ == "__main__":
    sys.exit(main())

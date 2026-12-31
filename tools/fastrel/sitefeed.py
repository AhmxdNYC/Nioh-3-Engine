r"""sitefeed.py - the site's fallback/stable3.json for a release, generated from the FINAL asset hashes, checked with the updater's own
manifest validation, staged next to the live site source, and deployed only on request.

    py -I tools\fastrel\sitefeed.py stage  --sitelive DIR --out ASSETS_DIR --version 2.0.28 --news "..." --stage-dir DIR
    py -I tools\fastrel\sitefeed.py deploy --sitelive DIR --stage-dir DIR          (copies + npx vercel deploy --prod --yes)

Why the checks: the updater refuses a manifest whose news is longer than 240 characters (and since the site serves the fallback
verbatim when its version equals GitHub Latest, a 259-character line blocked every update in v2.0.27 for minutes); every file
line must carry the sha256 of the asset that is actually uploaded, under the new tag. stage() refuses anything the updater
would refuse (tools\updater\updater.py validate()), any file whose asset is missing from SHA256SUMS.txt, and a version
that is not the release's.
"""
import argparse
import importlib.util
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "release"))
import forge_app as app  # noqa: E402
from publish_github import PUBLIC_REPO  # noqa: E402

NEWS_MAX = 240
FEED = "stable3.json"  # the list of this tree's updater. stable2.json is for the updaters up to 2.0.30 and stays at 2.0.30 (site/api/latest.py)
LIVE = f"https://nioh3-mod-feedback.vercel.app/updates/{FEED}"
ROUTE = {"source": f"/updates/{FEED}", "destination": "/api/latest?kind=stable3"}  # in the live vercel.json, once


def updater_validate():
    spec = importlib.util.spec_from_file_location("updater_for_site", ROOT / "tools/updater/updater.py")
    m = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(ROOT / "tools/updater"))
    try:
        spec.loader.exec_module(m)
    finally:
        sys.path.remove(str(ROOT / "tools/updater"))
    return m.validate


def load_layout():
    spec = importlib.util.spec_from_file_location("stage_layout2_site", ROOT / "release/stage_layout2.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def build(raw: bytes, sums: dict, version: str, news: str, sl=None, split_files: bool = False) -> bytes:
    """the new fallback bytes from the current ones: version, news, every url moved to the new tag, every sha from sums.
    The file list follows the layout (release/stage_layout2.py SOURCES): an entry install_mod lists as RETIRED or RELOCATED
    goes (the updater retires the installed copy), a layout file the feed lacks is added under its flat asset name.
    split_files: the files are on the release files-vX.Y.Z (release/publish_github.py --split-files), not on vX.Y.Z.
    Keeps the file's indent, line endings and (when sorted) the name order."""
    if len(news) > NEWS_MAX or "\n" in news or "\r" in news:
        raise SystemExit(f"REFUSED: news must be one line of at most {NEWS_MAX} characters (got {len(news)}); "
                         "the updater rejects the whole manifest otherwise")
    d = json.loads(raw)
    said = lambda t: re.sub(r"^\s*\d+\.\d+\.\d+\s*:\s*", "", t or "").strip().casefold()
    if not re.match(re.escape(version) + r"\s*:\s*\S", news):
        raise SystemExit(f"REFUSED: news must start with '{version}: ' and say something: {news[:60]!r}")
    if d.get("version") != version and said(news) == said(d.get("news")):
        raise SystemExit("REFUSED: news repeats the previous release's news")  # 1.8.26-1.8.37 shipped 1.8.25's (#128383)
    if tuple(map(int, version.split("."))) < tuple(map(int, str(d.get("version", "0")).split("."))):
        raise SystemExit(f"REFUSED: the site already offers {d['version']}, higher than {version}")
    first = app.replaced_by_setup(str(d.get("version", "0.0.0"))) and not app.replaced_by_setup(version)  # the first list of the new layout
    d["version"], d["news"] = version, news
    sl = sl or load_layout()
    gone = set(sl.layout.RETIRED) | set(sl.layout.RELOCATED)
    was_sorted = [f["name"] for f in d["files"]] == sorted(f["name"] for f in d["files"])
    base_url = d["files"][0]["url"].rsplit("/", 1)[0] if d["files"] else ""
    if first:
        gone |= {f["name"] for f in d["files"]} - set(sl.layout.FILES)
    d["files"] = [f for f in d["files"] if f["name"] not in gone or f["name"] in sl.SOURCES]
    have = {f["name"] for f in d["files"]}
    for rel in sorted(set(sl.SOURCES) - have):
        d["files"].append({"name": rel, "sha256": "", "url": f"{base_url}/{sl.asset_name(rel)}"})
    exe = next((f for f in d["files"] if f["name"] == app.WINDOWS), None)
    if exe and app.new():  # about 60 MB each: no PC loads the app of the other system. Nothing on Linux unpacks the archive after an update (the
        d["files"] = [f for f in d["files"] if f["name"] != app.TARBALL]  # app there updates itself), and updaters skip a file for another "os";
        exe["os"] = "windows"                                             # those up to 2.0.28 do not read that and take it as before
    elif exe:
        exe.pop("os", None)
        if app.TARBALL in sums and all(f["name"] != app.TARBALL for f in d["files"]):  # back from the new app
            d["files"].append({"name": app.TARBALL, "sha256": "", "url": f"{base_url}/{app.TARBALL}"})
    if was_sorted:
        d["files"].sort(key=lambda f: f["name"])
    tag = ("files-v" if split_files else "v") + version
    for f in d["files"]:
        base = f["url"].rsplit("/", 1)[1]
        if base not in sums:
            raise SystemExit(f"REFUSED: {f['name']} -> {base} is not in SHA256SUMS.txt")
        # the address is written new, not taken over: the list on the site may still name the repo as it was called before
        f["url"] = f"https://github.com/{PUBLIC_REPO}/releases/download/{tag}/{base}"
        f["sha256"] = sums[base]
    nl = b"\r\n" if b"\r\n" in raw else b"\n"
    ind = 2 if raw.startswith(b"{" + nl + b'  "') else 1
    out = json.dumps(d, indent=ind, ensure_ascii=False).encode() + (nl if raw.endswith(nl) else b"")
    return out.replace(b"\n", b"\r\n") if nl == b"\r\n" else out


def stage(sitelive: Path, out: Path, version: str, news: str, stage_dir: Path, split_files: bool = False) -> Path:
    src = sitelive / "fallback" / FEED
    if not src.is_file():  # the first version after 2.0.30 starts from the old list: build() makes it follow the layout
        src = src.with_name("stable2.json")
        print(f"no {FEED} on the site yet: the first one is made from {src.name}")
    sums = {ln.split(None, 1)[1].strip(): ln.split()[0]
            for ln in (out / "SHA256SUMS.txt").read_text(encoding="utf-8").splitlines() if ln.strip()}
    data = build(src.read_bytes(), sums, version, news, split_files=split_files)
    m = json.loads(data)
    updater_validate()(m)  # exactly what every player's updater will run on it
    dst = stage_dir / "fallback" / FEED
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(data)
    print(f"staged {dst}: version {version}, {len(m['files'])} files, news {len(news)} chars, updater validate() OK")
    return dst


def check_site(sitelive: Path) -> None:
    """the site must serve the list under its address, and hold the old lists at 2.0.30"""
    routes = json.loads((sitelive / "vercel.json").read_text(encoding="utf-8")).get("rewrites", [])
    if ROUTE not in routes:
        raise SystemExit(f"REFUSED: {sitelive / 'vercel.json'} has no route for {FEED}: add {json.dumps(ROUTE)} to its rewrites")
    if '"stable3"' not in (sitelive / "api/latest.py").read_text(encoding="utf-8"):
        raise SystemExit("REFUSED: the site's api/latest.py does not know stable3: copy site/api/latest.py there")


def deploy(sitelive: Path, stage_dir: Path, backup: Path) -> None:
    """copy the staged fallback into the live site source (backup first) and deploy it to production"""
    src, live = stage_dir / "fallback" / FEED, sitelive / "fallback" / FEED
    json.loads(src.read_bytes())
    check_site(sitelive)
    if live.is_file():
        backup.mkdir(parents=True, exist_ok=True)
        shutil.copy2(live, backup / FEED)
    shutil.copy2(src, live)
    subprocess.run("npx vercel deploy --prod --yes", cwd=sitelive, shell=True, check=True)


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("mode", choices=("stage", "deploy"))
    a.add_argument("--sitelive", required=True, type=Path)
    a.add_argument("--stage-dir", required=True, type=Path)
    a.add_argument("--out", type=Path)
    a.add_argument("--version")
    a.add_argument("--news")
    a.add_argument("--backup", type=Path)
    a.add_argument("--split-files", action="store_true", help="the files are on files-vX.Y.Z (publish_github.py --split-files)")
    o = a.parse_args(argv)
    if o.mode == "stage":
        stage(o.sitelive, o.out, o.version, o.news, o.stage_dir, o.split_files)
    else:
        deploy(o.sitelive, o.stage_dir, o.backup or o.stage_dir / "backup")
    return 0


if __name__ == "__main__":
    sys.exit(main())

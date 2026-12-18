"""Publish a player release on GitHub. The ONLY allowed target is the public repo.

Why (#119235/#119244): v1.8.23 was first created with a bare `gh release create`, which
defaults to the checkout's origin (private AhmxdNYC/nioh3-engine), so players never saw it.

  py -I release/publish_github.py --tag v1.8.24 --notes NOTES.md --dir OUT_DIR [--repo R] [--dry-run]

Uploads every file in --dir listed in its SHA256SUMS.txt plus SHA256SUMS.txt itself
(stable.json stays site-only), marks Latest, then checks that every GitHub digest
matches. Refuses any --repo other than PUBLIC_REPO. Requires a human-approved release.

Source guard (#139520/#139528): v1.8.41..v1.8.46 were published while the public repo's main
still held the 1.8.40 source, so contributors had no source for six releases. Before any
upload, the public repo's --target must already carry this version's MOD_VERSION
(mod/Nioh3EngineFix/src/dllmain.cpp). Sync it first: tools/public_sync/sync_public.py.

Launch gate (#187316): v1.8.97's Nioh3-Setup.exe crashed at launch (no 'updater' module inside). Before any
upload, Nioh3-Setup.exe, Nioh3Updater.exe and *.pyz are run from an empty temp folder
(tools/setup/smoke_artifacts.py); a failure refuses the whole publish.

Asset fix on an existing release: --replace Nioh3-Setup.exe[,NAME] uploads only those files plus
SHA256SUMS.txt (gh release upload --clobber), then checks every listed digest on GitHub.
"""
import argparse, base64, hashlib, json, os, re, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAUNCHED = ("Nioh3-Setup.exe", "Nioh3Updater.exe")

PUBLIC_REPO = "AhmxdNYC/Nioh-3-Engine"


def check_repo(repo: str) -> str:
    if repo.strip().lower() != PUBLIC_REPO.lower():
        raise SystemExit(f"REFUSED: player releases go only to {PUBLIC_REPO}, not {repo!r}")
    return PUBLIC_REPO


VERSION_FILE = "mod/Nioh3EngineFix/src/dllmain.cpp"


def public_version(repo: str, ref: str) -> str:
    r = subprocess.run(["gh", "api", f"repos/{repo}/contents/{VERSION_FILE}?ref={ref}", "--jq", ".content"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"REFUSED: cannot read {VERSION_FILE} on {repo}@{ref}: {r.stderr.strip()}")
    m = re.search(r'#define MOD_VERSION "([^"]+)"', base64.b64decode(r.stdout).decode("utf-8", "replace"))
    return m[1] if m else ""


def check_source(tag: str, got: str, repo: str, ref: str) -> None:
    want = tag.lstrip("vV")
    if got != want:
        raise SystemExit(f"REFUSED: {repo}@{ref} has MOD_VERSION {got or 'none'!r}, not {want!r}. "
                         "Push the scrubbed source first (tools/public_sync/sync_public.py), then publish.")


def asset_list(out: Path) -> list:
    sums = out / "SHA256SUMS.txt"
    names = [ln.split(None, 1)[1].lstrip("*").strip() for ln in sums.read_text().splitlines() if ln.strip()]
    files = [out / n for n in names if n != "stable.json"] + [sums]
    for f in files:
        if not f.is_file():
            raise SystemExit(f"missing asset {f}")
    return files


def launch_gate(files: list) -> None:
    run = [f for f in files if f.name in LAUNCHED or f.suffix.lower() == ".pyz"]
    if os.name != "nt":
        run = [f for f in run if f.suffix.lower() == ".pyz"]
        print("launch gate: not on Windows, .exe files not run")
    if not run:
        return
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/setup/smoke_artifacts.py"), *map(str, run)])
    if r.returncode:
        raise SystemExit("REFUSED: an installer/updater file fails its clean-folder launch check (see above)")


def main(argv=None) -> int:
    a = argparse.ArgumentParser()
    a.add_argument("--tag", required=True); a.add_argument("--notes", required=True)
    a.add_argument("--dir", required=True); a.add_argument("--repo", default=PUBLIC_REPO)
    a.add_argument("--target", default="main"); a.add_argument("--dry-run", action="store_true")
    a.add_argument("--replace", default="", help="Comma list of asset names to re-upload on an existing release")
    o = a.parse_args(argv)
    repo = check_repo(o.repo)
    check_source(o.tag, public_version(repo, o.target), repo, o.target)
    files = asset_list(Path(o.dir))
    want = {f.name: "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    names = [n.strip() for n in o.replace.split(",") if n.strip()]
    unknown = [n for n in names if n not in want]
    if unknown:
        raise SystemExit(f"--replace {unknown}: not listed in SHA256SUMS.txt")
    up = [f for f in files if f.name in names or f.name == "SHA256SUMS.txt"] if names else files
    launch_gate(up)  # asset fix: only the files being uploaded; the rest are already public
    if o.replace:
        cmd = ["gh", "release", "upload", o.tag, "-R", repo, "--clobber", *map(str, up)]
        print(("DRY RUN: " if o.dry_run else "") + " ".join(cmd[:6]) + f" ... ({len(up)} assets: "
              + ", ".join(f.name for f in up) + ")")
    else:
        cmd = ["gh", "release", "create", o.tag, "-R", repo, "--target", o.target, "--title", o.tag,
               "--notes-file", o.notes, "--latest", *map(str, files)]
        print(("DRY RUN: " if o.dry_run else "") + " ".join(cmd[:9]) + f" ... ({len(files)} assets)")
    if o.dry_run:
        return 0
    subprocess.run(cmd, check=True)
    got = json.loads(subprocess.run(["gh", "release", "view", o.tag, "-R", repo, "--json", "assets"],
                                    check=True, capture_output=True, text=True).stdout)
    got = {x["name"]: x.get("digest") for x in got["assets"]}
    bad = [n for n in want if got.get(n) != want[n]]
    print(f"{repo} {o.tag}: {len(want) - len(bad)}/{len(want)} digests match" + (f"; BAD {bad}" if bad else ""))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())

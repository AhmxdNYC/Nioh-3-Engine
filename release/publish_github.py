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

Version guard: a contributor published v2.0.28 while our own unreleased tree also said 2.0.28. A version that has a tag or a published
release on the public repo, or is not higher than every one there, is refused, in a dry run too (release.py asks before it builds).
A list that cannot be read refuses as well.

Launch gate (#187316): v1.8.97's Nioh3-Setup.exe crashed at launch (no 'updater' module inside). Before any
upload, Nioh3-Setup.exe, Nioh3Updater.exe and *.pyz are run from an empty temp folder
(tools/setup/smoke_artifacts.py); a failure refuses the whole publish.

Asset fix on an existing release: --replace Nioh3-Setup.exe[,NAME] uploads only those files plus
SHA256SUMS.txt (gh release upload --clobber), then checks every listed digest on GitHub.

Uploads (tools/fast-release): a new release is created as a DRAFT with no assets, the assets go up in parallel
(--upload-jobs, default 4), each with --upload-retries retries and backoff (gh release upload --clobber, so a retry replaces a
half-written asset), then every digest is checked on the draft and only then is it published and marked Latest. Players
never see a release with missing or wrong files. v2.0.24 lost a whole publish to one HTTP 408; now that asset is retried.
If an asset still fails, the draft stays unpublished: rerun the same command with --resume to upload only the assets whose
digest is missing or wrong, then publish.
"""
import argparse, base64, hashlib, json, os, re, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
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


def version_key(tag: str):
    m = re.fullmatch(r"[vV]?(\d+)\.(\d+)\.(\d+)", tag.strip())
    return tuple(map(int, m.groups())) if m else None


def public_tags(repo: str) -> list:
    """every git tag and every published release (a draft has no tag yet and does not count) of the public repo"""
    out = []
    for what, jq in (("releases", ".[] | select(.draft | not) | .tag_name"), ("tags", ".[].name")):
        r = subprocess.run(["gh", "api", "--paginate", f"repos/{repo}/{what}?per_page=100", "--jq", jq], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"REFUSED: cannot read the {what} of {repo}, so the version cannot be checked: {r.stderr.strip()[-300:]}")
        out += r.stdout.split()
    return out


def check_new_version(tag: str, taken: list, repo: str) -> None:
    want = version_key(tag)
    if not want:
        raise SystemExit(f"REFUSED: {tag!r} is not a version like v1.2.3")
    have = {k: t for t in taken if (k := version_key(t))}
    if not have:
        raise SystemExit(f"REFUSED: {repo} lists no version at all, so {tag} cannot be compared")
    top = max(have)
    if want in have:
        raise SystemExit(f"REFUSED: {have[want]} is already published on {repo}. The next release needs a number above {have[top]}")
    if want < top:
        raise SystemExit(f"REFUSED: {tag} is not higher than {have[top]}, the newest on {repo}")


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


def upload_all(files: list, upload_one, jobs: int = 4, retries: int = 3, sleep=time.sleep, delays=(5, 15, 45, 90)) -> list:
    """Upload every file with upload_one(path) -> (ok, message), up to jobs at a time, retrying each failure up to retries
    times with backoff. Returns the names that still failed (empty = all uploaded)."""
    def one(f):
        for attempt in range(retries + 1):
            ok, msg = upload_one(f)
            if ok:
                print(f"  uploaded {f.name}" + (f" (attempt {attempt + 1})" if attempt else ""), flush=True)
                return None
            print(f"  upload {f.name} failed (attempt {attempt + 1}/{retries + 1}): {msg.strip()[-300:]}", flush=True)
            if attempt < retries:
                sleep(delays[min(attempt, len(delays) - 1)])
        return f.name
    with ThreadPoolExecutor(max_workers=max(1, jobs)) as ex:
        return [n for n in ex.map(one, files) if n]


def gh_upload(tag: str, repo: str):
    def up(f):
        r = subprocess.run(["gh", "release", "upload", tag, "-R", repo, "--clobber", str(f)], capture_output=True, text=True)
        return r.returncode == 0, (r.stderr or r.stdout)
    return up


def find_release(repo: str, tag: str, tries: int = 1, sleep=time.sleep):
    """the release (draft or not) whose tag_name is tag, from the REST list (drafts have no git tag yet), or None.
    tries > 1: a just-created draft can take a few seconds to show up in the list (seen on 2026-12-20), so look again."""
    for n in range(max(1, tries)):
        if n:
            sleep(2)
        r = subprocess.run(["gh", "api", f"repos/{repo}/releases?per_page=50"], check=True, capture_output=True, text=True)
        rel = next((x for x in json.loads(r.stdout) if x.get("tag_name") == tag), None)
        if rel:
            return rel
    return None


def remote_digests(repo: str, rid) -> dict:
    r = subprocess.run(["gh", "api", "--paginate", "--slurp", f"repos/{repo}/releases/{rid}/assets?per_page=100"],
                       check=True, capture_output=True, text=True)
    return {x["name"]: x.get("digest") for page in json.loads(r.stdout) for x in page}


def main(argv=None) -> int:
    a = argparse.ArgumentParser()
    a.add_argument("--tag", required=True); a.add_argument("--notes", required=True)
    a.add_argument("--dir", required=True); a.add_argument("--repo", default=PUBLIC_REPO)
    a.add_argument("--target", default="main"); a.add_argument("--dry-run", action="store_true")
    a.add_argument("--replace", default="", help="Comma list of asset names to re-upload on an existing release")
    a.add_argument("--upload-jobs", type=int, default=4, help="parallel asset uploads (default 4)")
    a.add_argument("--upload-retries", type=int, default=3, help="retries per asset after the first try (default 3)")
    a.add_argument("--source-pending", action="store_true", help="with --dry-run only (release.py --bench): a public source not yet "
                   "at the tag is reported as 'would refuse' and the dry run goes on; a real publish always stops there")
    a.add_argument("--resume", action="store_true", help="reuse the existing unpublished draft; upload only assets whose digest "
                   "is missing or wrong, then publish")
    o = a.parse_args(argv)
    repo = check_repo(o.repo)
    if o.source_pending and not o.dry_run:
        raise SystemExit("REFUSED: --source-pending is for --dry-run only")
    if not o.replace:  # --replace fixes a file of a release that is public already
        check_new_version(o.tag, public_tags(repo), repo)
    try:
        check_source(o.tag, public_version(repo, o.target), repo, o.target)
    except SystemExit as e:
        if not o.source_pending:
            raise
        print(f"DRY RUN: a real publish would stop here: {e}")
    files = asset_list(Path(o.dir))
    want = {f.name: "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    names = [n.strip() for n in o.replace.split(",") if n.strip()]
    unknown = [n for n in names if n not in want]
    if unknown:
        raise SystemExit(f"--replace {unknown}: not listed in SHA256SUMS.txt")
    up = [f for f in files if f.name in names or f.name == "SHA256SUMS.txt"] if names else files
    launch_gate(up)  # asset fix: only the files being uploaded; the rest are already public
    if o.replace:
        print(("DRY RUN: " if o.dry_run else "") + f"gh release upload {o.tag} -R {repo} --clobber ... ({len(up)} assets, "
              f"{o.upload_jobs} at a time, {o.upload_retries} retries each: " + ", ".join(f.name for f in up) + ")")
        if o.dry_run:
            return 0
        failed = upload_all(up, gh_upload(o.tag, repo), o.upload_jobs, o.upload_retries)
        if failed:
            print(f"FAILED uploads after retries: {failed}; rerun the same --replace command")
            return 1
        return check_digests(repo, o.tag, want, published=True)
    print(("DRY RUN: " if o.dry_run else "") + f"gh release create {o.tag} -R {repo} --target {o.target} --draft (no assets), then "
          f"{len(files)} assets, {o.upload_jobs} at a time, {o.upload_retries} retries each, digest check, publish + Latest")
    if o.dry_run:
        return 0
    rel = find_release(repo, o.tag)
    if rel and not rel.get("draft"):
        raise SystemExit(f"REFUSED: {o.tag} is already published on {repo}; use --replace NAME to fix an asset")
    if rel and not o.resume:
        raise SystemExit(f"REFUSED: an unpublished draft for {o.tag} exists (id {rel['id']}); rerun with --resume, or delete it")
    if not rel:
        subprocess.run(["gh", "release", "create", o.tag, "-R", repo, "--target", o.target, "--title", o.tag,
                        "--notes-file", o.notes, "--draft"], check=True)
        rel = find_release(repo, o.tag, tries=10)
        if not rel:
            raise SystemExit(f"draft for {o.tag} not found after create")
    have = remote_digests(repo, rel["id"])
    todo = [f for f in files if have.get(f.name) != want[f.name]]
    print(f"draft {rel['id']}: {len(files) - len(todo)} assets already correct, uploading {len(todo)}")
    failed = upload_all(todo, gh_upload(o.tag, repo), o.upload_jobs, o.upload_retries)
    if failed:
        print(f"FAILED uploads after retries: {failed}. The release stays an unpublished draft; rerun with --resume.")
        return 1
    have = remote_digests(repo, rel["id"])
    bad = [n for n in want if have.get(n) != want[n]]
    print(f"{repo} {o.tag} (draft): {len(want) - len(bad)}/{len(want)} digests match" + (f"; BAD {bad}" if bad else ""))
    if bad:
        print("not published; rerun with --resume")
        return 1
    subprocess.run(["gh", "api", "-X", "PATCH", f"repos/{repo}/releases/{rel['id']}", "-F", "draft=false",
                    "-f", "make_latest=true"], check=True, capture_output=True)
    return check_digests(repo, o.tag, want, published=True)


def check_digests(repo: str, tag: str, want: dict, published: bool) -> int:
    got = json.loads(subprocess.run(["gh", "release", "view", tag, "-R", repo, "--json", "assets,isDraft"],
                                    check=True, capture_output=True, text=True).stdout)
    if published and got.get("isDraft"):
        print(f"{tag} is still a draft")
        return 1
    got = {x["name"]: x.get("digest") for x in got["assets"]}
    bad = [n for n in want if got.get(n) != want[n]]
    print(f"{repo} {tag}: {len(want) - len(bad)}/{len(want)} digests match" + (f"; BAD {bad}" if bad else ""))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())

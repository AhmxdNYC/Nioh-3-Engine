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

Two releases (--split-files, off by default; release/github-page/DOWNLOADS.md): players see only the files they need on vX.Y.Z. The single
files the updater fetches go to files-vX.Y.Z, published first and as a pre-release: it is never Latest, and Mod Forge skips pre-releases.
Not before the site reads that release (site/api/latest.py): it asks the live site and refuses otherwise.

An update of single mods (--without-forge, needs --split-files): Mod Forge is still the one of an earlier release, and it knows its version only
as a number in the program. On the page of a newer release it would be offered, downloaded and offered again at every start. So both programs
stay off the page; Mod Forge finds no newer one and is quiet. Without the switch a program that does not carry the release's version is refused.
"""
import argparse, base64, hashlib, json, os, re, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAUNCHED = ("Nioh3-Setup.exe", "Nioh3Updater.exe")

PUBLIC_REPO = "AhmxdNYC/Nioh-3-Engine-Mod-Forge"
SITE = "https://nioh3-mod-feedback.vercel.app"
SUMS = "SHA256SUMS.txt"
# --split-files: what stays on the player's release page, with the text GitHub shows for it. The file name does not change, and
# Mod Forge finds its own update by that name (forge-core/UpdateCheck.cs), so Nioh3ModForge.* must stay on the Latest release.
PLAYER_FILES = (
    (r"Nioh3-Setup\.exe", "Windows: {}"),
    (r"Nioh3-Setup-Linux\.pyz", "Linux, Steam Deck, ROG Ally: {}"),
    (r"Nioh3-\d+\.\d+\.\d+-(full-install|manual-setup)\.zip", "Manual install: {}"),
    (r"Nioh3-\d+\.\d+\.\d+-linux\.zip", "Manual install, Linux: {}"),
    (r"Nioh3ModForge(\.exe|-Linux)", "Only for Mod Forge's own update: {}"),
)
# The updater's list has these two as well, so the files release holds everything in that list.
IN_BOTH = ("Nioh3ModForge.exe", "Nioh3-Mod-Forge-Linux.tar.gz")
FORGE_PROGRAMS = ("Nioh3ModForge.exe", "Nioh3ModForge-Linux")  # what Mod Forge updates itself with: forge-core/SelfUpdate.cs AssetName
FILES_NOTES = ("Single files for the automatic updater. **You don't need anything here.**\n\n"
               "Download Nioh 3 Engine / Mod Forge from the [latest release](https://github.com/{repo}/releases/latest).\n")
MODS_TAG = "mods-latest"


def check_repo(repo: str) -> str:
    if repo.strip().lower() != PUBLIC_REPO.lower():
        raise SystemExit(f"REFUSED: player releases go only to {PUBLIC_REPO}, not {repo!r}")
    return PUBLIC_REPO


VERSION_FILE = "release/VERSION"


def public_version(repo: str, ref: str) -> str:
    r = subprocess.run(["gh", "api", f"repos/{repo}/contents/{VERSION_FILE}?ref={ref}", "--jq", ".content"],
                       capture_output=True, text=True)
    if r.returncode == 0:
        got = base64.b64decode(r.stdout).decode("utf-8", "replace").strip()
        if re.fullmatch(r"\d+\.\d+\.\d+", got):
            return got
    r2 = subprocess.run(["gh", "api", f"repos/{repo}/contents/mod/Nioh3EngineFix/src/dllmain.cpp?ref={ref}", "--jq", ".content"],
                        capture_output=True, text=True)
    if r2.returncode != 0:
        raise SystemExit(f"REFUSED: cannot read {VERSION_FILE} on {repo}@{ref}: {r.stderr.strip()}")
    m = re.search(r'#define MOD_VERSION "([^"]+)"', base64.b64decode(r2.stdout).decode("utf-8", "replace"))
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


def player_label(name: str):
    """the text on the release page for a file a player needs, None for every other file"""
    return next((text.format(name) for pattern, text in PLAYER_FILES if re.fullmatch(pattern, name)), None)


def check_forge(tag: str, files: list, without: bool) -> None:
    """the page has the Mod Forge of this very version, or --without-forge was said and the program really is an earlier one"""
    version = tag.lstrip("vV")
    exe = next((f for f in files if f.name == FORGE_PROGRAMS[0]), None)
    if not exe:
        raise SystemExit(f"REFUSED: {FORGE_PROGRAMS[0]} is missing: the updater's list needs it, also with --without-forge")
    own = f"{version}\0".encode("utf-16-le") in exe.read_bytes()  # ForgeAppVersion, as package.forge_exe_version_ok looks for it
    if without and own:
        raise SystemExit(f"REFUSED: --without-forge, but {exe.name} is version {version}: players would never get it")
    if not without and not own:
        raise SystemExit(f"REFUSED: {exe.name} is not version {version}. On this page Mod Forge would offer it again at every start. "
                         "Build it for this release, or leave it off the page with --without-forge")


def split_files(files: list, work: Path, without_forge: bool = False) -> tuple:
    """(files of the player's release, files of the updater's release), each with a SHA256SUMS.txt of its own in work"""
    rest = [f for f in files if f.name != SUMS]
    player = [f for f in rest if player_label(f.name) and not (without_forge and f.name in FORGE_PROGRAMS)]
    updater = [f for f in rest if not player_label(f.name) or f.name in IN_BOTH]
    names = {f.name for f in player}
    need = {"Nioh3-Setup.exe", "Nioh3-Setup-Linux.pyz"} | (set() if without_forge else {"Nioh3ModForge.exe"})
    if need - names or not any(n.endswith(("-full-install.zip", "-manual-setup.zip")) for n in names):
        raise SystemExit(f"REFUSED: the player's release would miss a file: has {sorted(names)}")
    out = []
    for kind, group in (("player", player), ("updater", updater)):
        d = work / kind
        d.mkdir(parents=True, exist_ok=True)
        (d / SUMS).write_text("".join(f"{hashlib.sha256(f.read_bytes()).hexdigest()}  {f.name}\n" for f in group), encoding="utf-8", newline="\n")
        out.append(group + [d / SUMS])
    return tuple(out)


def site_ready(get=None) -> bool:
    """does the live site look for the updater's files on files-vX.Y.Z? It says so in a header (site/api/latest.py)"""
    def head():
        import urllib.request
        with urllib.request.urlopen(SITE + "/updates/stable2.json", timeout=20) as r:
            return r.headers.get("X-Nioh3-Files-Release", "")
    try:
        return (get or head)() == "1"
    except OSError:
        return False


def check_zip_names(tag: str, names) -> None:
    """Mod Forge up to 2.0.30 would unpack such a zip over the old folders: no newer version may have one"""
    sys.path.insert(0, str(ROOT / "release"))
    import forge_app
    bad = forge_app.old_forge_would_take(names) if not forge_app.replaced_by_setup(tag.lstrip("vV")) else []
    if bad:
        raise SystemExit(f"REFUSED: the Mod Forge that players have would unpack {bad} over the old folders. The zip is called "
                         f"{forge_app.manual_zip(tag.lstrip('vV'))} now")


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


def gh_upload(tag: str, repo: str, labels: bool = False):
    def up(f):
        label = player_label(f.name) if labels else None
        r = subprocess.run(["gh", "release", "upload", tag, "-R", repo, "--clobber", str(f) + (f"#{label}" if label else "")],
                           capture_output=True, text=True)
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
    a.add_argument("--split-files", action="store_true", help="the updater's single files go to a pre-release files-vX.Y.Z, players see "
                   "only the files they need (release/github-page/DOWNLOADS.md)")
    a.add_argument("--without-forge", action="store_true", help="an update of single mods: Mod Forge did not change, so its two programs are "
                   "not on the player's page (needs --split-files)")
    a.add_argument("--resume", action="store_true", help="reuse the existing unpublished draft; upload only assets whose digest "
                   "is missing or wrong, then publish")
    a.add_argument("--skip-mod-packages", action="store_true", help="do not sync staged mods/ individual mod & pack zips to mods-latest")
    o = a.parse_args(argv)
    repo = check_repo(o.repo)
    if o.split_files and o.replace:
        raise SystemExit("REFUSED: --replace works on one release; run it without --split-files and with the --dir and --tag of that release")
    if o.without_forge and (o.replace or not o.split_files):
        raise SystemExit("REFUSED: --without-forge goes with --split-files and a new release")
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
    check_zip_names(o.tag, [f.name for f in files])
    want = {f.name: "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    if o.split_files:
        check_forge(o.tag, files, o.without_forge)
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
    if o.split_files:
        with tempfile.TemporaryDirectory() as tmp:
            rc = publish_split(o, repo, files, Path(tmp))
    else:
        rc = publish_one(o, repo, o.tag, files, want, Path(o.notes))
    if rc == 0 and not o.skip_mod_packages:
        mods_dir = Path(o.dir) / "mods"
        if (mods_dir / SUMS).is_file():
            rc = publish_mod_packages(o, repo, mods_dir)
    return rc


def publish_mod_packages(o, repo: str, mods_dir: Path) -> int:
    """Diff-only sync of staged individual mod & pack ZIPs to rolling pre-release `mods-latest` (#226291).

    Always published as a pre-release (never Latest) so old Mod Forge skips it and README.md's
    permanent `releases/download/mods-latest/*.zip` links stay up to date automatically on every path.
    """
    sys.path.insert(0, str(ROOT / "release"))
    import mod_packages  # noqa: E402
    files = asset_list(mods_dir)
    want = {f.name: "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    ver = o.tag.lstrip("vV")
    title = f"Individual Mods & Packs (v{ver})"
    if o.dry_run:
        print(f"\nDRY RUN: sync {len(files)} individual mod & pack assets to rolling pre-release {MODS_TAG} on {repo} "
              f"(diff-only upload, prerelease=true, make_latest=false)")
        return 0
    rel = find_release(repo, MODS_TAG)
    with tempfile.TemporaryDirectory() as tmp:
        notes_file = Path(tmp) / "mods-notes.md"
        notes_file.write_text(mod_packages.release_notes_markdown(ver), encoding="utf-8")
        if not rel:
            subprocess.run(
                ["gh", "release", "create", MODS_TAG, "-R", repo, "--target", o.target,
                 "--title", title, "--notes-file", str(notes_file), "--prerelease"],
                check=True,
            )
            rel = find_release(repo, MODS_TAG, tries=10)
            if not rel:
                raise SystemExit(f"rolling release {MODS_TAG} not found after create")
        have = remote_digests(repo, rel["id"])
        todo = [f for f in files if have.get(f.name) != want[f.name]]
        stale = sorted(n for n in have if n not in want)
        print(f"{MODS_TAG} (id {rel['id']}): {len(files) - len(todo)} assets already up to date, "
              f"uploading {len(todo)}, removing {len(stale)} stale")
        if todo:
            failed = upload_all(todo, gh_upload(MODS_TAG, repo), o.upload_jobs, o.upload_retries)
            if failed:
                print(f"FAILED {MODS_TAG} uploads after retries: {failed}")
                return 1
        for name in stale:
            subprocess.run(["gh", "release", "delete-asset", MODS_TAG, name, "-R", repo, "--yes"], check=True)
        subprocess.run(
            ["gh", "api", "-X", "PATCH", f"repos/{repo}/releases/{rel['id']}",
             "-f", f"name={title}", "-f", f"body={notes_file.read_text(encoding='utf-8')}",
             "-F", "draft=false", "-F", "prerelease=true", "-f", "make_latest=false"],
            check=True, capture_output=True,
        )
    return check_digests(repo, MODS_TAG, want, published=True)


def publish_split(o, repo: str, files: list, work: Path) -> int:
    """the updater's files first: when the player's release appears, everything it points to is there"""
    if not site_ready():
        text = f"{SITE} does not read files-vX.Y.Z yet (site/api/latest.py): updates would stop. Deploy the site first."
        if not o.dry_run:
            raise SystemExit("REFUSED: " + text)
        print("DRY RUN: a real publish would stop here: " + text)
    player, updater = split_files(files, work, o.without_forge)
    if o.without_forge:
        print(f"--without-forge: {' and '.join(FORGE_PROGRAMS)} are not on the page of {o.tag}")
    notes = work / "files-notes.md"
    notes.write_text(FILES_NOTES.format(repo=repo), encoding="utf-8")
    digests = lambda group: {f.name: "sha256:" + hashlib.sha256(f.read_bytes()).hexdigest() for f in group}
    files_tag = "files-v" + o.tag.lstrip("vV")
    if o.dry_run:
        for tag, group in ((files_tag, updater), (o.tag, player)):
            print(f"\n{tag}: {len(group)} files")
            for f in group:
                print("  " + ((player_label(f.name) if tag == o.tag else None) or f.name))
    done = publish_one(o, repo, files_tag, updater, digests(updater), notes, latest=False)
    return done or publish_one(o, repo, o.tag, player, digests(player), Path(o.notes), labels=True)


def publish_one(o, repo: str, tag: str, files: list, want: dict, notes: Path, latest: bool = True, labels: bool = False) -> int:
    """one release: draft, uploads, digest check, then public. latest=False: a pre-release, which is never Latest"""
    print(("DRY RUN: " if o.dry_run else "") + f"gh release create {tag} -R {repo} --target {o.target} --draft (no assets), then "
          f"{len(files)} assets, {o.upload_jobs} at a time, {o.upload_retries} retries each, digest check, publish + {'Latest' if latest else 'pre-release'}")
    if o.dry_run:
        return 0
    rel = find_release(repo, tag)
    if rel and not rel.get("draft"):
        if not latest and o.resume:  # the updater's files went up in the run that failed later
            return check_digests(repo, tag, want, published=True)
        raise SystemExit(f"REFUSED: {tag} is already published on {repo}; use --replace NAME to fix an asset")
    if rel and not o.resume:
        raise SystemExit(f"REFUSED: an unpublished draft for {tag} exists (id {rel['id']}); rerun with --resume, or delete it")
    if not rel:
        subprocess.run(["gh", "release", "create", tag, "-R", repo, "--target", o.target, "--title",
                        tag if latest else f"Updater files {tag[len('files-'):]} (not a download for players)", "--notes-file", str(notes), "--draft"], check=True)
        rel = find_release(repo, tag, tries=10)
        if not rel:
            raise SystemExit(f"draft for {tag} not found after create")
    have = remote_digests(repo, rel["id"])
    todo = [f for f in files if have.get(f.name) != want[f.name]]
    print(f"draft {rel['id']}: {len(files) - len(todo)} assets already correct, uploading {len(todo)}")
    failed = upload_all(todo, gh_upload(tag, repo, labels), o.upload_jobs, o.upload_retries)
    if failed:
        print(f"FAILED uploads after retries: {failed}. The release stays an unpublished draft; rerun with --resume.")
        return 1
    have = remote_digests(repo, rel["id"])
    bad = [n for n in want if have.get(n) != want[n]]
    print(f"{repo} {tag} (draft): {len(want) - len(bad)}/{len(want)} digests match" + (f"; BAD {bad}" if bad else ""))
    if bad:
        print("not published; rerun with --resume")
        return 1
    shown = ["-f", "make_latest=true"] if latest else ["-f", "make_latest=false", "-F", "prerelease=true"]
    subprocess.run(["gh", "api", "-X", "PATCH", f"repos/{repo}/releases/{rel['id']}", "-F", "draft=false", *shown],
                   check=True, capture_output=True)
    return check_digests(repo, tag, want, published=True)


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

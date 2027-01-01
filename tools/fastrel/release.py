r"""release.py - the whole release pipeline, timed: plan -> build + test -> package -> publish -> site -> smoke, overlapped where
that is safe. Nothing public happens without --publish (and the site needs --deploy-site too).

    py tools\fastrel\release.py --version 2.0.28 --prev-dir C:\uo-rel227\out --sitelive D:\uo-scratch\sitelive
                                --news "2.0.28: ..." [--notes release\notes-v2.0.28.md] [--work DIR] [--jobs N]
                                [--linux-ci-ref BRANCH] [--publish [--deploy-site]] [--timings FILE]

Timeline (EngineFix-only fix):
  version      refused when the public repo has it already (tag or release) or has a higher one.
  setup+plan   fastrel plan against the previous tag; the previous release's assets (--prev-dir, else downloaded) are checked
               against the digests GitHub reports for that release: only then may any byte of them be reused. Before that
               release\check_release.py --source: a stale generated table (ini defaults, patch notes, versions) stops here.
  build+test   fastrel jobs (unchanged rules: every any-build pattern test, updater tests, catalog, publish guard, ...).
               Mod Forge: the Windows exe is rebuilt + selftested whenever launcher\shrine changed (the version bump does);
               the Linux tarball is reused when the plan says so (no Linux CI) - see fastrel.forge_plan(). --bench without
               --linux-ci-ref builds a LOCAL STAND-IN instead (this tree's sources + the previous native binary; timing only,
               never shippable, refused with --publish: linux_mode()).
  package      starts as soon as every BUILD job has passed (the remaining test suites keep running): package.py
               (incremental zips, previous bytes for everything unchanged, Setup exe/pyz in parallel).
  publish      only after every test passed and the package is staged: publish_github.py (source guard, launch gate,
               draft, parallel retried uploads, digest check, then Latest). Without --publish: the same guards as a dry run.
  site         fallback stable3.json is generated from the final hashes and validated while the uploads run; deployed
               the moment the uploads are verified (--deploy-site).
  smoke        right after the deploy: scratch-folder update from the previous full install (live with --publish,
               else against the staged bytes).
A failure anywhere stops everything after it; nothing is published unless every gate before it passed.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import fastrel  # noqa: E402
sys.path.insert(0, str(fastrel.ROOT / "release"))
import forge_app  # noqa: E402
import package  # noqa: E402
import sitefeed  # noqa: E402
import smoke  # noqa: E402

ROOT = fastrel.ROOT
PUBLIC = fastrel.PUBLIC_REPO
UPDATER_EXE_INPUTS = ("tools/updater/updater.py", "release/install_mod.py", "release/engine_layout.py", "tools/updater/build-windows.ps1")


class Timeline:
    def __init__(self):
        self.t0, self.rows, self.lock = time.time(), [], threading.Lock()

    def add(self, stage, start, end=None):
        end = end or time.time()
        with self.lock:
            self.rows.append(dict(stage=stage, start=round((start - self.t0) / 60, 3), dur=round((end - start) / 60, 3)))
        print(f"== {stage}: {round((start - self.t0) / 60, 2)} -> {round((end - self.t0) / 60, 2)} min", flush=True)


def release_digests(tag: str):
    """{name: digest} of a release, None when there is no such release"""
    r = subprocess.run(["gh", "api", f"repos/{PUBLIC}/releases/tags/{tag}", "--jq", "[.assets[] | {name, digest}]"],
                       capture_output=True, text=True)
    if r.returncode:
        if "404" in r.stderr:
            return None
        raise SystemExit(f"cannot read the release {tag}: {r.stderr.strip()[-300:]}")
    return {a["name"]: a["digest"] for a in json.loads(r.stdout)}


def prev_digests(tag: str) -> dict:
    """with those of files-<tag>, when the previous release was split (publish_github.py --split-files)"""
    player, updater = release_digests(tag), release_digests("files-" + tag)
    if player is None:
        raise SystemExit(f"no release {tag}")
    if not updater:
        return player
    both = {**updater, **player}
    both.pop("SHA256SUMS.txt", None)  # each of the two has its own; the previous output folder has the one for all files
    return both


def fetch_prev(tag: str, dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    sums = {}
    for t in ("files-" + tag, tag):
        if release_digests(t) is None and t != tag:
            continue
        (dest / "SHA256SUMS.txt").unlink(missing_ok=True)
        subprocess.run(["gh", "release", "download", t, "-R", PUBLIC, "-D", str(dest), "--skip-existing"], check=True)
        sums.update(package.read_sums((dest / "SHA256SUMS.txt").read_text(encoding="utf-8")))
    (dest / "SHA256SUMS.txt").write_text("".join(f"{h}  {n}\n" for n, h in sorted(sums.items())), encoding="utf-8", newline="\n")
    # Best-effort: fetch rolling individual mod & pack zips (mods-latest) so fast-path package.py reuses unchanged zips!
    if release_digests("mods-latest") is not None:
        mods_dest = dest / "mods"
        mods_dest.mkdir(parents=True, exist_ok=True)
        (mods_dest / "SHA256SUMS.txt").unlink(missing_ok=True)
        (mods_dest / "mods-manifest.json").unlink(missing_ok=True)
        got = subprocess.run(["gh", "release", "download", "mods-latest", "-R", PUBLIC, "-D", str(mods_dest), "--skip-existing"])
        if got.returncode:  # half a download must not pass as the last release: every zip is built anew then
            print(f"mods-latest could not be downloaded (gh exit {got.returncode}): every mod and pack zip is built anew")
            shutil.rmtree(mods_dest)


def publish_step(o, out: Path) -> None:
    """publish_github.py: always its guards + launch gate (dry run); the real thing only with --publish"""
    sys.path.insert(0, str(ROOT / "release"))
    import publish_github as pg
    notes = str(o.notes or ROOT / f"release/notes-v{o.version}.md")
    args = ["--tag", "v" + o.version, "--notes", notes, "--dir", str(out), "--upload-jobs", str(o.upload_jobs)]
    if o.split_files:
        args.append("--split-files")
    if o.reuse_forge:  # Mod Forge of an earlier version: on the new page it would be offered again at every start
        args.append("--without-forge")
    if o.publish:  # the real run has every guard of the dry run (source guard, launch gate) before its first upload
        if pg.main(args):
            raise SystemExit("publish failed: the release stays an unpublished draft; rerun publish_github.py with --resume")
        fastrel.record_source("v" + o.version)
        print(f"{fastrel.SOURCES.name}: v{o.version} is this commit. Commit that file: the next release is compared with it")
        return
    # --bench: the public source is only pushed for a real release; the bench reports that guard and times the rest
    if pg.main(args + ["--dry-run"] + (["--source-pending"] if o.bench else [])):
        raise SystemExit("publish dry run failed")
    upload_hook(out, o.upload_jobs)


def upload_hook(out: Path, jobs: int) -> None:
    """no --publish: nothing is uploaded (the bench replaces this with a private-draft upload)"""
    print("no --publish: uploads skipped")


def deploy_hook(o, stage_dir: Path) -> None:
    if o.publish and o.deploy_site:
        sitefeed.deploy(Path(o.sitelive), stage_dir, Path(o.work) / "site-backup")
    else:
        print("site: staged only (needs --publish --deploy-site)")


def wait_live(version: str, limit_s: int = 1500) -> None:
    """the edge cache can keep the old list for up to ~20 min (v2.0.17): poll until it says version"""
    import urllib.request
    t0 = time.time()
    while time.time() - t0 < limit_s:
        try:
            with urllib.request.urlopen(sitefeed.LIVE + f"?t={int(time.time())}", timeout=20) as r:
                if json.loads(r.read()).get("version") == version:
                    print(f"live {sitefeed.FEED} says {version} after {time.time() - t0:.0f} s")
                    return
        except OSError:
            pass
        time.sleep(15)
    print(f"live {sitefeed.FEED} still not {version} after {limit_s} s; the smoke test will fail")


def reuse_forge_gate(changed: list) -> None:
    """--reuse-forge keeps the previous Mod Forge: nothing that goes into it may have changed since that release"""
    src = [f for f in changed if fastrel.is_forge_source(f) or f.startswith(("launcher/forge-app/", "launcher/shrine/linux/"))]
    if src:
        raise SystemExit(f"REFUSED: --reuse-forge, but Mod Forge changed since the previous release: {', '.join(src[:6])}")


def linux_mode(forge: dict, ci_ref, bench: bool, publish: bool, reuse=False) -> str:
    """'ci' (Linux CI on --linux-ci-ref), 'reuse' (previous tarball, proven unchanged) or 'standin' (bench only: this tree's sources +
    the previous native binary, built locally; never shippable). Refuses a rebuild without CI outside --bench, and any stand-in that
    could publish. 'new': the new app, built here for both systems (release/forge_app.py)."""
    if forge_app.new():
        return "reuse" if reuse else "new"
    if forge["linux"] != "rebuild":
        return "reuse"
    if ci_ref:
        return "ci"
    if not bench:
        raise SystemExit(f"the Linux Mod Forge must be rebuilt ({forge['why_linux']}): push a temp branch and pass --linux-ci-ref")
    if publish:
        raise SystemExit("REFUSED: a local Linux stand-in can never be published (--bench only)")
    return "standin"


def version_gate(version: str) -> None:
    """publish_github.py's version guard, before anything is built"""
    sys.path.insert(0, str(ROOT / "release"))
    import publish_github as pg
    pg.check_new_version("v" + version, pg.public_tags(PUBLIC), PUBLIC)


def source_gate() -> None:
    """release/check_release.py on the source tree; its errors are what a build would carry to players"""
    r = subprocess.run([sys.executable, "-I", "-B", str(ROOT / "release/check_release.py"), "--source"], capture_output=True, text=True,
                       encoding="utf-8", errors="replace", stdin=subprocess.DEVNULL)
    if r.returncode:
        bad = [ln for ln in r.stdout.splitlines() if ln.startswith("ERROR")] or [(r.stdout + r.stderr)[-1500:]]
        raise SystemExit("release/check_release.py --source:\n  " + "\n  ".join(bad))


def run(o) -> int:
    tl = Timeline()
    work = Path(o.work)
    work.mkdir(parents=True, exist_ok=True)
    logs = work / "fastrel"
    logs.mkdir(exist_ok=True)
    prev_tag = "v" + o.prev_version
    # ---------------------------------------------------------------- setup + plan
    s = time.time()
    base = o.base or prev_tag
    if base != prev_tag and not o.bench:
        raise SystemExit(f"--base must be the previous release tag {prev_tag}: reuse is only sound against what it shipped")
    if forge_app.tried() and o.publish:
        raise SystemExit("REFUSED: N3_FORGE_APP is only for trials; what ships is APP in release/forge_app.py")
    if o.bench and o.publish:
        raise SystemExit("--bench runs never publish")
    if fastrel.mod_version() != o.version:
        raise SystemExit(f"MOD_VERSION is {fastrel.mod_version()}, not {o.version}")
    version_gate(o.version)
    source_gate()
    info, jobs = fastrel.plan(base, o.full, forge=not o.reuse_forge, release_one_mod=not o.full)
    fastrel.show_plan(info, jobs)
    if o.reuse_forge:
        reuse_forge_gate(info["changed"])
    subprocess.run([sys.executable, "-I", str(ROOT / "release/gen_modules.py"), "--ship-diff", prev_tag], check=True)  # a wrong file is seen here
    forge = info["forge"]
    upd = [f for f in info["changed"] if f in UPDATER_EXE_INPUTS]
    if upd and not o.updater_exe:
        raise SystemExit(f"{upd} changed: Nioh3Updater.exe must be rebuilt (tools\\updater\\build-windows.ps1) and passed "
                         "with --updater-exe; the previous one cannot be reused")
    lmode = linux_mode(forge, o.linux_ci_ref, o.bench, o.publish, o.reuse_forge)
    if lmode == "new":
        print("Linux Mod Forge: the new app, built here (release/forge_app.py); the plan's line about a tarball is for the old one")
    if lmode == "standin":
        print(f"Linux Mod Forge: LOCAL STAND-IN (bench only, never shippable; would need the Linux CI: {forge['why_linux']})")
    prev = Path(o.prev_dir) if o.prev_dir else work / "prev"
    if not o.prev_dir:
        fetch_prev(prev_tag, prev)
    digests = prev_digests(prev_tag)
    prev_sums = package.verify_prev(prev, digests)
    print(f"previous release {prev_tag}: {len(prev_sums)} assets in {prev} match GitHub's digests")
    if lmode == "new" and forge_app.LINUX not in prev_sums and not o.bench:
        notes = Path(o.notes or ROOT / f"release/notes-v{o.version}.md")
        if not notes.is_file() or forge_app.NOTE not in notes.read_text(encoding="utf-8"):
            raise SystemExit(f"{notes}: the first release with the new Mod Forge needs this line (release/forge_app.py NOTE):\n  {forge_app.NOTE}")
    rid = fastrel.linux_ci_start(o.linux_ci_ref) if lmode == "ci" else None
    env = fastrel.msvc_env()
    if not o.no_shard:
        fastrel.setup_shards(jobs, logs, env)
    quarantine = fastrel.load_json("quarantine.json").get("jobs", {})
    tl.add("setup+plan", s)

    # ---------------------------------------------------------------- build + test, package overlapped with the tests
    s_build = time.time()
    builds = {j.id for j in jobs if j.kind == "build" or j.id == "forge:build-verify"}
    lock = threading.Lock()
    builds_done = threading.Event()
    forge_sha = {}
    state = dict(pkg_err=None, pkg_report=None)
    if not builds:
        builds_done.set()

    def on_done(j):
        if j.id == "forge:build-verify" and j.status in ("PASS", "XPASS"):
            forge_sha["sha"] = package.sha_file(forge_app.windows_exe())
        with lock:
            if j.id in builds:
                builds.discard(j.id)
                if j.status not in ("PASS", "XPASS", "SKIP"):
                    state["pkg_err"] = f"{j.id} {j.status}"
                if not builds:
                    tl.add("build (all build jobs)", s_build)
                    builds_done.set()

    out = work / "out"

    def pack():
        builds_done.wait()
        if state["pkg_err"]:
            return
        s = time.time()
        try:
            linux = "reuse"
            if lmode == "standin":
                s_l = time.time()
                tgz = work / package.LINUX_TGZ
                tgz.write_bytes(package.linux_tgz_local_standin(prev / package.LINUX_TGZ))
                tl.add("Linux Mod Forge (local stand-in, not shippable)", s_l)
                linux = str(tgz)
            if rid:
                ci = fastrel.linux_ci_wait(rid, str(ROOT / "release/dist/mod-forge/linux-native"))
                if ci.status != "PASS":
                    raise SystemExit("Linux CI failed")
                tgz = work / package.LINUX_TGZ
                sys.path.insert(0, str(ROOT / "release"))
                import full_install_zip
                tgz.write_bytes(full_install_zip.build_linux_mod_forge_tarball())
                linux = str(tgz)
            if lmode == "new":
                tgz = work / package.LINUX_TGZ
                tgz.write_bytes(forge_app.tarball())
                linux = str(tgz)
            if o.reuse_forge:
                exe = "reuse"
            else:
                exe = forge_app.windows_exe()  # this run's build (verified by forge:build-verify)
                if not forge_sha.get("sha") or forge_sha["sha"] != package.sha_file(exe):
                    raise SystemExit("Nioh3ModForge.exe is not the one that passed forge:build-verify in this run")
            state["pkg_report"] = package.stage(prev, o.prev_version, o.version, out, set(info["affected"]), exe, linux,
                                                o.setup_python, prev_sums=prev_sums, updater_exe=o.updater_exe)
            tl.add("package", s)
        except BaseException as e:  # noqa: BLE001 - reported below, stops the pipeline
            state["pkg_err"] = f"package: {e}"
    pt = threading.Thread(target=pack)
    pt.start()
    fastrel.run_jobs(jobs, o.jobs, logs, env, quarantine, o.require_dumps, on_done=on_done)
    fastrel.finish_shards(jobs)
    with lock:
        if builds:
            state["pkg_err"] = state["pkg_err"] or f"never ran: {sorted(builds)}"
    builds_done.set()
    tl.add("build+test", s_build)
    bad = [j for j in jobs if j.status in ("FAIL", "TIMEOUT", "BLOCKED")]
    pt.join()
    for j in sorted(jobs, key=lambda j: j.id):
        print(f"  {j.status:<11} {j.secs:7.0f} s  {j.id}{(' - ' + j.why) if j.why else ''}")
    if bad:
        print("FAILED: " + ", ".join(j.id for j in bad) + " - nothing published")
        return finish(o, tl, 1)
    if state["pkg_err"]:
        print("FAILED: " + state["pkg_err"])
        return finish(o, tl, 1)

    # ---------------------------------------------------------------- publish || site staging; deploy at verify; smoke
    stage_dir = work / "site-stage"
    site_err = []
    site_staged = threading.Event()

    def site_stage():
        try:
            sitefeed.stage(Path(o.sitelive), out, o.version, o.news, stage_dir, o.split_files)
        except BaseException as e:  # noqa: BLE001
            site_err.append(str(e))
        site_staged.set()
    s_pub = time.time()
    st = threading.Thread(target=site_stage)
    st.start()
    if lmode == "standin" and o.publish:  # linux_mode() refused this already; never let a stand-in reach the public repo
        raise SystemExit("REFUSED: a local Linux stand-in can never be published")
    try:
        publish_step(o, out)
    except SystemExit as e:
        print(f"FAILED: {e}")
        st.join()
        return finish(o, tl, 1)
    tl.add("publish", s_pub)
    s_dep = time.time()
    st.join()
    if site_err:
        print("FAILED site staging: " + site_err[0])
        return finish(o, tl, 1)
    deploy_hook(o, stage_dir)
    tl.add("site (staged during publish, deploy after verify)", s_pub, None)
    tl.rows[-1]["deploy_start"] = round((s_dep - tl.t0) / 60, 3)
    s_sm = time.time()
    prev_zip = smoke_start(prev, o.prev_version, out, o.version)
    if o.publish and o.deploy_site:
        wait_live(o.version)
        ok = smoke.smoke(prev_zip, work / "smoke", expect=o.version)
    else:
        ok = smoke.smoke(prev_zip, work / "smoke", out, stage_dir / "fallback" / sitefeed.FEED, expect=o.version)
    tl.add("smoke", s_sm)
    return finish(o, tl, 0 if ok else 1)


def smoke_start(prev: Path, prev_version: str, out: Path, version: str) -> Path:
    """the zip the updater starts from: the release before. Up to 2.0.30 that is another layout, which only Setup replaces: then this
    release itself, and its updater must find it complete"""
    return out / forge_app.manual_zip(version) if forge_app.replaced_by_setup(prev_version) else forge_app.released_manual_zip(prev, prev_version)


def finish(o, tl, rc) -> int:
    total = round((time.time() - tl.t0) / 60, 3)
    print(f"TOTAL {total} min, exit {rc}")
    if o.timings:
        Path(o.timings).write_text(json.dumps(dict(stages=tl.rows, total=total, rc=rc), indent=1), encoding="utf-8")
    return rc


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("--version", required=True)
    a.add_argument("--prev-version", required=True)
    a.add_argument("--split-files", action="store_true", help="the updater's single files go to files-vX.Y.Z, players see only what "
                   "they need (release/github-page/DOWNLOADS.md)")
    a.add_argument("--prev-dir", help="the previous release's staged assets (checked against GitHub's digests); else downloaded")
    a.add_argument("--sitelive", required=True, help="live site source (only fallback/stable3.json is read, the first time stable2.json; written on deploy)")
    a.add_argument("--news", required=True)
    a.add_argument("--notes")
    a.add_argument("--work", default=str(ROOT / "build" / "fastrel-release"))
    a.add_argument("--base", help="plan base (default: the previous tag; anything else needs --bench)")
    a.add_argument("--full", action="store_true")
    a.add_argument("--jobs", type=int, default=max(1, min(6, (os.cpu_count() or 2) // 2)))
    a.add_argument("--upload-jobs", type=int, default=6)
    a.add_argument("--require-dumps", action="store_true")
    a.add_argument("--no-shard", action="store_true", help="no parallel build shards (fastrel.setup_shards)")
    a.add_argument("--linux-ci-ref")
    a.add_argument("--reuse-forge", action="store_true", help="reuse previous release's Nioh3ModForge.exe when Mod Forge did not change")
    a.add_argument("--updater-exe", help="a freshly built Nioh3Updater.exe (needed when the updater sources changed)")
    a.add_argument("--setup-python", default="", help="python with PyInstaller for the Setup exe (build-setup.ps1 -Python)")
    a.add_argument("--publish", action="store_true", help="really publish to the public repo (after every gate)")
    a.add_argument("--deploy-site", action="store_true", help="with --publish: deploy the site right after the upload check")
    a.add_argument("--bench", action="store_true", help="timing run: any --base, never publishes")
    a.add_argument("--timings")
    o = a.parse_args(argv)
    return run(o)


if __name__ == "__main__":
    sys.exit(main())

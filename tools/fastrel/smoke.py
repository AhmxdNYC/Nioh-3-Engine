r"""smoke.py - scratch-folder update test: the real updater (tools\updater\updater.py) updates a fresh extract of the PREVIOUS
release's full-install zip to the new release; every installed file must then match the manifest's sha256, except a player
.ini that was already there, which the updater keeps (it must come out byte for byte unchanged).

    py tools\fastrel\smoke.py --prev-zip Nioh3-2.0.27-full-install.zip --work DIR --live                    (after the deploy)
    py tools\fastrel\smoke.py --prev-zip ... --work DIR --out ASSETS_DIR --stable2 staged\stable2.json      (local bytes)

Live: reads the deployed https manifest and downloads from GitHub, exactly like a player. Local: same code path, but fetch()
returns the staged manifest and the staged assets (by the url's file name), so it can run before anything is public.
Never touches a real game: the folder holds a stand-in Nioh3.exe, and the updater's game-running wait is patched out (the
user's own Nioh3.exe may be running; the scratch folder has none).
"""
import argparse
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHILD = r'''
import hashlib, json, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import updater
game, out, stable2, expect = sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]
MURL = "https://fastrel.invalid/updates/stable2.json" if out else updater.MANIFEST_URL
if out:
    out, stable2 = Path(out), Path(stable2)
    def fetch(url, limit=updater.MAX_FILE):
        updater.https(url)
        data = stable2.read_bytes() if url == MURL else (out / url.rsplit("/", 1)[1]).read_bytes()
        if len(data) > limit:
            raise OSError("too big")
        return data
    updater.fetch = fetch
updater.wait_stopped = lambda *a, **k: None
updater.game_running = lambda *a, **k: False
# the updater never overwrites a player .ini that exists (updater.update(), layout.is_player_ini): those must come out unchanged
def sha_or_none(p):
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None
kept = {}
for p in Path(game).rglob("*.ini"):
    rel = p.relative_to(game).as_posix()
    if updater.layout.is_player_ini(rel):
        kept[rel] = sha_or_none(p)
rc = updater.main(["--game-dir", game, "--manifest", MURL, "--no-pause", "--no-count"])
m = json.loads(updater.fetch(MURL, 65536))
if expect and m["version"] != expect:
    print(f"manifest says {m['version']}, not {expect}: nothing was tested")
    sys.exit(1)
m["files"] = [f for f in m["files"] if getattr(updater, "for_this_system", lambda f: True)(f)]
bad = [f["name"] for f in m["files"] if sha_or_none(Path(game) / f["name"]) != kept.get(f["name"], f["sha256"])]
bad += [n for n, h in kept.items() if n not in {f["name"] for f in m["files"]} and sha_or_none(Path(game) / n) != h]
print(f"version {m['version']}: {len(m['files']) - len(bad)}/{len(m['files'])} installed files match the manifest "
      f"({len(kept)} player .ini kept as they were)" + (f"; BAD {bad}" if bad else ""))
sys.exit(rc or (1 if bad else 0))
'''


def smoke(prev_zip: Path, work: Path, out: Path = None, stable2: Path = None, log=print, expect: str = "") -> bool:
    game = work / "game"
    if work.exists():
        shutil.rmtree(work)
    game.mkdir(parents=True)
    with zipfile.ZipFile(prev_zip) as z:
        z.extractall(game)
    (game / "Nioh3.exe").write_bytes(b"MZ stand-in for the scratch updater test")
    script = work / "smoke_child.py"
    script.write_text(CHILD, encoding="utf-8")
    r = subprocess.run([sys.executable, str(script), str(ROOT / "tools/updater"), str(game), str(out or ""), str(stable2 or ""), expect],
                       capture_output=True, text=True, cwd=str(work), stdin=subprocess.DEVNULL)
    (work / "smoke.log").write_text(r.stdout + r.stderr, encoding="utf-8")
    log("smoke: " + (r.stdout.strip().splitlines() or ["(no output)"])[-1] + ("" if r.returncode == 0 else f" FAILED rc={r.returncode}"))
    return r.returncode == 0


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("--prev-zip", required=True, type=Path)
    a.add_argument("--work", required=True, type=Path)
    a.add_argument("--live", action="store_true")
    a.add_argument("--out", type=Path)
    a.add_argument("--stable2", type=Path)
    a.add_argument("--expect", default="", help="the version the manifest must carry (else nothing was tested: fail)")
    o = a.parse_args(argv)
    if not o.live and not (o.out and o.stable2):
        raise SystemExit("--live, or --out + --stable2")
    return 0 if smoke(o.prev_zip, o.work, None if o.live else o.out, None if o.live else o.stable2, expect=o.expect) else 1


if __name__ == "__main__":
    sys.exit(main())

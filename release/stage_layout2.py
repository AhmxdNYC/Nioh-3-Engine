"""Stage the rewrite (layout 2) package from built files: folder tree + SHA256SUMS.txt + schema 2 manifest (#197332).

py -I release/stage_layout2.py --out DIR [--zip] [--manifest VERSION NEWS BASE_URL]

Every name comes from install_mod.FILES (the installer and the updater use the same table). EngineFix, BossRematch
and Training are still built as .asi; layout 2 ships the same bytes as the module .dll (modlist.h step 1).
Refuses: a missing loader/Core/module DLL, a Boss Rematch DLL without soul-core forms, two files with one asset name.
Offline only: writes DIR, publishes nothing.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("install_mod", ROOT / "release" / "install_mod.py")
layout = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(layout)

M = ROOT / "mod"
# Built file -> where it comes from in the repo (after each module's build.bat).
SOURCES = {
    "Nioh3Engine.asi": M / "n3engine/bin/Nioh3Engine.asi",
    "Common/Core.dll": M / "n3engine/bin/Common/Core.dll",
    "Mods/ColorFilters/Nioh3ColorFilters.dll": M / "colorfilters/build/Nioh3ColorFilters.dll",
    "Mods/Weather/Nioh3Weather.dll": M / "weather/build/Nioh3Weather.dll",
    "Mods/Weather/manifest.ini": M / "weather/manifest.ini",
    "Performance/Diagnostics/Nioh3Diagnostics.dll": M / "diagnostics/build/Nioh3Diagnostics.dll",
    "Performance/FramePacing/Nioh3FramePacing.dll": M / "framepacing/build/Nioh3FramePacing.dll",
    "Performance/Streaming/Nioh3Streaming.dll": M / "streaming/build/Nioh3Streaming.dll",
    "Performance/FpsShaders/Nioh3FpsShaders.dll": M / "fpsshader/build/Nioh3FpsShaders.dll",
    "Performance/EngineFix/Nioh3EngineFix.dll": M / "Nioh3EngineFix/bin/Nioh3EngineFix.asi",
    "Performance/EngineFix/manifest.ini": M / "Nioh3EngineFix/manifest.ini",
    "Mods/SoulCores/Nioh3SoulCores.dll": M / "soulcores/build/Nioh3SoulCores.dll",
    "Mods/SoulCores/manifest.ini": M / "soulcores/manifest.ini",
    "Mods/BossRematch/Nioh3BossRematch.dll": M / "Nioh3BossRematch/bin/Nioh3BossRematch.asi",
    "Mods/BossRematch/manifest.ini": M / "Nioh3BossRematch/manifest.ini",  # 2.0.28 audit #8: its [Hotkey] blocks (no tab)
    "Mods/Tools/Trips/Nioh3Trips.dll": M / "tools/trips/build/Nioh3Trips.dll",  # the Arena Trip tool (Tool=1, hidden; batch C)
    "Mods/Tools/Trips/manifest.ini": M / "tools/trips/manifest.ini",
    # the tool's own data (rule 13: a tool reads no mod's folder): the same source files as Training's copies, staged under its names
    "Mods/Tools/Trips/Nioh3Trips_arenas.tsv": M / "Nioh3Training/Nioh3Training_arenas.tsv",
    "Mods/Tools/Trips/Nioh3Trips_bgm.tsv": M / "Nioh3Training/Nioh3Training_bgm.tsv",
    "Mods/BossInsert/Nioh3BossInsert.dll": M / "bossinsert/build/Nioh3BossInsert.dll",
    "Mods/BossInsert/manifest.ini": M / "bossinsert/manifest.ini",  # 2.0.28: its own mod, no Training needed
    "Mods/EnemyAI/Nioh3EnemyAI.dll": M / "enemyai/build/Nioh3EnemyAI.dll",
    "Mods/EnemyAI/manifest.ini": M / "enemyai/manifest.ini",  # 2.0.28: its own mod, no Training needed
    "Mods/StyleMeter/Nioh3StyleMeter.dll": M / "stylemeter/build/Nioh3StyleMeter.dll",
    "Mods/StyleMeter/manifest.ini": M / "stylemeter/manifest.ini",
    "Mods/FrameMeter/Nioh3FrameMeter.dll": M / "framemeter/build/Nioh3FrameMeter.dll",
    "Mods/FrameMeter/manifest.ini": M / "framemeter/manifest.ini",
    "Mods/DpsMeter/Nioh3DpsMeter.dll": M / "dpsmeter/build/Nioh3DpsMeter.dll",
    "Mods/DpsMeter/manifest.ini": M / "dpsmeter/manifest.ini",
    "Mods/ExtraWeapons/Nioh3ExtraWeapons.dll": M / "extraweapons/build/Nioh3ExtraWeapons.dll",
    "Mods/ExtraWeapons/manifest.ini": M / "extraweapons/manifest.ini",
    "Mods/ArtsProficiency/Nioh3ArtsProficiency.dll": M / "artsproficiency/build/Nioh3ArtsProficiency.dll",
    "Mods/ArtsProficiency/manifest.ini": M / "artsproficiency/manifest.ini",
    "Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll": M / "tokoyamiwatch/build/Nioh3TokoyamiWatch.dll",  # a hidden tool (2.0.28)
    "Mods/Tools/TokoyamiWatch/manifest.ini": M / "tokoyamiwatch/manifest.ini",
    "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll": M / "playerlog/build/Nioh3PlayerLog.dll",  # a hidden tool (2.0.28), always-on logging
    "Mods/Tools/PlayerLog/manifest.ini": M / "playerlog/manifest.ini",
    "Mods/Training/Nioh3Training.dll": M / "Nioh3Training/Nioh3Training.asi",
    "Mods/Training/manifest.ini": M / "Nioh3Training/manifest.ini",  # 2.0.28 audit #8: its [Hotkey] blocks (no tab)
    "Mods/CamKi/Nioh3CamKiProbe.dll": M / "Nioh3CamKiProbe/bin/Mods/CamKi/Nioh3CamKiProbe.dll",
    "Mods/CamKi/manifest.ini": M / "Nioh3CamKiProbe/manifest.ini",
    "Mods/Jumpscare/Nioh3Jumpscare.dll": M / "jumpscare/build/Nioh3Jumpscare.dll",
    "Mods/Jumpscare/manifest.ini": M / "jumpscare/manifest.ini",
    "Mods/Tools/Bosses/Nioh3Bosses.dll": M / "tools/bosses/build/Nioh3Bosses.dll",  # the Bosses tool (Tool=1, hidden; batch A2)
    "Mods/Tools/Bosses/manifest.ini": M / "tools/bosses/manifest.ini",
    # one generated source (tools/auto_arena.py) for both copies: the tool's boss table cannot drift from Training's arena table
    "Mods/Tools/Bosses/Nioh3Bosses.tsv": M / "Nioh3Training/Nioh3Training_arenas.tsv",
    "Mods/Tools/Combat/Nioh3Combat.dll": M / "tools/combat/build/Nioh3Combat.dll",  # the Combat tool (Tool=1, hidden; batch A1)
    "Mods/Tools/Combat/manifest.ini": M / "tools/combat/manifest.ini",
    # audit #26: the Combat tool's own boss table, from the same generated source (it never reads Mods\Training)
    "Mods/Tools/Combat/Nioh3Combat_bosses.tsv": M / "Nioh3Training/Nioh3Training_arenas.tsv",
    "Mods/BossRush/Nioh3BossRush.dll": M / "bossrush/build/Nioh3BossRush.dll",
    "Mods/BossRush/manifest.ini": M / "bossrush/manifest.ini",
    # Boss Rush's own data (rule 13: it reads no other mod's folder): the same source files, staged under its names
    "Mods/BossRush/Nioh3BossRush_bosses.tsv": M / "Nioh3BossRematch/Nioh3BossRematch_bosses.tsv",
    "Mods/BossRush/Nioh3BossRush_arenas.tsv": M / "Nioh3Training/Nioh3Training_arenas.tsv",
    "Mods/Tools/Frames/Nioh3Frames.dll": M / "tools/frames/build/Nioh3Frames.dll",  # the Frames tool (Tool=1, hidden; batch B)
    "Mods/Tools/Frames/manifest.ini": M / "tools/frames/manifest.ini",
    "Mods/Tools/Ktgl/Nioh3Ktgl.dll": M / "tools/ktgl/build/Nioh3Ktgl.dll",  # token-table wrap order (Tool=1, hidden; audit #1/#3)
    "Mods/Tools/Ktgl/manifest.ini": M / "tools/ktgl/manifest.ini",
    "Mods/Tools/Present/Nioh3Present.dll": M / "tools/present/build/Nioh3Present.dll",  # Present filters (Tool=1, hidden; audit #1/#3)
    "Mods/Tools/Present/manifest.ini": M / "tools/present/manifest.ini",
    "Mods/Tools/Pso/Nioh3Pso.dll": M / "tools/pso/build/Nioh3Pso.dll",  # the Pso tool (Tool=1, hidden; audit #1 / #3)
    "Mods/Tools/Pso/manifest.ini": M / "tools/pso/manifest.ini",
    "Performance/EngineFix/Nioh3EngineFix.ini": M / "Nioh3EngineFix/Nioh3EngineFix.ini",
    "Mods/BossRematch/Nioh3BossRematch.ini": M / "Nioh3BossRematch/Nioh3BossRematch.ini",
    "Mods/BossRematch/Nioh3BossRematch_bosses.tsv": M / "Nioh3BossRematch/Nioh3BossRematch_bosses.tsv",
    "Mods/Training/Nioh3Training.ini": M / "Nioh3Training/Nioh3Training.ini",
    "Mods/CamKi/Nioh3CamKiProbe.ini": M / "Nioh3CamKiProbe/Nioh3CamKiProbe.ini",
}
for _n in ("action_records", "actionsets", "arenas", "bgm"):
    SOURCES[f"Mods/Training/Nioh3Training_{_n}.tsv"] = M / f"Nioh3Training/Nioh3Training_{_n}.tsv"
R = ROOT / "release"
OPTIONAL = {  # shipped when present (built elsewhere or added by the release flow)
    "dinput8.dll": None, "Nioh3Engine.ini": None, "Nioh3Updater.exe": ROOT / "tools/updater/dist/Nioh3Updater.exe",
    "Nioh3ModForge.exe": ROOT / "launcher/shrine/out/Nioh3ModForge.exe",
    "Nioh3-Mod-Forge-Linux.tar.gz": ROOT / "release/dist/mod-forge/Nioh3-Mod-Forge-Linux.tar.gz",
    "SaveSlots-after-exit.pyz": ROOT / "tools/saves/dist/SaveSlots-after-exit.pyz",
    "Nioh3 Mod Website.url": R / "Nioh3 Mod Website.url", "Restore Vanilla Game.cmd": R / "Restore Vanilla Game.cmd",
    "Put the mod back.cmd": R / "Put the mod back.cmd", "restore-vanilla.sh": R / "restore-vanilla.sh",
    "put-mod-back.sh": R / "put-mod-back.sh",
}
SOULCORE_MARKER = b"SoulCoreForms"
CROUCHCANCEL_MARKER = b"Nioh3SoulCores_CcGet"


def asset_name(rel):
    """GitHub release assets are flat: the file's own name, with manifest.ini prefixed by its module folder."""
    parts = rel.rsplit("/", 2)
    if parts[-1] == "manifest.ini" and len(parts) >= 2:
        return f"{parts[-2]}-manifest.ini"
    return parts[-1]


def gate(files):
    """Refuse an incomplete or stale layout-2 package. files: rel -> Path."""
    unknown = sorted(set(files) - set(layout.FILES))
    if unknown:
        raise ValueError("package refused, not in install_mod.FILES: " + ", ".join(unknown))
    missing = [rel for rel in SOURCES if rel not in files or not Path(files[rel]).is_file()]
    if missing:
        raise ValueError("package refused, missing: " + ", ".join(missing))
    # S25: the soul-core forms live in Nioh3SoulCores.dll (Boss Rematch no longer has them)
    sc = Path(files["Mods/SoulCores/Nioh3SoulCores.dll"]).read_bytes()
    if SOULCORE_MARKER not in sc:
        raise ValueError("package refused: Nioh3SoulCores.dll has no SoulCoreForms (stale build, soul cores missing)")
    if CROUCHCANCEL_MARKER not in sc:
        raise ValueError("package refused: Nioh3SoulCores.dll has no Nioh3SoulCores_CcGet (stale build, crouch cancel missing)")
    seen = {}
    for rel in files:
        a = asset_name(rel)
        if a in seen:
            raise ValueError(f"package refused: {rel} and {seen[a]} share the asset name {a}")
        seen[a] = rel


def collect(loader=None, sources=None):
    files = dict(sources or SOURCES)
    for rel, path in OPTIONAL.items():
        if rel == "dinput8.dll":
            path = loader
        if path is not None and Path(path).is_file():
            files[rel] = path
    gate(files)
    return files


def stage(out, files):
    out = Path(out)
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"refusing to stage into a folder that is not empty: {out}")
    sums = {}
    for rel, src in sorted(files.items()):
        dst = out / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        sums[rel] = hashlib.sha256(dst.read_bytes()).hexdigest()
    (out / "SHA256SUMS.txt").write_text("".join(f"{h}  {rel}\n" for rel, h in sorted(sums.items())), encoding="utf-8")
    return sums


def manifest(sums, version, news, base_url):
    """Schema 2 manifest for the updater: one entry per file the updater may write (never Nioh3Updater.exe)."""
    base = base_url.rstrip("/") + "/"
    files = [{"name": rel, "sha256": h, "url": base + asset_name(rel)}
             for rel, h in sorted(sums.items()) if rel != "Nioh3Updater.exe"]
    return {"schema": 2, "version": version, "news": news, "files": files}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--loader", type=Path, help="dinput8.dll ASI loader to ship")
    ap.add_argument("--zip", action="store_true", help="also write OUT.zip (folder paths kept) and check it")
    ap.add_argument("--manifest", nargs=3, metavar=("VERSION", "NEWS", "BASE_URL"))
    args = ap.parse_args(argv)
    try:
        files = collect(args.loader)
        sums = stage(args.out, files)
    except ValueError as e:
        print(f"REFUSE {e}", file=sys.stderr)
        return 1
    if args.zip:
        target = args.out.with_suffix(".zip")
        with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
            for rel in sorted(sums):
                z.write(args.out / rel, rel)
            z.write(args.out / "SHA256SUMS.txt", "SHA256SUMS.txt")
        with zipfile.ZipFile(target) as z:
            assert z.testzip() is None
            for rel, h in sums.items():
                assert hashlib.sha256(z.read(rel)).hexdigest() == h, rel
        print(f"zip {target} sha256 {hashlib.sha256(target.read_bytes()).hexdigest()}")
    if args.manifest:
        m = manifest(sums, *args.manifest)
        (args.out.parent / (args.out.name + "-stable2.json")).write_text(json.dumps(m, indent=2) + "\n", encoding="utf-8")
    print(f"PASS layout 2: {len(sums)} files staged in {args.out}, SoulCoreForms in Nioh3SoulCores.dll, asset names unique")
    return 0


if __name__ == "__main__":
    sys.exit(main())

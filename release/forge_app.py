#!/usr/bin/env python3
"""Which Mod Forge a release ships, and the build of the new one (launcher/forge-app: one app for Windows and Linux).

  py -I release/forge_app.py verify    build the Mod Forge that ships and run its tests (tools/fastrel: the job forge:build-verify)
  py -I release/forge_app.py build     only the build of the new app, for both systems
  py -I release/forge_app.py record FILE.tar.gz     adds the files of a released Linux archive of the old app to old-files.txt

APP is the one switch. "old": the Windows app of launcher/shrine and the Python app for Linux. "new": the shared app. Everything that
packs, installs or starts Mod Forge asks here. N3_FORGE_APP=new in the environment tries the other one; release.py never publishes that.
"""
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
APP = "old"

WINDOWS, LINUX = "Nioh3ModForge.exe", "Nioh3ModForge-Linux"  # the names the app looks for when it updates itself (forge-core/SelfUpdate.cs)
TARBALL = "Nioh3-Mod-Forge-Linux.tar.gz"
OUT = ROOT / "release" / "dist" / "forge-app"
SOURCE = ROOT / "launcher" / "forge-app"
STARTER = ROOT / "release" / "forge-linux"  # OURS and OLD_FILES
OURS = ("linux/shrine.sh", "linux/shrine.desktop", "linux/README.md")  # beside the program in TARBALL, under the names of the old app
OLD_FILES = "old-files.txt"  # what the old app left in Nioh3ModForge: the installer removes it
BUILT = {"win-x64": ("ForgeApp.exe", WINDOWS), "linux-x64": ("ForgeApp", LINUX)}  # what the build makes -> what players get
# tools/updater/updater.py MAX_FILE: the Nioh3Updater players have refuses a larger file. "Update Mods" of Mod Forge up to 2.0.28 refuses a
# larger full-install zip. So with the new app the zips for Windows hold no Linux app: linux_zip() is the whole install for Linux.
LARGEST = 128 * 1024 * 1024
# The zip to install by hand. Its name was Nioh3-X.Y.Z-full-install.zip up to 2.0.30. Every Mod Forge up to that version unpacks a zip with
# "full-install" in its name over the old folders, which breaks the install from the version after it on. It leaves a zip with "setup" alone.
MANUAL, OLD_MANUAL, LAST_OLD = "manual-setup", "full-install", (2, 0, 30)  # LAST_OLD: also in site/api/latest.py

# For the notes of the first release with the new app: Mod Forge up to 2.0.28 takes no download over 32 MB and does not say where to go.
NOTE = ("Mod Forge is a new program in this version. If your Mod Forge says \"Forge download failed: Downloaded update exceeds 32 MB safety "
        "limit\", download Nioh3-Setup.exe or Nioh3ModForge.exe from this page (Linux: Nioh3-Setup-Linux.pyz or Nioh3ModForge-Linux). "
        "To install by hand on Linux, take the zip that ends in -linux.zip; the manual-setup zip is for Windows.")

# What the texts in the zips say only when the new app ships: file -> [(as it is in the source, for players)].
TEXTS = {
    "FIRST_TIME_INSTALL.md": [("**Manual install (if the installer won't work):** download `Nioh3-<version>-manual-setup.zip` from",
                               "**Manual install (if the installer won't work):** download `Nioh3-<version>-manual-setup.zip` (Steam Deck / ROG Ally / "
                               "Linux: `Nioh3-<version>-linux.zip`, and follow `INSTALL.txt` in it) from"),
                              ("or `Nioh3Updater.exe` in the game folder.", "or `Nioh3Updater.exe` in the game folder. On Linux: Mod Forge, or a newer "
                               "`Nioh3-Setup-Linux.pyz`.")],
    "USER_GUIDE.md": [("There is one zip for everything: any Windows PC, and any Linux device",
                       "There are two zips with the same mods, each with Mod Forge for its system: `Nioh3-<version>-manual-setup.zip` for any Windows PC, "
                       "and `Nioh3-<version>-linux.zip` for any Linux device"),
                      ("2. Close the game and extract the ZIP elsewhere.", "2. Close the game and extract `Nioh3-<version>-linux.zip` elsewhere.")],
}


def text(name: str, data: bytes) -> bytes:
    """A text of the source tree as players get it."""
    for old, for_new in TEXTS.get(name, []) if new() else []:
        if data.count(old.encode()) != 1:
            raise SystemExit(f"{name} no longer says {old!r}: correct TEXTS in release/forge_app.py")
        data = data.replace(old.encode(), for_new.encode())
    return data


def manual_zip(ver: str) -> str:
    return f"Nioh3-{ver}-{MANUAL}.zip"


def replaced_by_setup(ver: str) -> bool:
    """an install of this version is not updated: Setup moves the whole old one away and installs the new version fresh"""
    return tuple(map(int, ver.split("."))) <= LAST_OLD


def released_manual_zip(folder: Path, ver: str) -> Path:
    """That zip of a release that is out: the older ones have the old name."""
    return next((p for n in (MANUAL, OLD_MANUAL) if (p := Path(folder) / f"Nioh3-{ver}-{n}.zip").is_file()), Path(folder) / manual_zip(ver))


def old_forge_would_take(names) -> list:
    """The zips that "Update Mods" of a Mod Forge up to LAST_OLD would unpack over the old folders (UpdateCheck.cs, ParseReleaseJson)."""
    return [n for n in names if (l := n.lower()).endswith(".zip") and "source" not in l and "forge" not in l
            and (OLD_MANUAL in l or "-win.zip" in l or not any(w in l for w in ("linux", "combined", "setup")))]


def linux_zip(ver: str) -> str:
    """No Mod Forge takes a zip with "linux" in its name for its own update."""
    return f"Nioh3-{ver}-linux.zip"


def zip_problems(path: Path, names) -> list:
    """Which Mod Forge a finished zip must hold, and its size."""
    bad, size = [], Path(path).stat().st_size
    if size > LARGEST:
        bad.append(f"{size:,} bytes: Mod Forge up to 2.0.28 takes no zip over {LARGEST:,}")
    if new():
        ours, other = (TARBALL, WINDOWS) if Path(path).name.endswith("-linux.zip") else (WINDOWS, TARBALL)
        bad += [f"missing: {ours}"] * (ours not in names) + [f"belongs in the zip for the other system: {other}"] * (other in names)
    return bad


def new() -> bool:
    app = os.environ.get("N3_FORGE_APP") or APP
    if app not in ("old", "new"):
        raise SystemExit(f"N3_FORGE_APP is {app!r}, not old or new")
    return app == "new"


def tried() -> bool:
    """The environment decides, not this file: nothing of that may be published."""
    return bool(os.environ.get("N3_FORGE_APP")) and new() != (APP == "new")


def windows_exe() -> Path:
    return OUT / WINDOWS if new() else ROOT / "launcher" / "shrine" / "out" / WINDOWS


def version() -> str:
    text = (ROOT / "launcher" / "forge-core" / "UpdateCheck.cs").read_text(encoding="utf-8-sig")
    return re.search(r'const string ForgeAppVersion = "(\d+\.\d+\.\d+)"', text).group(1)


def sha(path: Path) -> str:
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def check(name: str, path: Path) -> None:
    """The right kind of program, and small enough for the updater."""
    with open(path, "rb") as f:
        head = f.read(4)
    if not (head[:2] == b"MZ" if name == WINDOWS else head == b"\x7fELF"):
        raise SystemExit(f"{path} is no {'Windows' if name == WINDOWS else 'Linux'} program")
    size = path.stat().st_size
    if size > LARGEST:
        raise SystemExit(f"{name} has {size:,} bytes: Nioh3Updater takes no file over {LARGEST:,}")


def publish(rid: str, out: Path, ver: str) -> None:
    # Compressed: without it the Windows file is over LARGEST. The version is in the exe's properties, where it can be read again.
    about = {"FileVersion": ver, "InformationalVersion": ver, "IncludeSourceRevisionInInformationalVersion": "false",
             "Product": "Nioh 3 Mod Forge", "AssemblyTitle": "Nioh 3 Mod Forge", "Company": "nioh3-engine mods"}  # as in launcher/shrine/Program.cs
    locks = {p: p.read_bytes() for p in SOURCE.glob("*/packages.lock.json")}
    try:
        subprocess.run(["dotnet", "publish", str(SOURCE / "app" / "Forge.App.csproj"), "-c", "Release", "-r", rid, "-o", str(out),
                        "-p:EnableCompressionInSingleFile=true", *(f"-p:{k}={v}" for k, v in about.items()),
                        "--disable-build-servers", "--nologo", "-v", "quiet"], check=True, stdin=subprocess.DEVNULL)
    finally:  # a build for one system adds that system to them
        for p, data in locks.items():
            p.write_bytes(data)


def build(publish=publish) -> dict:
    """Both programs under their names in OUT, with a record of what was built: a file that is not from this build is refused later."""
    if not (SOURCE / "app" / "Forge.App.csproj").is_file():
        raise SystemExit(f"the new Mod Forge is not in this tree: {SOURCE}")
    ver, record = version(), {}
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    for rid, (made, name) in BUILT.items():
        with tempfile.TemporaryDirectory(dir=OUT) as td:
            publish(rid, Path(td), ver)
            others = sorted(p.name for p in Path(td).iterdir() if p.name != made)
            if others or not (Path(td) / made).is_file():
                raise SystemExit(f"{rid}: expected only {made}, got also {others}")
            os.replace(Path(td) / made, OUT / name)
        check(name, OUT / name)
        record[name] = sha(OUT / name)
        print(f"BUILT {name} {ver} ({(OUT / name).stat().st_size:,} bytes) sha256={record[name][:12]}", flush=True)
    (OUT / "build.json").write_text(json.dumps({"version": ver, "files": record}, indent=1), encoding="utf-8")
    return record


def built(name: str) -> Path:
    """The program of the last build() of this version, unchanged since."""
    path = OUT / name
    try:
        record = json.loads((OUT / "build.json").read_text(encoding="utf-8"))
        ok = record["version"] == version() and record["files"][name] == sha(path)
    except (OSError, ValueError, KeyError):
        ok = False
    if not ok:
        raise SystemExit(f"{name} is not from a build of Mod Forge {version()}: run py -I release/forge_app.py build")
    return path


def contents(archive: bytes) -> list:
    """(sha256, name below Nioh3ModForge) of every file in a Linux archive."""
    with tarfile.open(fileobj=io.BytesIO(archive)) as tf:
        return [(hashlib.sha256(tf.extractfile(m).read()).hexdigest(), m.name.split("/", 1)[1]) for m in tf.getmembers() if m.isfile()]


def recorded() -> set:
    return {tuple(line.split("  ", 1)) for line in (STARTER / OLD_FILES).read_text(encoding="utf-8").splitlines() if line and line[0] != "#"}


def unrecorded(archive: bytes) -> list:
    """What a released archive of the old app put there and old-files.txt does not know. Nothing for one of the new app."""
    files = contents(archive)
    return [] if any(n == LINUX for _, n in files) else sorted(set(files) - recorded() - {f for f in files if f[1] in OURS})


def record(archive: bytes) -> int:
    more = unrecorded(archive)
    if more:
        path = STARTER / OLD_FILES
        head = [line for line in path.read_text(encoding="utf-8").splitlines() if line.startswith("#")]
        lines = [f"{h}  {n}" for h, n in sorted(recorded() | set(more), key=lambda f: (f[1], f[0]))]
        path.write_text("\n".join(head + lines) + "\n", encoding="utf-8", newline="\n")
    return len(more)


def old_files() -> bytes:
    """old-files.txt for the installer (install_mod.extract_linux_mod_forge), with the old app of this source tree: trials install that one."""
    import full_install_zip
    known = recorded()
    for source, name in full_install_zip.old_linux_files():
        data = source.read_bytes().replace(b"\r\n", b"\n") if source.is_file() else None
        if data is not None:
            known |= {(hashlib.sha256(d).hexdigest(), name.split("/", 1)[1]) for d in (data, data.replace(b"\n", b"\r\n"))}
    return "".join(f"{h}  {n}\n" for h, n in sorted(known, key=lambda f: (f[1], f[0])) if n not in OURS).encode()


def tarball() -> bytes:
    """TARBALL for the new app. It keeps the name and linux/shrine.sh of the old one, so Setup, players' shortcuts and their Steam launch
    options go on working: shrine.sh starts the new program."""
    top = "Nioh3-Mod-Forge-Linux/"
    files = [(built(LINUX).read_bytes(), top + LINUX)] + [((STARTER / n.split("/")[1]).read_bytes(), top + n) for n in OURS]
    files.append((old_files(), top + OLD_FILES))
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, mtime=0) as gz, tarfile.open(fileobj=gz, mode="w") as tf:
        for data, name in files:
            if name.endswith((".sh", ".desktop", ".md")):
                data = data.replace(b"\r\n", b"\n")
            info = tarfile.TarInfo(name)
            info.size, info.mode = len(data), 0o644 if name.endswith((".md", ".txt")) else 0o755
            tf.addfile(info, io.BytesIO(data))
    return buf.getvalue()


def verify() -> None:
    if not new():
        subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "launcher/shrine/build.ps1"), "-Verify"],
                       check=True, stdin=subprocess.DEVNULL)
        return
    env = dict(os.environ, N3_NO_REAL_SEND="1")
    subprocess.run(["dotnet", "run", "--project", str(ROOT / "launcher/forge-core-tests"), "--disable-build-servers"], check=True, env=env,
                   stdin=subprocess.DEVNULL)
    if os.name != "nt":
        subprocess.run(["bash", str(SOURCE / "tests" / "run.sh")], check=True, env=env, stdin=subprocess.DEVNULL)
    build()
    starts(OUT / (WINDOWS if os.name == "nt" else LINUX))
    if os.name == "nt":  # with the finished program: they start it on a desktop nobody sees. They refuse to run where real folders would be used
        screens = ["dotnet", "run", "--project", str(SOURCE / "tests"), "-c", "Release", "--disable-build-servers", "--", "-maxThreads", "4"]
        subprocess.run(screens, check=True, env=dict(env, FORGE_PROGRAM=str(OUT / WINDOWS)), stdin=subprocess.DEVNULL)
        subprocess.run([sys.executable, "-I", str(SOURCE / "tests" / "finished_windows.py"), str(OUT / WINDOWS)], check=True, env=env, stdin=subprocess.DEVNULL)


def starts(program: Path) -> None:
    """The finished file starts on this PC. An update without a target ends at once with 2 and opens no window (forge-core/SelfUpdate.cs)."""
    if os.name != "nt":
        program.chmod(0o755)
    code = subprocess.run([str(program), "--finish-update"], env=dict(os.environ, N3_NO_REAL_SEND="1"), stdin=subprocess.DEVNULL, timeout=120).returncode
    if code != 2:
        raise SystemExit(f"{program.name} does not start: it ended with {code}")
    print(f"STARTS {program.name}", flush=True)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "record":
        print(f"{record(Path(sys.argv[2]).read_bytes())} new lines in {OLD_FILES}")
        raise SystemExit(0)
    if sys.argv[1:] not in (["build"], ["verify"]):
        raise SystemExit(__doc__)
    try:
        build() if sys.argv[1] == "build" else verify()
    except subprocess.CalledProcessError as error:
        raise SystemExit(f"FAILED: {' '.join(map(str, error.cmd))}")

#!/usr/bin/env python3
"""Build standalone Nioh 3 Mod Forge release assets (Windows exe + Linux tarball) with SHA256SUMS.

Outputs into --out (default: release/dist/mod-forge):
  - Nioh3ModForge.exe             (standalone Windows binary, zero Python dependency)
  - Nioh3-Mod-Forge-Linux.tar.gz  (Linux/SteamOS: native nioh3-mod-forge build + Python sources; the new app: that program and shrine.sh)
  - Nioh3ModForge-Linux           (only the new app, forge_app.py)
  - SHA256SUMS.txt
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "release"))
import forge_app  # noqa: E402
import full_install_zip  # noqa: E402


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, default=ROOT / "release" / "dist" / "mod-forge")
    ap.add_argument("--skip-verify", action="store_true", help="Skip running Windows WPF selftest during build")
    ap.add_argument("--allow-no-linux-native", action="store_true",
                    help="Ship the Linux tarball without the native build (players without python3-tk get the web UI)")
    args = ap.parse_args(argv)

    args.out.mkdir(parents=True, exist_ok=True)
    built = []

    if forge_app.new():
        forge_app.build() if args.skip_verify else forge_app.verify()
        for name in (forge_app.WINDOWS, forge_app.LINUX):
            shutil.copy2(forge_app.built(name), args.out / name)
            built.append(args.out / name)
    elif sys.platform == "win32":
        ps_cmd = ["powershell", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "launcher" / "shrine" / "build.ps1")]
        if not args.skip_verify:
            ps_cmd.append("-Verify")
        subprocess.run(ps_cmd, check=True)
        exe_src = ROOT / "launcher" / "shrine" / "out" / "Nioh3ModForge.exe"
        exe_dst = args.out / "Nioh3ModForge.exe"
        shutil.copy2(exe_src, exe_dst)
        built.append(exe_dst)

    native = None if forge_app.new() else full_install_zip.linux_native_forge()
    if native is None and not forge_app.new() and not args.allow_no_linux_native:
        raise SystemExit(
            "Linux native Mod Forge missing: " + str(full_install_zip.LINUX_NATIVE_DEFAULT) + "\n"
            "Without it, Linux players without python3-tk get the web UI instead of a window. Fetch it with:\n"
            "  gh run download -R AhmxdNYC/Nioh-3-Engine-Mod-Forge -n nioh3-mod-forge-linux-x86_64 -D release/dist/mod-forge/linux-native\n"
            "or pass --allow-no-linux-native.")
    if native is not None:
        print(f"Linux native Mod Forge: {native} ({native.stat().st_size:,} bytes) sha256={sha256(native)[:12]}")
    tgz_bytes = full_install_zip.build_linux_mod_forge_tarball()
    if not tgz_bytes:
        raise SystemExit("Failed to build Nioh3-Mod-Forge-Linux.tar.gz")
    tgz_dst = args.out / "Nioh3-Mod-Forge-Linux.tar.gz"
    tgz_dst.write_bytes(tgz_bytes)
    built.append(tgz_dst)

    sums = "".join(f"{sha256(p)}  {p.name}\n" for p in sorted(built, key=lambda x: x.name))
    (args.out / "SHA256SUMS.txt").write_text(sums, encoding="utf-8")
    for p in built:
        print(f"READY {p.name} ({p.stat().st_size:,} bytes) sha256={sha256(p)[:12]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

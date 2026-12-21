"""Drop the HELD Nioh3Training_action_records.tsv from the staged package (and its checksum line), so the installer neither
installs it nor retires the game-root copy (install_mod.plan skips a shipped root file whose module copy is not offered)."""
import pathlib, sys
pkg = pathlib.Path(sys.argv[1]); rel = "Mods/Training/Nioh3Training_action_records.tsv"
(pkg / rel).unlink(missing_ok=True)
sums = pkg / "SHA256SUMS.txt"
lines = [l for l in sums.read_text(encoding="utf-8").splitlines() if not l.endswith("  " + rel)]
sums.write_text("".join(l + "\n" for l in lines), encoding="utf-8")
print("HELD: " + rel + " not installed (game-root copy untouched)")

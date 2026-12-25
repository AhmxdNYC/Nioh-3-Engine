# Shrine for Linux

Same behavior as the Windows Shrine (WPF, `launcher/shrine/*.cs`), same file rules (`launcher/shrine/rules.json`):

- Drop an `.asi`, a folder of `.asi` files, or a zip holding exactly one `.asi`. New mods land **off**
  (`Name.asi.shrine-off`). Nothing already in the game folder is replaced; case variants count as taken (Proton).
- Drop a combo trial (`.txt`, of the Combo Trials mod): it goes to `Mods/ComboTrials/trials`, checked as strictly as the mod does
  (`trial_files.py`). "Open trials folder" is on the Combo Trials card.
- Click the crest to turn a mod on or off. That is one rename in place; the bytes never change.
- `name` gives a mod a custom name. It shows large with the real filename under it, and lives in
  `shrine-names.json` in the game folder, keyed by the `.asi` filename, so it survives on/off. Blank clears it.
  The file itself is never renamed to the custom name.
- A clash (both `X.asi` and `X.asi.shrine-off`, `x.asi` next to `X.asi`, or a symlink) gets a red seal naming
  both files. Its crest is locked; the launch button becomes **Launch anyway** and still launches.
- Launch goes through Steam (`steam://rungameid/3681010`) by default. **Launch with…** (next to Launch) can run
  a custom command instead (Lutris, Heroic, a script): it is run as an argument list, never through a shell,
  and is saved in `launch-with.json` next to `game-folder.txt`.

Run: `sh shrine.sh` (or `python3 shrine_tk.py --root ~/.local/share/Steam/steamapps/common/Nioh3`).

Native window first, nothing to install. `shrine.sh` tries, in order:
1. `nioh3-mod-forge`: self-contained build with Python and Tk bundled (`build_native.sh`, built and tested on
   clean Arch/Fedora/Debian/Ubuntu images by `.github/workflows/linux-forge-native.yml`). No python3-tk needed.
2. `python3 shrine_tk.py` when the system Python has tkinter.
3. `python3 shrine_web.py`: the web UI in a native webview window (pywebview or GTK WebKit2), else a
   Chromium-family browser in app mode, else the default browser, with a notification saying why.
`--web` forces the web UI. `--selftest` builds the Tk window once and prints `SELFTEST OK`.
Release: `release/pack_mod_forge.py` refuses to pack the Linux tarball without the native build
(`--allow-no-linux-native` overrides).
Drop onto the window needs `pip install --user tkinterdnd2`; without it, drop files on the `shrine.desktop`
icon beside `shrine_tk.py` or use Browse. Keep the icon with the launcher when moving the folder.
Tests (source tree only, not in the release tarball): `python3 -m unittest -v test_shrine`. Screenshot: `python3 demo_shot.py out.png`.

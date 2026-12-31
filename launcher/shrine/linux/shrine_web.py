#!/usr/bin/env python3
"""Nioh 3 Mod Forge — Zero-dependency Linux / SteamOS Web UI fallback.

Last resort after the native Tk window (bundled nioh3-mod-forge build, or shrine_tk.py with
system tkinter). Shown in a native webview window (pywebview / GTK WebKit) when one is
available, else a Chromium-family browser in app mode, else the default browser.

Uses ONLY Python 3 standard library (http.server, json, webbrowser). Runs out of
the box on Steam Deck, ROG Ally (SteamOS / Bazzite), and every Linux distro even
when tkinter is not installed. Binds strictly to 127.0.0.1 with a per-session
CSRF token.
"""
from __future__ import annotations

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import webbrowser
from typing import Any, Dict, List, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import color_list  # noqa: E402
import shrine_lib as lib  # noqa: E402
import shrine_settings as settings_mod  # noqa: E402
import shrine_keybinds as keybinds_mod  # noqa: E402
import shrine_launch as launch_mod  # noqa: E402
import shrine_report as report_mod  # noqa: E402
import outfit_origin  # noqa: E402
import shrine_notes  # noqa: E402
import shrine_prefs  # noqa: E402


def steam_launch() -> None:
    url = "steam://rungameid/" + lib.STEAM_APP_ID
    if os.name == "nt":
        os.startfile(url)  # type: ignore[attr-defined]
        return
    for cmd in (["steam", url], ["xdg-open", url], ["flatpak", "run", "com.valvesoftware.Steam", url]):
        if shutil.which(cmd[0]):
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            return
    raise lib.ShrineError("Steam not found. Start Nioh 3 from Steam; your toggles are already saved.")


class ForgeState:
    def __init__(self, settings_file: str, initial_root: Optional[str] = None, discover: bool = True):
        self.settings_file = settings_file
        self.last_launch: Optional[Dict[str, Any]] = report_mod.load_state(settings_file)
        self.library: Optional[lib.Library] = None
        self.settings_store: Optional[settings_mod.SettingsStore] = None
        self.keybind_store: Optional[keybinds_mod.KeybindStore] = None
        self.auto_fix_loader: bool = shrine_prefs.auto_fix_loader(settings_file)
        self.outfits_checked, self.outfit_error = False, ""
        self.loader_notice: str = ""
        self.lock = threading.Lock()
        if initial_root:
            self.select_root(initial_root, persist=False)
        elif discover:
            self._discover()

    def _discover(self) -> None:
        if os.path.isfile(self.settings_file):
            try:
                saved = Path(self.settings_file).read_text(encoding="utf-8").strip()
                if saved and os.path.isfile(os.path.join(saved, lib.GAME_EXE)):
                    self.select_root(saved, persist=False)
                    return
            except OSError:
                pass
        for cand in lib.default_game_dirs():
            if os.path.isfile(os.path.join(cand, lib.GAME_EXE)):
                self.select_root(cand, persist=False)
                return

    def select_root(self, folder: str, persist: bool = True) -> None:
        self.library = lib.Library(folder)
        self.outfits_checked = False
        lib.put_back_shader_files(self.library.root)
        self.settings_store = settings_mod.SettingsStore(self.library.root)
        self.settings_store.reload()
        self.keybind_store = keybinds_mod.KeybindStore(self.library.root)
        self.keybind_store.reload(self.library, self.settings_store)
        if persist and self.settings_file:
            try:
                os.makedirs(os.path.dirname(self.settings_file), exist_ok=True)
                Path(self.settings_file).write_text(self.library.root, encoding="utf-8")
            except OSError:
                pass

    def fix_loaders(self) -> str:
        """Park every Ultimate ASI Loader copy but one (dinput8.dll when it is one) as <name>.shrine-off."""
        if not self.library:
            return ""
        parked, kept = lib.fix_duplicate_loaders(self.library.root)
        if not parked:
            return ""
        return (f"Fixed: two ASI loaders. Kept {kept}, parked {', '.join(parked)} as *.shrine-off "
                "(rename it back to undo).")

    def launch_summary(self) -> str:
        st = self.last_launch
        if not st:
            return ""
        if self.library and (not report_mod.is_final(st) or not st.get("result_logged")
                             or len(st.get("crashes_logged", [])) < len(st.get("crashes", []))
                             or __import__("time").time() - report_mod._parse_iso(st.get("started_utc", "")) < report_mod.CRASH_WATCH):  # noqa: SLF001
            try:
                report_mod.tick(self.settings_file, self.library.root, st)
            except Exception:  # noqa: BLE001
                pass
        return st.get("summary", "")

    def log(self, action: str, detail: str) -> None:
        report_mod.log(self.library.root if self.library else None, action, detail)

    def snapshot(self) -> Dict[str, Any]:
        snap = self._snapshot_plain()
        try:
            snap["last_launch"] = self.launch_summary()
        except Exception:  # noqa: BLE001
            snap["last_launch"] = ""
        snap["report_tip"] = bool(snap["root"]) and not shrine_prefs.report_tip_shown(self.settings_file)
        return snap

    def _snapshot_plain(self) -> Dict[str, Any]:
        with self.lock:
            notice = ""
            if self.library and self.auto_fix_loader and not settings_mod.is_game_running():
                try:
                    notice = self.fix_loaders()
                except OSError as err:
                    notice = f"Could not park the extra ASI loader: {err}"
            if self.library and not self.outfits_checked and not settings_mod.is_game_running():
                self.outfits_checked = True
                self.outfit_error = lib.rdb_skins.refresh_if_stale(self.library.root)
            if notice:
                self.loader_notice = notice
            return self._snapshot_locked()

    def _snapshot_locked(self) -> Dict[str, Any]:
        if True:
            if not self.library:
                return {
                    "root": "",
                    "auto_fix_loader": self.auto_fix_loader,
                    "game_running": settings_mod.is_game_running(),
                    "mods": [],
                    "loader_clashes": [],
                    "categories": [],
                    "keybinds": [],
                    "conflicts": [],
                }
            mods = self.library.read()
            dup_ual = len(lib.scan_ual_loaders(self.library.root)) >= 2
            clashes = [
                {"left": l, "right": r, "why": why, "fixable": dup_ual and why.startswith("Two ASI loaders")}
                for l, r, why in lib.scan_loader_clashes(self.library.root)
            ]
            assert self.settings_store is not None and self.keybind_store is not None
            self.settings_store.reload()
            self.keybind_store.reload(self.library, self.settings_store)
            return {
                "root": self.library.root,
                "auto_fix_loader": self.auto_fix_loader,
                "loader_notice": " ".join(t for t in (self.loader_notice, self.outfit_error or lib.outfit_problem(self.library.root, mods)) if t),
                "game_running": settings_mod.is_game_running(),
                "outfit_headings": [{"game": g, "name": n, "empty": e} for g, n, e in outfit_origin.HEADINGS],
                "mods": [
                    {
                        "name": m.name,
                        "shown_name": m.shown_name,
                        "enabled": m.enabled,
                        "conflict": m.conflict,
                        "clash_text": m.clash_text,
                        "size": m.size,
                        "is_skin": m.is_skin,
                        "outfit_game": m.outfit_game,
                        "can_switch": m.can_switch,
                        "notes": shrine_notes.mod_notes(m, mods),
                        "config": os.path.basename(self.library.companion_config_path(m) or ""),
                        "is_module": m.is_module,
                        "pack_id": m.pack_id,
                        "pack_name": m.pack_name,
                        "is_custom_pack": bool(m.pack_name and self.library.is_custom_pack(m.pack_name)),
                        "combos": [{"line": c["line"], "lit": c["lit"]} for c in lib.combo_lines(m, mods)] if not m.conflict else [],
                        "disarmed": self.library.disarmed_at_start(m),
                        "trials": lib.is_trials_mod(m) and not m.conflict,
                    }
                    for m in mods
                ],
                "loader_clashes": clashes,
                "outdated": [w.mod_name for w in lib.inspect_mod_compat(self.library.root, mods).enabled_outdated],
                "gamepad_choices": list(keybinds_mod.KeyMap.GAMEPAD_CHOICES),
                "categories": [
                    {
                        "off_note": shrine_notes.module_off_note(c, mods),
                        "id": c.id,
                        "name": c.name,
                        "group": c.group,
                        "ini_display": c.ini_display,
                        "charts": [{"label": lbl, "idx": ci} for ci, (lbl, _p) in enumerate(c.chart_files)],
                        "items": [
                            {
                                "id": it.id,
                                "section": it.section,
                                "label": it.label,
                                "help": it.help,
                                "kind": it.kind,
                                "value": it.value,
                                "default": it.default,
                                "choices": it.choices,
                                "lo": it.lo,
                                "hi": it.hi,
                                "step": it.step,
                                "live": it.live,
                                "experimental": it.experimental,
                                "modified": it.is_modified,
                                "swatch": color_list.swatch(it),
                                "part": it.color_of is not None,
                            }
                            for it in c.items
                            if not it.tucked
                        ],
                    }
                    for c in self.settings_store.categories
                ],
                "keybinds": [
                    {
                        "id": e.id,
                        "mod_display_name": e.mod_display_name,
                        "label": e.label,
                        "help": e.help,
                        "display_key": e.display_key,
                        "ini_display": e.ini_display,
                        "is_mod_enabled": e.is_mod_enabled,
                        "conflict_group": e.conflict_group,
                        "editable": e.editable,
                        "modified": e.is_modified,
                        "bound": bool(e.canonical_key),
                        "gamepad": e.raw_value if e.format == keybinds_mod.KeybindFormat.GAMEPAD else None,
                    }
                    for e in self.keybind_store.entries
                ],
                "conflicts": [
                    {
                        "display_key": c.display_key,
                        "entries": [f"{e.mod_display_name}: {e.label}" for e in c.entries],
                    }
                    for c in self.keybind_store.conflicts
                ],
            }


HTML_PAGE = """<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>Nioh 3 Mod Forge</title>
<style>
:root{--bg:#161513;--header:#12110f;--panel:#1c1a18;--bar:#24221f;--hover:#2e2b27;--accent:#d4a553;--fg:#efe9de;--sec:#aaa398;--muted:#8a847a;--edge:#2a2723;--edge-hi:#3a3630;--ok-bg:#18241e;--ok-bd:#2d4a3b;--ok-fg:#8ad9b0;--ok-dot:#4cc38a;--warn-bg:#211b14;--warn-bd:#4f3d23;--warn-fg:#e5b567;--err-fg:#f29194;--err-bd:#522b2b;}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.45 system-ui,-apple-system,Segoe UI,sans-serif;}
header{padding:14px 24px;border-bottom:1px solid #26231f;background:var(--header);display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap;}
h1{margin:0;font:600 18px system-ui,-apple-system,Segoe UI,sans-serif;letter-spacing:-0.01em;color:var(--fg);}
.wrap{max-width:1080px;margin:0 auto;padding:18px 24px 76px;}
.tabs{display:flex;gap:4px;margin-bottom:16px;align-items:center;flex-wrap:wrap;border-bottom:1px solid #26231f;padding-bottom:8px;}
button{background:var(--bar);color:var(--fg);border:1px solid #302d28;border-radius:6px;padding:6px 13px;cursor:pointer;font-weight:500;font-size:13px;}
button:hover{background:var(--hover);border-color:var(--edge-hi);}
button:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--accent);outline-offset:2px;}
button.primary{background:#c99a49;color:#141210;border-color:#dfb466;font-weight:600;}
button.primary:hover{background:#d6a858;border-color:#eac37b;}
button.toggle-on,button.toggle-off{position:relative;width:44px;height:22px;padding:0;border-radius:11px;font-size:0;color:transparent;flex-shrink:0;}
button.toggle-on{background:var(--ok-bg);border-color:var(--ok-bd);}
button.toggle-off{background:#191715;border-color:#34302b;}
button.toggle-on::after,button.toggle-off::after{content:'';position:absolute;top:2px;width:16px;height:16px;border-radius:8px;transition:left .12s;}
button.toggle-on::after{left:24px;background:var(--ok-fg);}
button.toggle-off::after{left:2px;background:var(--muted);}
.tabs button.tab{background:transparent;border:none;border-bottom:2px solid transparent;border-radius:0;color:var(--muted);padding:6px 12px 10px;margin-bottom:-9px;}
.tabs button.tab:hover{color:var(--fg);background:transparent;}
.tabs button.tab.active{color:var(--fg);border-bottom-color:var(--accent);font-weight:600;}
.drop{border:1px dashed var(--edge-hi);background:#191715;border-radius:10px;padding:16px 18px;margin-bottom:14px;display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap;}
.drop.over{background:#211d17;border-color:var(--accent);}
.card{background:var(--panel);border:1px solid var(--edge);border-radius:8px;padding:11px 14px;margin-bottom:6px;display:flex;justify-content:space-between;align-items:center;gap:12px;}
.card:hover{background:#22201d;border-color:var(--edge-hi);}
.dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:9px;vertical-align:middle;background:#504c46;}
.dot.on{background:var(--ok-dot);}.dot.warn{background:var(--warn-fg);}
.pill{font-size:11px;color:var(--sec);background:var(--bar);border:1px solid #2d2a25;padding:1px 6px;border-radius:4px;margin-left:7px;font-weight:500;}
.keycap{font:600 12px ui-monospace,SFMono-Regular,Consolas,monospace;color:var(--fg);background:var(--bar);border:1px solid var(--edge-hi);padding:3px 9px;border-radius:5px;}
.banner{background:var(--warn-bg);border:1px solid var(--warn-bd);color:var(--warn-fg);padding:10px 14px;border-radius:8px;margin-bottom:12px;}
.muted{color:var(--muted);font-size:12px;}input[type=text],select{background:var(--panel);color:var(--fg);border:1px solid #302d28;border-radius:6px;padding:6px 10px;}
footer{position:fixed;bottom:0;left:0;right:0;background:var(--header);border-top:1px solid #26231f;padding:10px 24px;display:flex;justify-content:space-between;align-items:center;gap:10px;}
.hidden{display:none!important;}
</style></head><body>
<header>
  <div><h1>Nioh 3 Mod Forge</h1><div class="muted" id="rootLbl">Loading...</div></div>
  <div style="display:flex;gap:8px;align-items:center;">
    <input id="rootInput" type="text" placeholder="/path/to/Nioh3" style="width:280px">
    <button onclick="setFolder()">Choose folder</button>
  </div>
</header>
<div class="wrap">
  <div class="tabs">
    <button id="tMods" class="tab active" onclick="showTab('mods')">Mods</button>
    <button id="tSettings" class="tab" onclick="showTab('settings')">Settings</button>
    <button id="tKeybinds" class="tab" onclick="showTab('keybinds')">Keybinds</button>
    <button id="tFolders" class="tab" onclick="showTab('folders')">Folders</button>
    <button id="autoFixBtn" onclick="toggleAutoFix()" style="margin-left:auto">Auto-fix ASI / dinput8: On</button>
  </div>
  <div id="clashesBox"></div>
  <div style="display:flex;gap:10px;margin-bottom:12px;align-items:center"><input id="q" type="text" placeholder="Search mods, settings and keybinds" style="width:300px" oninput="render()"><span id="runBadge" class="muted"></span></div>
  <div id="tabMods">
    <div id="dropZone" class="drop">
      <div><strong>Drop mods, skins, or archives here</strong><div class="muted">Supports .asi, outfit .zip/.rar/.7z packs, plugin folders, proxy DLLs, and combo trials (.txt) — new mods start Off.</div></div>
      <div style="display:flex;gap:8px;align-items:center"><input id="filePick" type="file" multiple style="display:none" onchange="uploadFiles(this.files)"><button onclick="openPackModal(null)">+ Mod Pack</button><button onclick="document.getElementById('filePick').click()">Browse files</button></div>
    </div>
    <div id="packModal" class="hidden" style="background:var(--panel);border:1px solid var(--edge-hi);border-radius:8px;padding:14px;margin-bottom:12px">
      <div style="margin-bottom:8px"><strong id="packModalTitle" style="color:var(--fg)">Create Mod Pack</strong></div>
      <input id="packNameIn" type="text" placeholder="Pack name (e.g. Combat Overhaul)" style="width:100%;margin-bottom:8px">
      <div id="packModChecks" style="max-height:180px;overflow:auto;border:1px solid var(--edge);background:#191715;padding:8px;border-radius:6px;margin-bottom:10px"></div>
      <div style="display:flex;gap:8px;justify-content:flex-end">
        <button id="packUngroupBtn" class="hidden" style="margin-right:auto;color:var(--err-fg);border-color:var(--err-bd)" onclick="ungroupPack()">Ungroup pack</button>
        <button onclick="closePackModal()">Cancel</button>
        <button class="primary" onclick="savePackModal()">Save pack</button>
      </div>
    </div>
    <div id="modsList"></div>
  </div>
  <div id="tabSettings" class="hidden">
    <div style="display:flex;gap:10px;margin-bottom:10px;"><select id="catSel" onchange="renderSettings()" style="min-width:260px"></select><button id="advBtn" onclick="SHOW_ADV=!SHOW_ADV;render()">Advanced: Off</button><button id="resetSecBtn" onclick="resetSection()">Reset section</button></div>
    <div id="settingsList"></div>
  </div>
  <div id="tabKeybinds" class="hidden">
    <div style="display:flex;gap:10px;margin-bottom:10px"><button id="disBtn" onclick="SHOW_DISABLED=!SHOW_DISABLED;render()">Disabled mods: Off</button><button onclick="resetKeys('')">Reset all</button></div>
    <div id="kbBanner"></div>
    <div id="kbList"></div>
  </div>
  <div id="tabFolders" class="hidden">
    <div class="muted" style="margin-bottom:8px">Opens each place in your file manager (files open their folder). Missing places are greyed out. <button onclick="loadFolders()" style="margin-left:8px">Refresh</button></div>
    <div id="foldersList"></div>
  </div>
</div>
<footer>
  <div style="min-width:0;flex:1">
    <div id="status" class="muted">Ready.</div>
    <div id="lastLaunchRow" class="muted hidden" style="font-size:12px;margin-top:3px"><span id="lastLaunch"></span> <a href="#" onclick="showLastLaunch();return false" style="color:var(--accent)">what loaded</a></div>
  </div>
  <div style="display:flex;gap:8px;">
    <button onclick="openReport('footer Report issue button')">Report issue</button>
    <button id="toggleAllBtn" onclick="toggleAll()">Disable all mods</button>
    <button onclick="openLaunchWith()" title="How Launch Nioh 3 starts the game">Launch with…</button>
    <button class="primary" onclick="launchGame()">Launch Nioh 3</button>
  </div>
</footer>
<div id="launchWithPanel" class="hidden" style="position:fixed;left:50%;bottom:70px;transform:translateX(-50%);width:min(620px,94vw);background:var(--panel);border:1px solid var(--edge-hi);border-radius:8px;padding:14px;z-index:20">
  <div style="margin-bottom:8px"><strong style="color:var(--fg)">Launch with</strong> <span class="muted">— how Launch Nioh 3 starts the game</span></div>
  <label><input type="radio" name="lwMethod" value="steam" onchange="previewLaunchWith()"> Steam (default)</label>
  <label style="margin-left:14px"><input type="radio" name="lwMethod" value="custom" onchange="previewLaunchWith()"> Custom command</label>
  <div class="muted" style="margin-top:8px">Program (full path, or a command on PATH such as lutris)</div>
  <input id="lwProgram" style="width:100%" oninput="previewLaunchWith()">
  <div class="muted" style="margin-top:6px">Arguments (optional, never run through a shell; NAME=value words are set as environment variables)</div>
  <input id="lwArgs" style="width:100%" oninput="previewLaunchWith()">
  <div class="muted" style="margin-top:6px">Working folder (optional)</div>
  <input id="lwCwd" style="width:100%" oninput="previewLaunchWith()">
  <div id="lwHint" class="muted" style="margin-top:6px"></div>
  <div id="lwStatus" class="muted" style="margin-top:8px;white-space:pre-line"></div>
  <div class="muted" style="margin-top:4px">Nioh3.exe can't start by itself on Linux (it needs Proton), so use Steam or your launcher's command.</div>
  <div id="lwNote" class="muted" style="margin-top:2px;font-style:italic"></div>
  <div style="display:flex;gap:8px;justify-content:flex-end;margin-top:10px">
    <button onclick="document.getElementById('launchWithPanel').classList.add('hidden')">Close</button>
    <button class="primary" onclick="saveLaunchWith()">Save</button>
  </div>
</div>
<div id="reportPanel" class="hidden" style="position:fixed;left:50%;top:6vh;transform:translateX(-50%);width:min(640px,94vw);background:var(--panel);border:1px solid var(--edge-hi);border-radius:8px;padding:14px;z-index:30">
  <div style="margin-bottom:6px"><strong style="color:var(--fg)">Report a problem</strong> <span class="muted">— goes straight to the mod team, like the Report box in the game's mod menu</span></div>
  <select id="repCat"></select>
  <div class="muted" style="margin-top:8px">What went wrong? (what you did, what you expected, what happened)</div>
  <textarea id="repText" maxlength="900" style="width:100%;height:120px"></textarea>
  <div class="muted" style="margin-top:6px">Contact (optional: Discord or Nexus name)</div>
  <input id="repContact" maxlength="80" style="width:100%">
  <label style="display:block;margin-top:8px"><input type="checkbox" id="repShare" checked> Attach logs and diagnostics (needed to send). Your user name, PC name and Steam id are removed.</label>
  <div id="repIncluded" class="muted" style="margin-top:8px;font-size:12px"></div>
  <div id="repStatus" class="muted" style="margin-top:8px"></div>
  <div style="display:flex;gap:8px;justify-content:flex-end;margin-top:10px">
    <button style="margin-right:auto" onclick="showReportTip()">How to report</button>
    <button onclick="document.getElementById('reportPanel').classList.add('hidden')">Close</button>
    <button class="primary" id="repSend" onclick="sendReport()">Send</button>
  </div>
</div>
<div id="tipPanel" class="hidden" style="position:fixed;left:50%;top:14vh;transform:translateX(-50%);width:min(500px,94vw);background:var(--panel);border:1px solid var(--edge-hi);border-radius:8px;padding:14px;z-index:40">
  <div style="margin-bottom:6px"><strong style="color:var(--fg)">How to report</strong></div>
  <div style="white-space:pre-line">__REPORT_TIP__</div>
  <div style="display:flex;justify-content:flex-end;margin-top:10px"><button class="primary" id="tipOk" onclick="closeReportTip()">Got it</button></div>
</div>
<div id="launchPanel" class="hidden" style="position:fixed;left:50%;top:6vh;transform:translateX(-50%);width:min(820px,96vw);background:var(--panel);border:1px solid var(--edge-hi);border-radius:8px;padding:14px;z-index:30">
  <pre id="launchDetails" style="max-height:70vh;overflow:auto;white-space:pre;font-size:12px"></pre>
  <div style="display:flex;justify-content:flex-end"><button onclick="document.getElementById('launchPanel').classList.add('hidden')">Close</button></div>
</div>
<script>
const TOKEN = __TOKEN__;
let REP_ORIGIN = '';
async function openReport(button){
  REP_ORIGIN = button;
  const sel = document.getElementById('repCat');
  const d = await api('/api/report_open', {button});
  sel.innerHTML=''; (d.categories||[]).forEach(c=>{const o=document.createElement('option'); o.textContent=c; sel.appendChild(o);});
  document.getElementById('repStatus').textContent=''; document.getElementById('repSend').disabled=false;
  document.getElementById('repIncluded').textContent = d.preview || '';
  document.getElementById('reportPanel').classList.remove('hidden');
}
function showReportTip(){ document.getElementById('tipPanel').classList.remove('hidden'); document.getElementById('tipOk').focus(); }
async function closeReportTip(){
  document.getElementById('tipPanel').classList.add('hidden');
  if (STATE && STATE.report_tip) await api('/api/report_tip_seen', {});
}
async function sendReport(){
  const b = document.getElementById('repSend'); b.disabled = true;
  document.getElementById('repStatus').textContent = 'Sending (report, then the logs bundle)...';
  const d = await api('/api/report', {button: REP_ORIGIN, category: document.getElementById('repCat').value, text: document.getElementById('repText').value,
    contact: document.getElementById('repContact').value, share: document.getElementById('repShare').checked,
    preview: document.getElementById('repIncluded').textContent});
  document.getElementById('repStatus').textContent = d.report_status || d.error || '';
  if (!d.report_ok) b.disabled = false;
}
async function showLastLaunch(){
  const d = await api('/api/last_launch', {});
  document.getElementById('launchDetails').textContent = d.details || 'No launch from Mod Forge recorded yet.';
  document.getElementById('launchPanel').classList.remove('hidden');
}
let STATE = null, CUR_TAB = 'mods', SHOWN_NOTICE = '', SHOW_ADV = false, SHOW_DISABLED = false;
function esc(s){ const d=document.createElement('div'); d.textContent=s==null?'':String(s); return d.innerHTML; }
function hit(...parts){ const hay=parts.join('|').toLowerCase(); return document.getElementById('q').value.toLowerCase().split(' ').every(w=>hay.includes(w)); }
function smallBtn(text, fn){ const b=document.createElement('button'); b.textContent=text; b.style.color='var(--muted)'; b.onclick=fn; return b; }
async function askFirst(path, body){ const d=await api(path, body); if(d.question && confirm(d.question)) api(path, Object.assign({confirmed:true}, body)); }
function renameMod(m){ const t=prompt('Name shown for '+m.name+' (empty = its own name)', m.shown_name); if(t!==null) api('/api/rename',{name:m.name,title:t}); }
function deleteMod(m){
  if(!confirm(`Permanently delete "${m.shown_name}" (${m.name}) from your Nioh 3 folder?`)) return;
  const cfg=!!m.config && confirm(`Also delete its settings file ${m.config}? Cancel keeps it.`);
  api('/api/delete',{name:m.name,delete_config:cfg});
}
function resetSection(){ const s=document.getElementById('catSel'); if(s.value && confirm('Set every setting on this page back to its default?')) api('/api/settings/reset_section',{id:s.value}); }
function resetKeys(mod){ if(confirm(mod?`Set the keybinds of ${mod} back to their defaults?`:'Set every keybind back to its default?')) api('/api/keybinds/reset_all',{mod}); }
let onRebindKey = null;
function stopRebind(){ if (onRebindKey) window.removeEventListener('keydown', onRebindKey, true); onRebindKey = null; }
function rebindKey(e, btn){
  stopRebind();
  btn.textContent='Press a key (Esc = cancel)';
  onRebindKey=ev=>{
    ev.preventDefault(); ev.stopPropagation();
    if([16,17,18,91,92].includes(ev.keyCode)) return;
    if(ev.key==='Escape') { render(); return; }
    stopRebind();
    api('/api/keybinds/set',{id:e.id,vk:ev.keyCode,ctrl:ev.ctrlKey,shift:ev.shiftKey,alt:ev.altKey});
  };
  window.addEventListener('keydown', onRebindKey, true);
}
async function api(path, body) {
  const r = await fetch(path, {method: body ? 'POST' : 'GET', headers: {'X-Forge-Token': TOKEN, 'Content-Type': 'application/json'}, body: body ? JSON.stringify(body) : undefined});
  const d = await r.json();
  if (d.message) document.getElementById('status').textContent = d.message;
  if (d.error) document.getElementById('status').textContent = 'Error: ' + d.error;
  if (d.state) { STATE = d.state; render(); }
  return d;
}
function showTab(t){
  CUR_TAB = t;
  if (t==='folders') loadFolders();
  ['mods','settings','keybinds','folders'].forEach(k=>{
    document.getElementById('tab'+k[0].toUpperCase()+k.slice(1)).classList.toggle('hidden', k!==t);
    document.getElementById('t'+k[0].toUpperCase()+k.slice(1)).classList.toggle('active', k===t);
  });
}
function render(){
  if (!STATE) return;
  stopRebind();
  const ll = STATE.last_launch || '';
  document.getElementById('lastLaunchRow').classList.toggle('hidden', !ll);
  document.getElementById('lastLaunch').textContent = ll;
  document.getElementById('rootLbl').textContent = STATE.root || 'No Nioh 3 folder selected';
  document.getElementById('rootInput').value = STATE.root || '';
  document.getElementById('autoFixBtn').textContent = 'Auto-fix ASI / dinput8: ' + (STATE.auto_fix_loader ? 'On' : 'Off');
  document.getElementById('tKeybinds').textContent = STATE.conflicts.length ? `Keybinds (${STATE.conflicts.length})` : 'Keybinds';
  const anyOn = STATE.mods.some(m=>m.enabled && !m.conflict);
  document.getElementById('toggleAllBtn').textContent = anyOn ? 'Disable all mods' : 'Enable all mods';
  document.getElementById('runBadge').textContent = STATE.game_running ? '● Nioh 3 is running' : '';
  document.getElementById('advBtn').textContent = 'Advanced: ' + (SHOW_ADV ? 'On' : 'Off');
  document.getElementById('disBtn').textContent = 'Disabled mods: ' + (SHOW_DISABLED ? 'On' : 'Off');
  const cb = document.getElementById('clashesBox'); cb.innerHTML = '';
  if ((STATE.outdated||[]).length){ const d=document.createElement('div'); d.className='banner'; d.textContent=STATE.outdated.join(', ')+' may not be compatible with your game version. Check for an update, or turn it off if something acts up.'; cb.appendChild(d); }
  if (STATE.loader_notice && STATE.loader_notice !== SHOWN_NOTICE) { SHOWN_NOTICE = STATE.loader_notice; document.getElementById('status').textContent = STATE.loader_notice; }
  STATE.loader_clashes.forEach(c=>{const d=document.createElement('div');d.className='banner';d.textContent=`CLASH (${c.left} / ${c.right}): ${c.why}`;
    if (c.fixable){const b=document.createElement('button');b.textContent='Fix it';b.style.marginLeft='12px';b.title='Keep dinput8.dll, park the extra loader as *.shrine-off (reversible)';b.onclick=()=>api('/api/fix_loaders',{});d.appendChild(b);}
    cb.appendChild(d);});
  const ml = document.getElementById('modsList'); ml.innerHTML = '';
  const packCounts = {};
  const shownMods = STATE.mods.filter(m=>hit(m.shown_name, m.name, m.pack_name));
  const searching = !!document.getElementById('q').value.trim();
  shownMods.forEach(m=>{ if (m.pack_id) packCounts[m.pack_id] = (packCounts[m.pack_id]||0)+1; });
  const emittedPacks = new Set();
  const makeCard = (m) => {
    const c=document.createElement('div'); c.className='card';
    const warnHtml = m.disarmed ? `<div style="color:var(--warn-fg);font-size:12px;margin-top:4px">Starts off in-game (${esc(m.disarmed.ini_name)}: enabled_at_start=0) — press ${esc(m.disarmed.hotkey_label)} in-game or click Enable at start.</div>` : '';
    const dotCls = m.conflict ? 'dot warn' : m.enabled ? 'dot on' : 'dot';
    c.innerHTML=`<div><strong><span class="${dotCls}"></span>${esc(m.shown_name)}${m.is_skin?'<span class="pill">Outfit</span>':''}</strong><div class="muted" style="margin-left:17px">${esc(m.name)}${m.notes.about?' — '+esc(m.notes.about):''}</div>${warnHtml}</div>`;
    m.notes.warnings.forEach(w=>{const d=document.createElement('div'); d.style.cssText='margin-left:17px;font-size:12px;color:var(--warn-fg)'; d.textContent=w; c.firstChild.appendChild(d);});
    (m.combos||[]).forEach(cb=>{const d=document.createElement('div'); d.className='combo'; d.style.cssText=`margin-left:17px;font-size:12px;color:${cb.lit?'var(--combo-lit,#E8C77A)':'var(--muted)'}`;
      d.textContent='\u2726 '+cb.line; c.firstChild.appendChild(d);});
    const b=document.createElement('button'); b.textContent=m.conflict?'Conflict':(m.enabled?'On':'Off');
    b.className = m.conflict ? '' : (m.enabled ? 'toggle-on' : 'toggle-off');
    b.disabled = !m.can_switch;
    if (m.can_switch) b.onclick=()=>askFirst('/api/toggle', {name:m.name});
    const del=document.createElement('button'); del.textContent='Delete'; del.style.color='var(--muted)';
    del.onclick=()=>deleteMod(m);
    const act=document.createElement('div'); act.style.display='flex'; act.style.gap='6px'; act.style.alignItems='center';
    if (m.disarmed) {
      const arm=document.createElement('button'); arm.textContent='Enable at start'; arm.style.color='var(--warn-fg)'; arm.style.borderColor='var(--warn-bd)';
      arm.onclick=()=>api('/api/enable_at_start', {name:m.name});
      act.appendChild(arm);
    }
    if (m.trials) act.appendChild(smallBtn('Open trials folder', ()=>api('/api/open_trials',{})));
    act.appendChild(smallBtn('Rename', ()=>renameMod(m)));
    act.appendChild(del); act.appendChild(b); c.appendChild(act); return c;
  };
  window._openPacks = window._openPacks || {};
  const outfit = m => m.is_skin && !m.pack_id;  // under its heading below
  shownMods.filter(m=>!outfit(m)).forEach(m=>{
    if (!searching && m.pack_id && packCounts[m.pack_id] >= 2) {
      if (emittedPacks.has(m.pack_id)) return;
      emittedPacks.add(m.pack_id);
      const members = STATE.mods.filter(x=>x.pack_id===m.pack_id);
      const active = members.filter(x=>x.enabled && !x.conflict).length;
      const open = !!window._openPacks[m.pack_id];
      const hdr=document.createElement('div'); hdr.className='card';
      hdr.style.cursor='pointer';
      const titleDiv=document.createElement('div');
      const pDot = active === members.length ? 'dot on' : active ? 'dot warn' : 'dot';
      titleDiv.innerHTML=`<strong>${open?'▾':'▸'} <span class="${pDot}" style="margin-left:4px"></span>${esc(m.pack_name)}<span class="pill">${active}/${members.length} on</span></strong><div class="muted" style="margin-left:20px">${esc(members.map(x=>x.shown_name).join(' · '))}</div>`;
      titleDiv.onclick=()=>{ window._openPacks[m.pack_id]=!open; render(); };
      const pb=document.createElement('button'); pb.textContent=active?`On (${active}/${members.length})`:'Off';
      pb.className = active ? 'toggle-on' : 'toggle-off';
      pb.onclick=(ev)=>{ ev.stopPropagation(); askFirst('/api/toggle_pack', {pack_id:m.pack_id, enabled: !active}); };
      const pact=document.createElement('div'); pact.style.display='flex'; pact.style.gap='6px'; pact.style.alignItems='center';
      if (m.is_custom_pack) {
        const eb=document.createElement('button'); eb.textContent='Edit';
        eb.onclick=(ev)=>{ ev.stopPropagation(); openPackModal(m.pack_name); };
        pact.appendChild(eb);
      }
      pact.appendChild(pb);
      hdr.appendChild(titleDiv); hdr.appendChild(pact); ml.appendChild(hdr);
      if (open) {
        const sub=document.createElement('div'); sub.style.marginLeft='18px'; sub.style.borderLeft='1px solid var(--edge)'; sub.style.paddingLeft='12px';
        members.forEach(x=>sub.appendChild(makeCard(x)));
        ml.appendChild(sub);
      }
      return;
    }
    ml.appendChild(makeCard(m));
  });
  STATE.outfit_headings.forEach(h=>{  // always there, so that a player knows which outfits can be added
    const mine = shownMods.filter(m=>outfit(m) && m.outfit_game===h.game);
    if (!STATE.root || !(mine.length || (!searching && h.empty))) return;
    const t=document.createElement('div'); t.className='outfit-heading'; t.style.cssText='margin:14px 0 6px;font-weight:600'; t.textContent='Outfits: '+h.name; ml.appendChild(t);
    if (!mine.length){ const e=document.createElement('div'); e.className='muted'; e.textContent=h.empty; ml.appendChild(e); }
    mine.forEach(m=>ml.appendChild(makeCard(m)));
  });
  const sel = document.getElementById('catSel'); const prev = sel.value; sel.innerHTML='';
  STATE.categories.forEach(cat=>{const o=document.createElement('option');o.value=cat.id;o.textContent=`${cat.group} — ${cat.name} (${cat.ini_display})`;sel.appendChild(o);});
  if (prev && [...sel.options].some(o=>o.value===prev)) sel.value = prev;
  renderSettings();
  const kbB = document.getElementById('kbBanner'); kbB.innerHTML='';
  if (STATE.conflicts.length){
    const d=document.createElement('div'); d.className='banner';
    d.innerHTML=`<strong>${STATE.conflicts.length} shortcut conflict(s):</strong> ` + esc(STATE.conflicts.map(c=>`[${c.display_key}] ${c.entries.join(' · ')}`).join(' · '));
    const btn=document.createElement('button'); btn.style.marginLeft='10px'; btn.textContent='Auto-Resolve Conflicts';
    btn.onclick=()=>api('/api/keybinds/resolve', {}); d.appendChild(btn); kbB.appendChild(d);
  }
  const kl = document.getElementById('kbList'); kl.innerHTML='';
  STATE.keybinds.filter(e=>(SHOW_DISABLED||e.is_mod_enabled) && hit(e.mod_display_name,e.label,e.display_key)).forEach(e=>{
    const c=document.createElement('div'); c.className='card';
    if (e.conflict_group) { c.style.background='var(--warn-bg)'; c.style.borderColor='var(--warn-bd)'; }
    c.innerHTML=`<div><strong>${esc(e.mod_display_name)} — ${esc(e.label)}</strong><div class="muted">${esc(e.ini_display)}${e.is_mod_enabled?'':' — mod is off'}</div>${e.help?`<div class="muted">${esc(e.help)}</div>`:''}</div>`;
    const act=document.createElement('div'); act.style.cssText='display:flex;gap:6px;align-items:center';
    const cap=document.createElement('span'); cap.className='keycap'; cap.textContent=e.display_key; act.appendChild(cap);
    if (e.editable && e.gamepad!==null){
      const s=document.createElement('select'); const cur=e.gamepad||'None';
      [...new Set(STATE.gamepad_choices.concat([cur]))].forEach(g=>{const o=document.createElement('option'); o.value=o.textContent=g; o.selected=g===cur; s.appendChild(o);});
      s.onchange=()=>api('/api/keybinds/set',{id:e.id,gamepad:s.value}); act.appendChild(s);
    } else if (e.editable){
      const rb=smallBtn('Rebind', ()=>rebindKey(e, rb)); act.appendChild(rb);
      if (e.bound) act.appendChild(smallBtn('Off', ()=>api('/api/keybinds/set',{id:e.id,vk:0})));
    }
    if (e.editable && e.modified) act.appendChild(smallBtn('Reset', ()=>api('/api/keybinds/set',{id:e.id,reset:true})));
    c.appendChild(act);
    kl.appendChild(c);
  });
}
let ACTIVE_SEC = {};
let ACTIVE_CHART = {};
function renderSettings(){
  const sl=document.getElementById('settingsList'); sl.innerHTML='';
  if (!STATE) return;
  const typed=document.getElementById('q').value.trim();
  document.getElementById('resetSecBtn').disabled=!!typed;
  if (typed){
    let n=0;
    STATE.categories.forEach(cat=>{
      const hits=cat.items.filter(it=>(SHOW_ADV||!it.experimental) && hit(it.label,it.section,it.help,cat.name,cat.group));
      if (!hits.length) return;
      n+=hits.length;
      const h=document.createElement('div'); h.className='muted'; h.style.margin='12px 0 4px'; h.textContent=`${cat.group} — ${cat.name} (${cat.ini_display})`; sl.appendChild(h);
      hits.forEach(it=>sl.appendChild(settingCard(it)));
    });
    if (!n) sl.textContent='No settings match. Turn Advanced on to search those too.';
    return;
  }
  const cid=document.getElementById('catSel').value;
  const cat=STATE.categories.find(c=>c.id===cid); if (!cat) return;
  if (cat.charts && cat.charts.length){
    let cidx = ACTIVE_CHART[cid] || 0;
    if (cidx >= cat.charts.length) cidx = 0;
    const bar=document.createElement('div'); bar.style.cssText='display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px;';
    cat.charts.forEach(ch=>{
      const b=document.createElement('button'); b.textContent=ch.label;
      if (ch.idx===cidx) b.className='primary';
      b.onclick=()=>{ ACTIVE_CHART[cid]=ch.idx; renderSettings(); };
      bar.appendChild(b);
    });
    sl.appendChild(bar);
    const img=document.createElement('img');
    img.src=`/api/chart?cat=${encodeURIComponent(cid)}&idx=${cidx}`;
    img.style.cssText='max-width:100%;border:1px solid var(--border);border-radius:8px;background:#181614;padding:6px;';
    sl.appendChild(img);
    return;
  }
  if (cat.off_note){ const d=document.createElement('div'); d.className='banner'; d.textContent=cat.off_note; sl.appendChild(d); }
  let vis = cat.items.filter(it=>SHOW_ADV||!it.experimental);
  const secs = [...new Set(vis.map(it=>it.section||'General'))];
  if (secs.length >= 2 && vis.length > 24){
    let curSec = ACTIVE_SEC[cid] || secs[0];
    if (curSec !== '__ALL__' && !secs.includes(curSec)) curSec = secs[0];
    const bar=document.createElement('div'); bar.style.cssText='display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px;';
    secs.concat(['__ALL__']).forEach(s=>{
      const b=document.createElement('button'); b.textContent=(s==='__ALL__')?`All (${vis.length})`:s;
      if (s===curSec) b.className='primary';
      b.onclick=()=>{ ACTIVE_SEC[cid]=s; renderSettings(); };
      bar.appendChild(b);
    });
    sl.appendChild(bar);
    if (curSec !== '__ALL__') vis = vis.filter(it=>(it.section||'General')===curSec);
  }
  vis.forEach(it=>sl.appendChild(settingCard(it)));
}
function settingCard(it){
    const c=document.createElement('div'); c.className='card'; if (it.part) c.style.marginLeft='22px';
    const info=document.createElement('div');
    const st=document.createElement('strong'); st.textContent=it.label||''; info.appendChild(st);
    if (it.modified && it.kind!=='manual'){ const r=smallBtn('Reset', ()=>api('/api/setting',{id:it.id,reset:true})); r.style.cssText='margin-left:8px;padding:1px 7px;font-size:11px;color:var(--muted)'; info.appendChild(r); }
    if (it.help){ const hp=document.createElement('div'); hp.className='muted'; hp.textContent=it.help; info.appendChild(hp); }
    c.appendChild(info);
    if (it.kind==='toggle'){
      const on=['1','true','on','yes'].includes(String(it.value||'').toLowerCase());
      const b=document.createElement('button'); b.textContent=on?'On':'Off'; b.title=on?'On':'Off'; b.className=on?'toggle-on':'toggle-off';
      b.onclick=()=>api('/api/setting',{id:it.id,value:on?'0':'1'}); c.appendChild(b);
    } else if (it.kind==='choice' && it.choices.length){
      const s=document.createElement('select');
      it.choices.forEach(([v,l])=>{const o=document.createElement('option');o.value=v;o.textContent=l;if(v.toLowerCase()===String(it.value||'').toLowerCase())o.selected=true;s.appendChild(o);});
      s.onchange=()=>api('/api/setting',{id:it.id,value:s.value});
      if (it.swatch){ const w=document.createElement('span'); w.style.cssText='display:inline-block;width:24px;height:18px;margin-right:8px;border:1px solid #302d28;border-radius:4px;vertical-align:middle';
        w.style.background=it.swatch; const p=document.createElement('span'); p.style.whiteSpace='nowrap'; p.append(w,s); c.appendChild(p); }
      else c.appendChild(s);
    } else if (it.kind==='number'){
      const inp=document.createElement('input'); inp.type='number'; inp.value=it.value; inp.min=it.lo; inp.max=it.hi; inp.step=it.step||1;
      inp.style.cssText='width:96px;background:var(--panel);color:var(--fg);border:1px solid #302d28;border-radius:6px;padding:5px 8px;';
      inp.onchange=()=>api('/api/setting',{id:it.id,value:inp.value}); c.appendChild(inp);
    } else if (it.kind==='text'){
      const inp=document.createElement('input'); inp.type='text'; inp.value=it.value; inp.style.width='200px';
      inp.onchange=()=>api('/api/setting',{id:it.id,value:inp.value}); c.appendChild(inp);
    } else {
      const sp=document.createElement('span'); sp.className='muted'; sp.textContent=it.value; c.appendChild(sp);
    }
    return c;
}
async function loadFolders(){
  const d = await api('/api/folders', {});
  const box = document.getElementById('foldersList'); box.innerHTML='';
  let group = '';
  (d.locations||[]).forEach((l,i)=>{
    if (l.group!==group){ group=l.group; const h=document.createElement('div'); h.className='muted'; h.style.cssText='margin:14px 0 4px;font-weight:600;letter-spacing:.05em;color:var(--accent)'; h.textContent=group.toUpperCase(); box.appendChild(h); }
    const row=document.createElement('div'); row.style.cssText='display:flex;gap:10px;align-items:center;border-top:1px solid #26231f;padding:7px 2px';
    const t=document.createElement('div'); t.style.cssText='flex:1;min-width:0'+(l.exists?'':';opacity:.5');
    const a=document.createElement('div'); a.style.fontWeight='600'; a.textContent=l.label; t.appendChild(a);
    const b=document.createElement('div'); b.className='muted'; b.textContent=l.description; t.appendChild(b);
    if (l.path){ const c=document.createElement('div'); c.className='muted'; c.style.cssText='font-size:11px;opacity:.7;overflow:hidden;text-overflow:ellipsis;white-space:nowrap'; c.textContent=l.path; c.title=l.path; t.appendChild(c); }
    row.appendChild(t);
    const o=document.createElement('button'); o.textContent=l.exists?(l.is_file?'Show file':'Open folder'):'(not found)'; o.disabled=!l.exists;
    o.onclick=()=>api('/api/open_location',{index:i, path:l.path}); row.appendChild(o);
    const cp=document.createElement('button'); cp.textContent='Copy path'; cp.disabled=!l.path;
    cp.onclick=()=>{ navigator.clipboard.writeText(l.path).then(()=>{document.getElementById('status').textContent='Copied: '+l.path;},()=>{document.getElementById('status').textContent=l.path;}); };
    row.appendChild(cp); box.appendChild(row);
  });
}
function setFolder(){api('/api/root',{root:document.getElementById('rootInput').value});}
function toggleAutoFix(){api('/api/autofix',{});}
function toggleAll(){api('/api/toggle_all',{});}
let EDIT_PACK_NAME = null;
function openPackModal(editName){
  if (!STATE || STATE.mods.length < 2) { document.getElementById('status').textContent='Install at least 2 mods to create a Mod Pack.'; return; }
  EDIT_PACK_NAME = editName;
  document.getElementById('packModalTitle').textContent = editName ? ('Edit Mod Pack — ' + editName) : 'Create Custom Mod Pack';
  document.getElementById('packNameIn').value = editName || '';
  document.getElementById('packUngroupBtn').classList.toggle('hidden', !editName);
  const box = document.getElementById('packModChecks'); box.innerHTML = '';
  STATE.mods.forEach(m=>{
    const lbl=document.createElement('label'); lbl.style.display='block'; lbl.style.margin='4px 0';
    const cb=document.createElement('input'); cb.type='checkbox'; cb.value=m.name;
    cb.checked = !!(editName && m.pack_name && m.pack_name.toLowerCase() === editName.toLowerCase());
    lbl.appendChild(cb); lbl.appendChild(document.createTextNode(' ' + m.shown_name + (m.shown_name!==m.name?` (${m.name})`:'') + (m.pack_name && !cb.checked ? ` [in: ${m.pack_name}]`:'')));
    box.appendChild(lbl);
  });
  document.getElementById('packModal').classList.remove('hidden');
}
function closePackModal(){ document.getElementById('packModal').classList.add('hidden'); }
function savePackModal(){
  const name = document.getElementById('packNameIn').value.trim();
  const mods = [...document.querySelectorAll('#packModChecks input:checked')].map(x=>x.value);
  api('/api/pack/save', {old_name: EDIT_PACK_NAME, name, mods}).then(()=>closePackModal());
}
function ungroupPack(){
  if (!EDIT_PACK_NAME) return;
  api('/api/pack/ungroup', {name: EDIT_PACK_NAME}).then(()=>closePackModal());
}
async function launchGame(){
  const d=await api('/api/launch',{});
  // #292: Mod Forge still sees Nioh 3 running; offer to end exactly those PIDs, then launch again.
  if(d && d.game_pids && d.game_pids.length){
    const who=(d.game_pids.length===1?'PID ':'PIDs ')+d.game_pids.join(', ');
    if(!confirm('Mod Forge still sees Nioh 3 running ('+who+').\\n\\nEnd Nioh 3 and launch again? Unsaved progress in the game is lost.')) return;
    const e=await api('/api/end_game',{pids:d.game_pids});
    if(e && e.ok && !e.game_running) api('/api/launch',{});
  }
}
function showLaunchWith(lw){
  if(!lw) return;
  document.querySelectorAll('input[name=lwMethod]').forEach(r=>{r.checked=(r.value===lw.method);});
  document.getElementById('lwProgram').value=lw.program; document.getElementById('lwArgs').value=lw.args;
  document.getElementById('lwCwd').value=lw.cwd; showLaunchWithStatus(lw);
}
function showLaunchWithStatus(lw){
  document.getElementById('lwNote').textContent=lw.note; document.getElementById('lwHint').textContent=lw.hint||'';
  const st=document.getElementById('lwStatus'); st.textContent=lw.status; st.style.color=lw.ok?'':'#F5C26B';
}
function lwFields(){
  const m=document.querySelector('input[name=lwMethod]:checked');
  return {method:m?m.value:'steam',program:document.getElementById('lwProgram').value,
    args:document.getElementById('lwArgs').value,cwd:document.getElementById('lwCwd').value};
}
let lwTimer=null;
function previewLaunchWith(){
  clearTimeout(lwTimer);
  lwTimer=setTimeout(async()=>{
    const r=await fetch('/api/launch_with',{method:'POST',headers:{'Content-Type':'application/json','X-Forge-Token':TOKEN},
      body:JSON.stringify(Object.assign({preview:true},lwFields()))});
    const d=await r.json().catch(()=>({}));
    if(d.launch_with) showLaunchWithStatus(d.launch_with);
    else if(d.error){const st=document.getElementById('lwStatus'); st.textContent=d.error; st.style.color='#F5C26B';}
  },250);
}
async function openLaunchWith(){
  const d=await api('/api/launch_with',{}); showLaunchWith(d.launch_with);
  document.getElementById('launchWithPanel').classList.remove('hidden');
}
async function saveLaunchWith(){
  const d=await api('/api/launch_with',lwFields());
  showLaunchWith(d.launch_with);
  if(d.launch_with&&d.launch_with.ok) document.getElementById('launchWithPanel').classList.add('hidden');
}
async function uploadFiles(files){
  const items=[];
  for (const f of files){
    const buf=await f.arrayBuffer();
    let bin=''; const u8=new Uint8Array(buf); for(let i=0;i<u8.length;i++) bin+=String.fromCharCode(u8[i]);
    items.push({name:f.name, data_b64:btoa(bin)});
  }
  await api('/api/import_upload', {files: items});
}
const dz=document.getElementById('dropZone');
dz.ondragover=e=>{e.preventDefault();dz.classList.add('over');};
dz.ondragleave=()=>dz.classList.remove('over');
dz.ondrop=e=>{e.preventDefault();dz.classList.remove('over');uploadFiles(e.dataTransfer.files);};
api('/api/state').then(()=>{ if (STATE && STATE.report_tip) showReportTip(); });
// audit M14: the game writes the same inis; re-read them when the Forge tab gets focus back
window.addEventListener('focus', ()=>{ if (STATE) api('/api/state'); });
</script></body></html>
"""


def create_server(state: ForgeState, port: int = 0) -> tuple[ThreadingHTTPServer, str]:
    token = secrets.token_hex(16)

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            return

        def _send_json(self, code: int, payload: Dict[str, Any]) -> None:
            raw = json.dumps(payload).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

        def do_GET(self):
            path = urllib.parse.urlsplit(self.path).path
            if path in ("/", "/index.html"):
                html = HTML_PAGE.replace("__TOKEN__", json.dumps(token)).replace("__REPORT_TIP__", report_mod.tip_text("Report issue (at the bottom of this window)")).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(html)))
                self.end_headers()
                self.wfile.write(html)
                return
            if path == "/api/state":
                self._send_json(200, {"ok": True, "state": state.snapshot()})
                return
            if path == "/api/chart":
                qs = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
                cid = (qs.get("cat") or [""])[0]
                try:
                    cidx = int((qs.get("idx") or ["0"])[0])
                except ValueError:
                    cidx = -1
                with state.lock:
                    cat = next((c for c in (state.settings_store.categories if state.settings_store else []) if c.id == cid), None)
                    cpath = cat.chart_files[cidx][1] if (cat and 0 <= cidx < len(cat.chart_files)) else ""
                if not cpath or not os.path.isfile(cpath):
                    self._send_json(404, {"error": "Chart not found"})
                    return
                with open(cpath, "rb") as fh:
                    raw = fh.read()
                self.send_response(200)
                self.send_header("Content-Type", "image/png")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                return
            self._send_json(404, {"error": "Not found"})

        def do_POST(self):
            length = int(self.headers.get("Content-Length", "0") or 0)
            if self.headers.get("X-Forge-Token") != token:
                if 0 < length <= 65536:
                    try:
                        self.rfile.read(length)
                    except Exception:
                        pass
                self._send_json(403, {"error": "Invalid session token"})
                return
            if length > 64 * 1024 * 1024:
                self._send_json(413, {"error": "Payload too large"})
                return
            try:
                body = json.loads(self.rfile.read(length).decode("utf-8")) if length else {}
            except Exception:
                self._send_json(400, {"error": "Invalid JSON"})
                return
            path = urllib.parse.urlsplit(self.path).path
            try:
                msg = ""
                extra: Dict[str, Any] = {}
                if path == "/api/root":
                    state.select_root(str(body.get("root", "")), persist=True)
                    msg = f"Connected to {state.library.root}"
                elif path == "/api/fix_loaders":
                    with state.lock:
                        msg = state.fix_loaders() or "Only one ASI loader is active; nothing to fix."
                    if msg.startswith("Fixed"):
                        state.loader_notice = msg
                elif path == "/api/autofix":
                    state.auto_fix_loader = not state.auto_fix_loader
                    shrine_prefs.set_auto_fix_loader(state.settings_file, state.auto_fix_loader)
                    msg = "Auto-fix ASI / dinput8: " + ("On" if state.auto_fix_loader else "Off")
                elif path == "/api/toggle":
                    assert state.library is not None
                    name = str(body.get("name", ""))
                    mod = next((m for m in state.library.read() if m.name.lower() == name.lower()), None)
                    if not mod:
                        raise lib.ShrineError("Mod not found.")
                    question = "" if body.get("confirmed") else shrine_notes.turn_off_question([mod], mod.shown_name, state.library)
                    if question:
                        self._send_json(200, {"ok": True, "question": question})
                        return
                    state.library.last_dep_changes = []
                    now = state.library.toggle(mod)
                    deps = state.library.last_dep_changes or []
                    state.log("FEATURE_TOGGLE" if mod.is_feature else "MOD_TOGGLE", mod.name + " -> " + ("ON" if now else "OFF")
                              + ("; " + "; ".join(deps) if deps else ""))
                    msg = f"{mod.shown_name} turned {'On' if now else 'Off'}." + (" " + "; ".join(deps) + "." if deps else "")
                elif path == "/api/enable_at_start":
                    assert state.library is not None
                    name = str(body.get("name", ""))
                    mod = next((m for m in state.library.read() if m.name.lower() == name.lower()), None)
                    if not mod:
                        raise lib.ShrineError("Mod not found.")
                    msg = state.library.enable_at_start(mod)
                    state.log("ENABLE_AT_START", mod.name + "; " + msg)
                elif path == "/api/open_trials":
                    assert state.library is not None
                    mod = next((m for m in state.library.read() if lib.is_trials_mod(m)), None)
                    if not mod:
                        raise lib.ShrineError(lib.mod_catalog.TRIALS.shown + " is not installed.")
                    msg = lib.open_location(lib.ForgeLocation("", "The trials folder", "", state.library.trials_dir(mod)))
                elif path == "/api/delete":
                    assert state.library is not None
                    name = str(body.get("name", ""))
                    del_cfg = bool(body.get("delete_config", False))
                    mod = next((m for m in state.library.read() if m.name.lower() == name.lower()), None)
                    if not mod:
                        raise lib.ShrineError("Mod not found.")
                    lib.refuse_while_game_runs("deleting mod files")
                    removed = state.library.delete(mod, delete_config=del_cfg)
                    state.log("MOD_DELETE", mod.name + " removed=" + ",".join(removed))
                    msg = f"Deleted {mod.shown_name} ({', '.join(removed)})."
                elif path == "/api/rename":
                    assert state.library is not None
                    name, title = str(body.get("name", "")), str(body.get("title", ""))
                    if not any(m.name.lower() == name.lower() for m in state.library.read()):
                        raise lib.ShrineError("Mod not found.")
                    state.library.set_title(name, title)
                    state.log("MOD_RENAME", name + " -> " + title.strip())
                    msg = f"Named {title.strip()}." if title.strip() else "Name cleared."
                elif path == "/api/toggle_all":
                    assert state.library is not None
                    mods = state.library.bulk_mods()
                    any_on = any(m.enabled for m in mods)
                    changed = 0
                    for m in mods:  # explicit states: a stale list must not flip a Requires-cascaded mod back
                        if m.enabled == any_on and state.library.set_enabled(m, not any_on):
                            changed += 1
                    state.log("TOGGLE_ALL_MODS", ("ALL_OFF" if any_on else "ALL_ON") + " count=" + str(changed))
                    msg = f"{'Disabled' if any_on else 'Enabled'} {changed} mod(s)."
                elif path == "/api/toggle_pack":
                    assert state.library is not None
                    pid = str(body.get("pack_id", ""))
                    target = bool(body.get("enabled", True))
                    members = [m for m in state.library.read() if m.pack_id == pid]
                    question = "" if target or body.get("confirmed") or not members else shrine_notes.turn_off_question(
                        members, members[0].pack_name, state.library)
                    if question:
                        self._send_json(200, {"ok": True, "question": question})
                        return
                    line, msg = state.library.switch_pack(pid, target)
                    state.log("PACK_TOGGLE", line)
                elif path == "/api/pack/save":
                    assert state.library is not None
                    old_name = body.get("old_name")
                    new_name = str(body.get("name", ""))
                    mod_list = [str(x) for x in (body.get("mods") or [])]
                    state.library.save_custom_pack_exact(old_name, new_name, mod_list)
                    msg = f"Saved Mod Pack \"{new_name}\" ({len(mod_list)} mods)."
                elif path == "/api/pack/ungroup":
                    assert state.library is not None
                    pname = str(body.get("name", ""))
                    state.library.ungroup_custom_pack(pname)
                    msg = f"Ungrouped Mod Pack \"{pname}\" (all mods kept)."
                elif path == "/api/setting":
                    assert state.settings_store is not None
                    sid = str(body.get("id", ""))
                    val = str(body.get("value", ""))
                    item = next((it for c in state.settings_store.categories for it in c.items if it.id == sid), None)
                    if not item:
                        raise lib.ShrineError("Setting not found.")
                    if body.get("reset"):
                        res = state.settings_store.reset_item(item)
                    else:
                        res = state.settings_store.set_value(item, val)
                    state.log("SETTING_CHANGE", sid + "=" + item.value + " -> " + str(res.message))
                    msg = res.message
                elif path == "/api/settings/reset_section":
                    assert state.settings_store is not None
                    cat = next((c for c in state.settings_store.categories if c.id == body.get("id")), None)
                    if not cat:
                        raise lib.ShrineError("Settings page not found.")
                    msg = state.settings_store.reset_category(cat).message
                    state.log("SETTING_CHANGE", msg)
                elif path == "/api/keybinds/set":
                    # {"id", and one of: "vk" (+ ctrl/shift/alt; 0 = off), "gamepad", "reset"}
                    assert state.keybind_store is not None
                    store = state.keybind_store
                    entry = next((e for e in store.entries if e.id == body.get("id")), None)
                    if not entry:
                        raise lib.ShrineError("Keybind not found.")
                    if body.get("reset"):
                        msg = store.reset_entry(entry).message
                    elif body.get("gamepad") is not None:
                        msg = store.rebind_gamepad(entry, str(body["gamepad"])).message
                    else:
                        vk = body.get("vk")
                        if not isinstance(vk, int) or isinstance(vk, bool) or not 0 <= vk <= 0xFE:
                            raise lib.ShrineError("That key can't be used.")
                        msg = (store.rebind_keyboard(entry, vk, *(bool(body.get(k)) for k in ("ctrl", "shift", "alt"))) if vk
                               else store.disable_entry(entry)).message
                    state.log("KEYBIND_RESET" if body.get("reset") else "KEYBIND_CHANGE", msg)
                elif path == "/api/keybinds/reset_all":
                    assert state.keybind_store is not None
                    msg = state.keybind_store.reset_all(str(body.get("mod", ""))).message
                    state.log("KEYBIND_RESET", msg)
                elif path == "/api/keybinds/resolve":
                    assert state.keybind_store is not None
                    res = state.keybind_store.auto_resolve_conflicts()
                    msg = res.message
                elif path == "/api/import_upload":
                    import base64
                    assert state.library is not None
                    items = body.get("files") or []
                    with tempfile.TemporaryDirectory(prefix="modforge-up-") as td:
                        paths = []
                        for it in items:
                            fn = os.path.basename(str(it.get("name", "")))
                            if not fn:
                                continue
                            raw = base64.b64decode(str(it.get("data_b64", "")))
                            p = os.path.join(td, fn)
                            Path(p).write_bytes(raw)
                            paths.append(p)
                        state.log("DROP", str(len(paths)) + " item(s) (upload): " + ", ".join(
                            os.path.basename(p) + " (%d KB)" % (os.path.getsize(p) // 1024) for p in paths[:20]))
                        ok, errs = state.library.import_paths(paths, auto_fix_loader=state.auto_fix_loader)
                        for e in errs[:30]:
                            state.log("IMPORT_REJECT", e)
                        for n in (getattr(state.library, "soft_notes", None) or [])[:30]:
                            state.log("IMPORT_SKIP", n)
                        state.log("IMPORT_RESULT", "ok=" + str(len(ok)) + " errors=" + str(len(errs)) + (" imported=" + ",".join(ok[:10]) if ok else ""))
                        notes = getattr(state.library, "pack_notes", None) or []
                        msg = (state.library.with_trials(notes[0], 1) if (notes and not errs) else
                               state.library.with_trials(f"Imported {len(ok)} mod(s).", len(ok)) + (f" Skipped: {errs[0]}" if errs else "")) \
                            + lib.soft_note_suffix(state.library)
                elif path == "/api/folders":
                    with state.lock:
                        locs = lib.forge_locations(state.library.root if state.library else None, state.settings_file)
                    self._send_json(200, {"ok": True, "locations": [l.as_dict() for l in locs]})
                    return
                elif path == "/api/open_location":
                    # Only places from the resolved list can be opened (index + matching path), never a path sent in.
                    with state.lock:
                        locs = lib.forge_locations(state.library.root if state.library else None, state.settings_file)
                    try:
                        idx = int(body.get("index", -1))
                    except (TypeError, ValueError):
                        idx = -1
                    if not (0 <= idx < len(locs)) or locs[idx].path != body.get("path"):
                        raise lib.ShrineError("The folder list changed. Refresh it and try again.")
                    msg = lib.open_location(locs[idx])
                elif path == "/api/launch":
                    cfg = launch_mod.load(state.settings_file)
                    try:
                        msg = launch_mod.launch(cfg, steam_launch, is_running=settings_mod.is_game_running,
                                                game_pids=settings_mod.game_pids)
                    except launch_mod.GameRunningError as e:
                        # The page offers End Nioh 3 for exactly these PIDs (#292).
                        state.log("LAUNCH_FAILED", str(e))
                        self._send_json(409, {"error": str(e), "game_pids": e.pids, "state": state.snapshot()})
                        return
                    except Exception as e:  # noqa: BLE001
                        state.log("LAUNCH_FAILED", str(e))
                        raise
                    if state.library:
                        clashes = state.library.clashes()
                        if clashes:
                            msg = (msg or "Launching.") + " Clashing mods: " + "; ".join(m.clash_text for m in clashes)
                        state.last_launch = report_mod.begin_launch(
                            state.settings_file, state.library.root, {"steam": "Steam", "custom": "Custom command"}.get(cfg.method, cfg.method), False,
                            [m.name for m in state.library.read() if m.enabled])
                elif path == "/api/last_launch":
                    st = state.last_launch
                    if st and state.library:
                        report_mod.evaluate(state.library.root, st)
                    extra["details"] = report_mod.scrub(st.get("summary", "") + "\n\n" + "\n".join(st.get("details", []))) if st else ""
                    state.log("LAUNCH_DETAILS_OPEN", st.get("summary", "") if st else "none")
                elif path == "/api/report_tip_seen":
                    shrine_prefs.set_report_tip_shown(state.settings_file)
                elif path == "/api/report_open":
                    origin = "Report a problem window (" + str(body.get("button", "Report issue button"))[:60] + ")"
                    state.log("REPORT_OPEN", origin)
                    extra["categories"] = report_mod.CATEGORIES
                    extra["preview"] = report_mod.prepare(state.library.root if state.library else None, state.library, "", origin,
                                                          state.settings_file)["preview"]
                elif path == "/api/report":
                    origin = "Report a problem window (" + str(body.get("button", "Report issue button"))[:60] + ")"
                    res = report_mod.send(state.library.root if state.library else None, state.library, str(body.get("category", "")),
                                          str(body.get("text", "")), str(body.get("contact", "")), bool(body.get("share")), origin,
                                          str(body.get("preview", "")) or None, state.settings_file)
                    extra["report_ok"] = bool(res.get("ok"))
                    extra["report_status"] = res.get("status", "")
                    msg = res.get("status", "")
                elif path == "/api/end_game":
                    # Only PIDs the detector reports as Nioh3.exe right now are ever signalled.
                    asked = body.get("pids") or []
                    if not isinstance(asked, list):
                        asked = []
                    live = set(settings_mod.game_pids())
                    pids = [p for p in asked if isinstance(p, int) and not isinstance(p, bool) and p in live]
                    if not pids:
                        if live:
                            raise lib.ShrineError("Nioh 3 changed while you were deciding. Try again.")
                        msg = "Nioh 3 is not running."
                    else:
                        who = settings_mod.describe_pids(pids)
                        state.log("END_GAME", who)
                        left = settings_mod.end_game(pids)
                        if left or settings_mod.is_game_running():
                            raise lib.ShrineError(f"Nioh 3 ({settings_mod.describe_pids(left) or who}) did not end. "
                                                  "Close it from your system monitor, then try again.")
                        msg = f"Ended Nioh 3 ({who})."
                    extra["game_running"] = settings_mod.is_game_running()
                elif path == "/api/launch_with":
                    # {"preview": true, ...fields} only works out the status/hint lines; nothing is saved.
                    preview = bool(body.get("preview"))
                    if "method" in body:
                        cfg = launch_mod.from_fields(str(body.get("method", "")), str(body.get("program", "")),
                                                     str(body.get("args", "")), str(body.get("cwd", "")))
                        if not preview:
                            launch_mod.save(state.settings_file, cfg)
                    else:
                        cfg = launch_mod.load(state.settings_file)
                    extra["launch_with"] = launch_mod.to_fields(cfg)
                    msg = "Launch with: " + extra["launch_with"]["status"].replace("\n", " ") if "method" in body and not preview else ""
                else:
                    self._send_json(404, {"error": "Not found"})
                    return
                self._send_json(200, dict({"ok": True, "message": msg, "state": state.snapshot()}, **extra))
            except Exception as exc:
                state.log("ERROR", path + ": " + type(exc).__name__ + ": " + str(exc))
                self._send_json(400, {"error": str(exc), "state": state.snapshot()})

    srv = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    return srv, token


WINDOW_TITLE = "Nioh 3 Mod Forge"
FALLBACK_REASON_ENV = "NIOH3_FORGE_FALLBACK_REASON"
# Chromium-family browsers open --app=URL as a bare app window (no tabs or address bar).
APP_MODE_BROWSERS = ("chromium", "chromium-browser", "google-chrome", "google-chrome-stable",
                     "brave-browser", "brave", "microsoft-edge", "microsoft-edge-stable", "vivaldi")
APP_MODE_FLATPAKS = ("org.chromium.Chromium", "com.google.Chrome", "com.brave.Browser",
                     "com.microsoft.Edge", "com.vivaldi.Vivaldi")


def _pywebview_window(url: str) -> bool:
    import webview  # type: ignore  # pywebview, when the distro ships it
    webview.create_window(WINDOW_TITLE, url, width=1180, height=820)
    webview.start()
    return True


def _gtk_webkit_window(url: str) -> bool:
    import gi  # type: ignore  # PyGObject: preinstalled on most GNOME/KDE desktops
    gi.require_version("Gtk", "3.0")
    for ver in ("4.1", "4.0"):
        try:
            gi.require_version("WebKit2", ver)
            break
        except ValueError:
            continue
    else:
        return False
    from gi.repository import Gtk, WebKit2  # type: ignore
    ok = Gtk.init_check(sys.argv)
    if not (ok[0] if isinstance(ok, tuple) else ok):
        return False
    win = Gtk.Window(title=WINDOW_TITLE)
    win.set_default_size(1180, 820)
    view = WebKit2.WebView()
    view.load_uri(url)
    win.add(view)
    win.connect("destroy", Gtk.main_quit)
    win.show_all()
    Gtk.main()
    return True


NATIVE_WINDOW_BACKENDS: List[Any] = [_pywebview_window, _gtk_webkit_window]


def open_native_window(url: str) -> bool:
    """Show the UI in a native webview window and block until it closes. False if no backend could start."""
    for backend in NATIVE_WINDOW_BACKENDS:
        try:
            if backend(url):
                return True
        except Exception:
            continue
    return False


def app_mode_browser_cmd(url: str) -> Optional[List[str]]:
    """A Chromium-family browser in app mode (own window, no tabs), installed natively or as a Flatpak."""
    for exe in APP_MODE_BROWSERS:
        found = shutil.which(exe)
        if found:
            return [found, "--app=" + url, "--new-window"]
    if shutil.which("flatpak"):
        try:
            out = subprocess.run(["flatpak", "list", "--app", "--columns=application"], capture_output=True,
                                 text=True, timeout=10).stdout.split()
        except Exception:
            out = []
        for app_id in APP_MODE_FLATPAKS:
            if app_id in out:
                return ["flatpak", "run", app_id, "--app=" + url, "--new-window"]
    return None


def tell_user(message: str) -> None:
    """Non-blocking desktop notification when available; always echoed to the terminal."""
    print(message, file=sys.stderr, flush=True)
    if os.name == "nt" or not shutil.which("notify-send"):
        return
    try:
        subprocess.Popen(["notify-send", "-a", WINDOW_TITLE, WINDOW_TITLE, message],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    except OSError:
        pass


def show_ui(url: str) -> bool:
    """Native webview window first (blocks; True when it closed), else an app-mode / regular browser (False)."""
    if open_native_window(url):
        return True
    reason = os.environ.get(FALLBACK_REASON_ENV, "").strip()
    cmd = app_mode_browser_cmd(url)
    if cmd:
        try:
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            tell_user(f"Mod Forge opened in its own browser window ({reason or 'no native window toolkit found'}).")
            return False
        except OSError:
            pass
    try:
        webbrowser.open(url)
    except Exception:
        pass
    tell_user(f"Mod Forge opened in your web browser at {url} because no native window could start "
              f"({reason or 'no native window toolkit found'}). Closing the tab leaves it running until you log out.")
    return False


def main(argv=None) -> int:
    raw_argv = list(sys.argv[1:] if argv is None else argv)
    passthrough: List[str] = []
    if "--" in raw_argv:
        idx = raw_argv.index("--")
        passthrough = raw_argv[idx + 1:]
        raw_argv = raw_argv[:idx]
    ap = argparse.ArgumentParser(description="Nioh 3 Mod Forge (Linux / SteamOS Web UI)")
    ap.add_argument("--root", help="game folder containing Nioh3.exe")
    ap.add_argument("--settings", default=lib.settings_path())
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--no-browser", action="store_true", help="serve only; print the URL")
    ap.add_argument("--launch-game", action="store_true")
    ap.add_argument("--web", action="store_true", help=argparse.SUPPRESS)  # shrine.sh --web
    # Tk-only options (--tab, --search, dropped files) are ignored here instead of aborting the launch.
    a, _ignored = ap.parse_known_args(raw_argv)
    if a.launch_game:
        if passthrough:
            return subprocess.call(passthrough)
        try:
            print(launch_mod.launch(launch_mod.load(a.settings), steam_launch))
        except lib.ShrineError as exc:
            print("Nioh 3 was not started: " + str(exc), file=sys.stderr)
            return 1
        return 0
    if not a.no_browser:
        lib.ensure_linux_desktop_entry(__file__)
    state = ForgeState(a.settings, initial_root=a.root, discover=a.root is None)
    srv, _tok = create_server(state, port=a.port)
    url = f"http://127.0.0.1:{srv.server_address[1]}/"
    print(f"Nioh 3 Mod Forge running at {url}  (Ctrl+C to close)", flush=True)
    th = threading.Thread(target=srv.serve_forever, daemon=True)
    th.start()
    try:
        if not a.no_browser and show_ui(url):
            return 0  # native window closed: done
        while th.is_alive():
            th.join(3600)
    except KeyboardInterrupt:
        pass
    finally:
        srv.shutdown()
        srv.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Shrine - Nioh 3 mod launcher, Linux build (Tk).

Same behavior as the Windows WPF Shrine: drop an ASI, a folder of ASIs, or a zip
with one ASI; new mods stay off; the crest turns a mod on or off by renaming it
in place; a custom name shows above the real filename; a clash names both files
and the launch button becomes "Launch anyway".

Run:  python3 shrine_tk.py [--root GAME_DIR] [FILES...]
Drag and drop onto the window needs tkinterdnd2 (pip install --user tkinterdnd2).
Without it, drop files onto the Shrine desktop icon (shrine.desktop, %F) or use Browse.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import webbrowser
try:
    import tkinter as tk
    import tkinter.font as tkfont
    from tkinter import filedialog
    HAS_TK = True
    TK_IMPORT_ERROR = ""
except ImportError as _tk_err:  # system Python without tkinter: the native build (nioh3-mod-forge) bundles Tk
    TK_IMPORT_ERROR = str(_tk_err)
    tk = None  # type: ignore[assignment]
    tkfont = None  # type: ignore[assignment]
    filedialog = None  # type: ignore[assignment]
    HAS_TK = False
from typing import Callable, List, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shrine_lib as lib  # noqa: E402
import shrine_settings as settings_mod  # noqa: E402
import shrine_keybinds as keybinds_mod  # noqa: E402
import shrine_launch as launch_mod  # noqa: E402
import shrine_report as report_mod  # noqa: E402

try:  # optional native drag and drop
    from tkinterdnd2 import DND_FILES, TkinterDnD  # type: ignore
except Exception:  # pragma: no cover - depends on the machine
    DND_FILES = None
    TkinterDnD = None

# Palette: style meter. Cream text, gold bar, dark track, near-black page.
# Same colors as the Windows window (TASK #196522).
INK = "#0C0A09"
LACQUER = "#14110E"
PANEL = "#1C1814"
BAR = "#161212"
BAR_HI = "#2A241C"
GOLD = "#A89A6C"
GOLD_HOT = "#F2D25A"
GOLD_DIM = "#8C8678"
PAPER = "#ECE8DE"
ASH = "#C4BEB0"
DIM = "#6E6758"
EDGE = "#2A241C"
AMBER = "#D98A2B"
AMBER_BG = "#2B1E10"
AMBER_TEXT = "#F5C26B"

V3_RELEASES_URL = "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest"
V3_WEBSITE_URL = "https://nioh3-mod-feedback.vercel.app"
V3_TITLE = "Nioh 3 Engine Fix v3.0.0 — Major Update"
V3_SUBTITLE = "FRESH REINSTALL REQUIRED"
V3_BODY_1 = (
    "v3.0.0 is our biggest update yet: brand-new redesigned in-game Mod Menu, "
    "new mods, Modpacks & single-mod installs, and major performance & stability upgrades."
)
V3_BODY_2 = (
    "v3.0.0 is a complete rewrite, so v2.0.x cannot update itself to it. When v3.0.0 is out, "
    "download its installer below and run it. It clears out the old version by itself. Your other mods "
    "and your saves stay."
)


def open_v3_download_page() -> None:
    if os.name == "nt":
        try:
            os.startfile(V3_RELEASES_URL)  # type: ignore[attr-defined]
            return
        except OSError:
            pass
    elif shutil.which("xdg-open"):
        try:
            subprocess.Popen(["xdg-open", V3_RELEASES_URL], stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, start_new_session=True)
            return
        except OSError:
            pass
    try:
        webbrowser.open(V3_RELEASES_URL)
    except Exception:  # noqa: BLE001
        pass


def steam_launch() -> None:
    url = "steam://rungameid/" + lib.STEAM_APP_ID
    if os.name == "nt":
        os.startfile(url)  # type: ignore[attr-defined]
        return
    for cmd in (["steam", url], ["xdg-open", url], ["flatpak", "run", "com.valvesoftware.Steam", url]):
        if shutil.which(cmd[0]):
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            return
    raise lib.ShrineError("Steam was not found. Start Nioh 3 from Steam; the toggles are already on disk.")


def pick_font(root: tk.Misc, wanted: List[str], fallback: str) -> str:
    have = {f.lower(): f for f in tkfont.families(root)}
    for w in wanted:
        if w.lower() in have:
            return have[w.lower()]
    return fallback


CLICK_HOOK: Optional[Callable[[object], None]] = None   # ShrineApp logs every InkButton click (UI_CLICK)


def _item_name(obj) -> str:
    for attr in ("label", "title", "name", "key", "id"):
        v = getattr(obj, attr, None)
        if v:
            return str(v)
    return str(obj)[:80]


class InkButton(tk.Label if HAS_TK else object):
    """Flat lacquer button with a gold hairline; a real control (keyboard + mouse)."""

    def __init__(self, master, text, command, *, primary=False, danger=False, font=None, padx=16, pady=7):
        hot = danger or primary
        self._fg = INK if hot else PAPER
        self._bg = GOLD if hot else PANEL
        self._hover = GOLD_HOT if hot else BAR_HI
        self._edge = GOLD_HOT if hot else EDGE
        super().__init__(master, text=text, bg=self._bg, fg=self._fg, font=font, padx=padx, pady=pady,
                         cursor="hand2", highlightthickness=1, highlightbackground=self._edge,
                         highlightcolor=GOLD_HOT, takefocus=1)
        self.command = command
        self.enabled = True
        self.bind("<Button-1>", lambda e: self.invoke())
        self.bind("<Return>", lambda e: self.invoke())
        self.bind("<space>", lambda e: self.invoke())
        self.bind("<Enter>", lambda e: self.enabled and self.configure(bg=self._hover, highlightbackground=GOLD_HOT))
        self.bind("<Leave>", lambda e: self.configure(bg=self._bg, highlightbackground=self._edge))

    def set_style(self, text: str, danger: bool) -> None:
        self._fg = INK
        self._bg = GOLD
        self._hover = GOLD_HOT
        self._edge = GOLD_HOT
        self.configure(text=text, bg=self._bg, fg=self._fg if self.enabled else DIM, highlightbackground=self._edge)

    def set_enabled(self, on: bool) -> None:
        self.enabled = on
        self.configure(fg=self._fg if on else DIM, cursor="hand2" if on else "arrow")

    def invoke(self):
        if self.enabled and self.command:
            if CLICK_HOOK is not None:
                try:
                    CLICK_HOOK(self)
                except Exception:  # noqa: BLE001 (logging never blocks a click)
                    pass
            return self.command()


class GoldFrame(tk.Canvas if HAS_TK else object):
    """Panel with gold corner brackets (and optional dashed drop-well outline)."""

    def __init__(self, master, *, bg=PANEL, pad=14, corner=16, border=EDGE, dashed=False, **kw):
        super().__init__(master, bg=bg, highlightthickness=0, bd=0, **kw)
        self.pad, self.corner, self.border, self.dashed = pad, corner, border, dashed
        self.inner = tk.Frame(self, bg=bg)
        self._win = self.create_window(pad, pad, window=self.inner, anchor="nw")
        self.inner.bind("<Configure>", self._fit)
        self.bind("<Configure>", self._draw)

    def _fit(self, _e=None):
        self.configure(height=self.inner.winfo_reqheight() + 2 * self.pad)

    def _draw(self, _e=None):
        w, h = self.winfo_width(), self.winfo_height()
        self.itemconfigure(self._win, width=max(1, w - 2 * self.pad))
        self.delete("frame")
        if self.dashed:
            self.create_rectangle(4, 4, w - 5, h - 5, outline=self.border, width=2, dash=(8, 5), tags="frame")
        else:
            self.create_rectangle(3, 3, w - 4, h - 4, outline=self.border, tags="frame")
        c = self.corner
        for x, y, dx, dy in ((1, 1, 1, 1), (w - 2, 1, -1, 1), (1, h - 2, 1, -1), (w - 2, h - 2, -1, -1)):
            self.create_line(x, y + dy * c, x, y, x + dx * c, y, fill=GOLD, width=3, tags="frame")
        self.tag_lower("frame")


class ShrineApp:
    def __init__(self, root: tk.Tk, *, settings: str, initial_root: Optional[str] = None,
                 discover: bool = True, launcher: Optional[Callable[[], Optional[str]]] = None,
                 show_v3_modal: bool = False):
        self.root = root
        self.settings = settings
        self.launcher = launcher or self._configured_launch
        # Yes/no prompt before End Nioh 3 kills the PIDs the detector returned; tests swap it out (#292).
        self.confirm_end_game: Callable[[str], bool] = self._ask_end_game
        self.library: Optional[lib.Library] = None
        self.settings_store: Optional[settings_mod.SettingsStore] = None
        self.keybind_store: Optional[keybinds_mod.KeybindStore] = None
        self.show_details = False
        self.auto_fix_loader = True
        self.compat_report: lib.CompatReport = lib.CompatReport()
        self.dnd = False
        self.rows: List[dict] = []
        self.categories_shown: List[str] = []
        self.no_match_label: Optional[tk.Label] = None
        self.search_var = tk.StringVar(value="")
        self.active_tab = "mods"
        self.selected_category_id: Optional[str] = None
        self.show_experimental = False
        self.settings_search_var = tk.StringVar(value="")
        self.settings_rows: List[dict] = []
        self.show_disabled_keybinds = False
        self.keybinds_search_var = tk.StringVar(value="")
        self.keybind_rows: List[dict] = []
        self._live_poll_id: Optional[str] = None
        self.last_launch: Optional[dict] = report_mod.load_state(settings)
        self._launch_poll_id: Optional[str] = None
        global CLICK_HOOK
        CLICK_HOOK = self._log_click

        root.title("Nioh 3 Mod Forge")
        root.configure(bg=INK)
        root.geometry("1080x780")
        root.minsize(860, 640)
        self.serif = pick_font(root, ["Cambria", "Noto Serif", "Georgia", "DejaVu Serif", "Liberation Serif"], "Times")
        self.sans = pick_font(root, ["Noto Sans", "Cantarell", "Inter", "Segoe UI", "DejaVu Sans",
                                     "Liberation Sans"], "Helvetica")
        self.f_title = (self.serif, 32, "bold")
        self.f_head = (self.serif, 20)
        self.f_row = (self.serif, 16, "bold")
        self.f_body = (self.sans, 11)
        self.f_small = (self.sans, 9)
        self.f_tag = (self.sans, 9, "bold")
        self._build()
        self._enable_dnd()
        self.refresh()
        self._show_launch_line()
        if initial_root:
            self._run(lambda: self.select(initial_root, persist=False))
        elif discover:
            self._run(self._discover)
        if self.last_launch and (not report_mod.is_final(self.last_launch) or not self.last_launch.get("result_logged")):
            self._launch_poll()
        if show_v3_modal:
            root.after(200, self.show_v3_reinstall_dialog)

    # ---- layout ------------------------------------------------------------
    def _build(self):
        r = self.root
        rail = tk.Canvas(r, width=96, bg=LACQUER, highlightthickness=0)
        rail.pack(side="left", fill="y")
        rail.bind("<Configure>", lambda e: self._draw_rail(rail))
        tk.Frame(r, width=3, bg=GOLD).pack(side="left", fill="y")

        body = tk.Frame(r, bg=INK)
        body.pack(side="left", fill="both", expand=True, padx=(28, 28), pady=(18, 0))
        self.body = body

        head = tk.Frame(body, bg=INK)
        head.pack(fill="x")
        title_line = tk.Frame(head, bg=INK)
        title_line.pack(anchor="w")
        tk.Label(title_line, text="NIOH 3 ", bg=INK, fg=PAPER, font=self.f_title).pack(side="left")
        tk.Label(title_line, text="MOD FORGE", bg=INK, fg=GOLD_HOT, font=self.f_title).pack(side="left")
        tk.Label(head, text="Drop mods, tune settings, and resolve shortcut clashes cleanly. "
                            "Existing files are never silently overwritten.", bg=INK, fg=ASH, font=self.f_body).pack(anchor="w")

        self.v3_banner = tk.Frame(body, bg=AMBER_BG, highlightthickness=1, highlightbackground=AMBER)
        self.v3_banner.pack(fill="x", pady=(10, 0))
        v3_btns = tk.Frame(self.v3_banner, bg=AMBER_BG)
        v3_btns.pack(side="right", padx=10, pady=8)
        InkButton(v3_btns, "Details", self.show_v3_reinstall_dialog, font=self.f_small, padx=10, pady=4).pack(side="left", padx=(0, 6))
        InkButton(v3_btns, "Open Download Page", self._open_v3_page, primary=True, font=self.f_small, padx=12, pady=4).pack(side="left")
        v3_txt = tk.Frame(self.v3_banner, bg=AMBER_BG)
        v3_txt.pack(side="left", fill="x", expand=True, padx=(12, 6), pady=8)
        tk.Label(v3_txt, text=f"{V3_TITLE}  ·  {V3_SUBTITLE}", bg=AMBER_BG, fg=AMBER_TEXT,
                 font=(self.sans, 10, "bold"), anchor="w").pack(anchor="w")
        tk.Label(v3_txt, text="Our biggest update yet: new Mod Menu, new mods, Modpacks. v2.0.x cannot update "
                              "itself to it. When it is out, get it at github.com/AhmxdNYC/Nioh-3-Engine/releases/latest",
                 bg=AMBER_BG, fg=PAPER, font=self.f_small, anchor="w", justify="left", wraplength=620).pack(anchor="w", pady=(2, 0))

        folder = tk.Frame(body, bg=INK)
        folder.pack(fill="x", pady=(14, 0))
        InkButton(folder, "Choose folder", self.choose_folder, font=self.f_body).pack(side="right")
        InkButton(folder, "Folders & files", self.show_folders, font=self.f_body).pack(side="right", padx=(0, 8))
        tk.Label(folder, text="GAME FOLDER", bg=INK, fg=GOLD, font=self.f_tag).pack(anchor="w")
        self.folder_label = tk.Label(folder, text="Select your Nioh 3 installation", bg=INK, fg=PAPER,
                                     font=self.f_body, anchor="w")
        self.folder_label.pack(anchor="w", fill="x")

        tabbar = tk.Frame(body, bg=INK)
        tabbar.pack(fill="x", pady=(12, 0))
        self.tab_mods_btn = InkButton(tabbar, "Mods", lambda: self.switch_tab("mods"), font=self.f_body, padx=16, pady=5)
        self.tab_mods_btn.pack(side="left", padx=(0, 6))
        self.tab_settings_btn = InkButton(tabbar, "Settings", lambda: self.switch_tab("settings"), font=self.f_body, padx=16, pady=5)
        self.tab_settings_btn.pack(side="left", padx=(0, 6))
        self.tab_keybinds_btn = InkButton(tabbar, "Keybinds", lambda: self.switch_tab("keybinds"), font=self.f_body, padx=16, pady=5)
        self.tab_keybinds_btn.pack(side="left")
        self.live_badge = tk.Label(tabbar, text="Pre-launch · Edits save to INI", bg=BAR, fg=GOLD_DIM,
                                   font=self.f_small, padx=10, pady=4, highlightthickness=1, highlightbackground=EDGE)
        self.live_badge.pack(side="right")

        content = tk.Frame(body, bg=INK)
        content.pack(fill="both", expand=True)
        self.content = content

        self.mods_view = tk.Frame(content, bg=INK)
        self.mods_view.pack(fill="both", expand=True)

        self.zone = GoldFrame(self.mods_view, bg=PANEL, border=GOLD, dashed=True)
        self.zone.pack(fill="x", pady=(12, 0))
        zi = self.zone.inner
        self.browse_btn = InkButton(zi, "Browse…", self.browse, font=self.f_body)
        self.browse_btn.pack(side="right", padx=(0, 4))
        tk.Label(zi, text="Drop mods here (.asi, .zip, or mod folder)", bg=PANEL, fg=GOLD_HOT, font=self.f_head).pack(anchor="w")
        self.zone_hint = tk.Label(zi, text="", bg=PANEL, fg=ASH, font=self.f_small, anchor="w", justify="left")
        self.zone_hint.pack(anchor="w")

        self.compat_banners = tk.Frame(self.mods_view, bg=INK)
        self.compat_banners.pack(fill="x", pady=(6, 0))

        lhead = tk.Frame(self.mods_view, bg=INK)
        lhead.pack(fill="x", pady=(14, 4))
        tk.Label(lhead, text="Installed Mods", bg=INK, fg=PAPER, font=self.f_head).pack(side="left")
        self.autofix_btn = InkButton(lhead, "Auto-fix ASI / dinput8: On", self.toggle_auto_fix,
                                     font=self.f_small, padx=10, pady=4)
        self.autofix_btn.pack(side="right", padx=(8, 0))
        self.details_btn = tk.Label(lhead, text="details ▸", bg=INK, fg=GOLD_DIM, font=self.f_small, cursor="hand2")
        self.details_btn.pack(side="right", pady=(8, 0))
        self.details_btn.bind("<Button-1>", lambda e: self.toggle_details())

        sbar = tk.Frame(self.mods_view, bg=INK)
        sbar.pack(fill="x", pady=(0, 8))
        search_wrap = tk.Frame(sbar, bg=BAR, highlightthickness=1, highlightbackground=EDGE, highlightcolor=GOLD_HOT)
        search_wrap.pack(side="left")
        self.search_entry = tk.Entry(search_wrap, textvariable=self.search_var, bg=BAR, fg=PAPER,
                                     insertbackground=GOLD_HOT, font=self.f_body, relief="flat", bd=0, width=34)
        self.search_entry.pack(side="left", padx=8, pady=5)
        self.search_hint = tk.Label(search_wrap, text="Search mods or nicknames", bg=BAR, fg=GOLD_DIM,
                                    font=self.f_body, anchor="w", cursor="xterm")
        self.search_hint.place(in_=self.search_entry, x=0, y=0, relheight=1.0)
        self.search_hint.bind("<Button-1>", lambda e: self.search_entry.focus_set())
        self.search_entry.bind("<Escape>", self._on_search_escape)
        r.bind("<Escape>", self._on_root_escape)
        self.search_var.trace_add("write", lambda *_: self._on_search_changed())
        self.count_label = tk.Label(sbar, text="", bg=INK, fg=GOLD, font=self.f_tag)
        self.count_label.pack(side="right", pady=(4, 0))

        listwrap = tk.Frame(self.mods_view, bg=INK)
        listwrap.pack(fill="both", expand=True)
        self.canvas = tk.Canvas(listwrap, bg=INK, highlightthickness=0)
        self.canvas.pack(side="left", fill="both", expand=True)
        self.list = tk.Frame(self.canvas, bg=INK)
        self._list_win = self.canvas.create_window(0, 0, window=self.list, anchor="nw")
        self.list.bind("<Configure>", lambda e: self.canvas.configure(scrollregion=self.canvas.bbox("all")))
        self.canvas.bind("<Configure>", lambda e: self.canvas.itemconfigure(self._list_win, width=e.width))
        for seq in ("<MouseWheel>", "<Button-4>", "<Button-5>"):
            self.canvas.bind_all(seq, self._wheel)

        # ---- Tab 2: Settings ----
        self.settings_view = tk.Frame(content, bg=INK)
        stbar = tk.Frame(self.settings_view, bg=INK)
        stbar.pack(fill="x", pady=(12, 8))
        s_wrap = tk.Frame(stbar, bg=BAR, highlightthickness=1, highlightbackground=EDGE, highlightcolor=GOLD_HOT)
        s_wrap.pack(side="left")
        self.settings_search_entry = tk.Entry(s_wrap, textvariable=self.settings_search_var, bg=BAR, fg=PAPER,
                                              insertbackground=GOLD_HOT, font=self.f_body, relief="flat", bd=0, width=32)
        self.settings_search_entry.pack(side="left", padx=8, pady=5)
        self.settings_search_hint = tk.Label(s_wrap, text="Search settings, sections, or keys", bg=BAR, fg=GOLD_DIM,
                                             font=self.f_body, anchor="w", cursor="xterm")
        self.settings_search_hint.place(in_=self.settings_search_entry, x=0, y=0, relheight=1.0)
        self.settings_search_hint.bind("<Button-1>", lambda e: self.settings_search_entry.focus_set())
        self.settings_search_entry.bind("<Escape>", lambda e: (self.settings_search_var.set(""), "break")[1])
        self.settings_search_var.trace_add("write", lambda *_: self._on_settings_search_changed())
        self.reset_sec_btn = InkButton(stbar, "Reset section", self.reset_current_section, font=self.f_small, padx=10, pady=5)
        self.reset_sec_btn.pack(side="right")
        self.adv_btn = InkButton(stbar, "Advanced: Off", self.toggle_experimental, font=self.f_small, padx=10, pady=5)
        self.adv_btn.pack(side="right", padx=(0, 8))
        self.settings_count_label = tk.Label(stbar, text="", bg=INK, fg=GOLD, font=self.f_tag)
        self.settings_count_label.pack(side="right", padx=(0, 12))

        ssplit = tk.Frame(self.settings_view, bg=INK)
        ssplit.pack(fill="both", expand=True)
        cat_wrap = tk.Frame(ssplit, bg=LACQUER, width=220, highlightthickness=1, highlightbackground=EDGE)
        cat_wrap.pack(side="left", fill="y", padx=(0, 10))
        cat_wrap.pack_propagate(False)
        self.cat_canvas = tk.Canvas(cat_wrap, bg=LACQUER, highlightthickness=0)
        self.cat_canvas.pack(fill="both", expand=True)
        self.cat_list = tk.Frame(self.cat_canvas, bg=LACQUER)
        self._cat_win = self.cat_canvas.create_window(0, 0, window=self.cat_list, anchor="nw")
        self.cat_list.bind("<Configure>", lambda e: self.cat_canvas.configure(scrollregion=self.cat_canvas.bbox("all")))
        self.cat_canvas.bind("<Configure>", lambda e: self.cat_canvas.itemconfigure(self._cat_win, width=e.width))

        sright = tk.Frame(ssplit, bg=INK)
        sright.pack(side="left", fill="both", expand=True)
        shdr = tk.Frame(sright, bg=LACQUER, highlightthickness=1, highlightbackground=EDGE)
        shdr.pack(fill="x", pady=(0, 6))
        self.settings_cat_title = tk.Label(shdr, text="Settings", bg=LACQUER, fg=PAPER, font=(self.sans, 11, "bold"), padx=10, pady=6)
        self.settings_cat_title.pack(side="left")
        self.settings_ini_label = tk.Label(shdr, text="", bg=LACQUER, fg=GOLD_DIM, font=self.f_small, padx=10, pady=6)
        self.settings_ini_label.pack(side="right")

        self.settings_canvas = tk.Canvas(sright, bg=INK, highlightthickness=0)
        self.settings_canvas.pack(fill="both", expand=True)
        self.settings_list = tk.Frame(self.settings_canvas, bg=INK)
        self._settings_win = self.settings_canvas.create_window(0, 0, window=self.settings_list, anchor="nw")
        self.settings_list.bind("<Configure>", lambda e: self.settings_canvas.configure(scrollregion=self.settings_canvas.bbox("all")))
        self.settings_canvas.bind("<Configure>", lambda e: self.settings_canvas.itemconfigure(self._settings_win, width=e.width))

        # ---- Tab 3: Keybinds ----
        self.keybinds_view = tk.Frame(content, bg=INK)
        ktbar = tk.Frame(self.keybinds_view, bg=INK)
        ktbar.pack(fill="x", pady=(12, 8))
        k_wrap = tk.Frame(ktbar, bg=BAR, highlightthickness=1, highlightbackground=EDGE, highlightcolor=GOLD_HOT)
        k_wrap.pack(side="left")
        self.keybinds_search_entry = tk.Entry(k_wrap, textvariable=self.keybinds_search_var, bg=BAR, fg=PAPER,
                                              insertbackground=GOLD_HOT, font=self.f_body, relief="flat", bd=0, width=32)
        self.keybinds_search_entry.pack(side="left", padx=8, pady=5)
        self.keybinds_search_hint = tk.Label(k_wrap, text="Search keybinds, keys, or mods", bg=BAR, fg=GOLD_DIM,
                                             font=self.f_body, anchor="w", cursor="xterm")
        self.keybinds_search_hint.place(in_=self.keybinds_search_entry, x=0, y=0, relheight=1.0)
        self.keybinds_search_hint.bind("<Button-1>", lambda e: self.keybinds_search_entry.focus_set())
        self.keybinds_search_entry.bind("<Escape>", lambda e: (self.keybinds_search_var.set(""), "break")[1])
        self.keybinds_search_var.trace_add("write", lambda *_: self._on_keybinds_search_changed())

        self.auto_resolve_btn = InkButton(ktbar, "Auto-Resolve Conflicts", self.auto_resolve_keybinds,
                                          primary=True, font=self.f_small, padx=10, pady=5)
        self.auto_resolve_btn.pack(side="right")
        self.disabled_mods_btn = InkButton(ktbar, "Disabled mods: Off", self.toggle_disabled_keybinds,
                                           font=self.f_small, padx=10, pady=5)
        self.disabled_mods_btn.pack(side="right", padx=(0, 8))
        self.keybinds_count_label = tk.Label(ktbar, text="", bg=INK, fg=GOLD, font=self.f_tag)
        self.keybinds_count_label.pack(side="right", padx=(0, 12))

        self.conflict_banner = tk.Frame(self.keybinds_view, bg=AMBER_BG, highlightthickness=1, highlightbackground=AMBER)
        self.conflict_banner_label = tk.Label(self.conflict_banner, text="", bg=AMBER_BG, fg=AMBER_TEXT,
                                              font=self.f_small, anchor="w", justify="left", wraplength=640)
        self.conflict_banner_label.pack(side="left", fill="x", expand=True, padx=10, pady=7)
        self.conflict_banner_btn = InkButton(self.conflict_banner, "Auto-Resolve", self.auto_resolve_keybinds,
                                             primary=True, font=self.f_small, padx=10, pady=4)
        self.conflict_banner_btn.pack(side="right", padx=10, pady=6)

        klistwrap = tk.Frame(self.keybinds_view, bg=INK)
        klistwrap.pack(fill="both", expand=True)
        self.keybinds_list_wrap = klistwrap
        self.keybinds_canvas = tk.Canvas(klistwrap, bg=INK, highlightthickness=0)
        self.keybinds_canvas.pack(side="left", fill="both", expand=True)
        self.keybinds_list = tk.Frame(self.keybinds_canvas, bg=INK)
        self._keybinds_win = self.keybinds_canvas.create_window(0, 0, window=self.keybinds_list, anchor="nw")
        self.keybinds_list.bind("<Configure>", lambda e: self.keybinds_canvas.configure(scrollregion=self.keybinds_canvas.bbox("all")))
        self.keybinds_canvas.bind("<Configure>", lambda e: self.keybinds_canvas.itemconfigure(self._keybinds_win, width=e.width))

        foot_inner = tk.Frame(body, bg=LACQUER)
        foot_inner.pack(side="bottom", fill="x", before=content, pady=(8, 0))
        self._style_tabs()
        self.footer = foot_inner
        self.launch_btn = InkButton(foot_inner, "Launch Nioh 3", self.launch, primary=True,
                                    font=(self.serif, 14, "bold"), padx=22, pady=9)
        self.launch_btn.pack(side="right", padx=(8, 14), pady=12)
        self.launch_with_btn = InkButton(foot_inner, "Launch with…", self.open_launch_with,
                                         font=self.f_small, padx=12, pady=8)
        self.launch_with_btn.pack(side="right", padx=(6, 0), pady=12)
        self.toggle_all_btn = InkButton(foot_inner, "Disable all mods", self.toggle_all_mods,
                                        font=self.f_small, padx=12, pady=8)
        self.toggle_all_btn.pack(side="right", padx=(6, 0), pady=12)
        self.report_btn = InkButton(foot_inner, "Report issue", lambda: self.open_report("footer Report issue button"),
                                    font=self.f_small, padx=12, pady=8)
        self.report_btn.pack(side="right", padx=(6, 0), pady=12)
        self.clash_seal = tk.Label(foot_inner, text="", bg=BAR, fg=PAPER, font=self.f_tag, padx=10, pady=6,
                                   highlightthickness=1, highlightbackground=GOLD, wraplength=360, justify="left")
        self.status = tk.Label(foot_inner, text="Toggles apply the next time the game starts.", bg=LACQUER,
                               fg=ASH, font=self.f_body, anchor="w", justify="left", wraplength=480)
        self.status.pack(side="left", padx=(14, 0), fill="x", expand=True)
        self.launch_line = tk.Frame(body, bg=LACQUER)
        self.launch_text = tk.Label(self.launch_line, text="", bg=LACQUER, fg=ASH, font=self.f_small, anchor="w", justify="left", wraplength=760)
        self.launch_text.pack(side="left", padx=(14, 0))
        self.launch_link = tk.Label(self.launch_line, text="what loaded ▸", bg=LACQUER, fg=GOLD_DIM, font=self.f_small, cursor="hand2")
        self.launch_link.pack(side="left", padx=(10, 0))
        self.launch_link.bind("<Button-1>", lambda e: self._run(self.show_launch_details))

    def _draw_rail(self, c: tk.Canvas):
        c.delete("all")
        h = c.winfo_height()
        for y in (24, h - 24):
            c.create_line(20, y, 76, y, fill=GOLD)

    def _wheel(self, e):
        step = -1 if (getattr(e, "num", 0) == 4 or getattr(e, "delta", 0) > 0) else 1
        if self.active_tab == "settings":
            target = self.settings_canvas
        elif self.active_tab == "keybinds":
            target = self.keybinds_canvas
        else:
            target = self.canvas
        target.yview_scroll(step, "units")

    def _enable_dnd(self):
        hint = "ASI files, a folder of ASI files, or a zip with one ASI. New mods stay off."
        if DND_FILES is not None and hasattr(self.root, "drop_target_register"):
            try:
                self.root.drop_target_register(DND_FILES)
                self.root.dnd_bind("<<Drop>>", lambda e: self.on_drop(e.data))
                self.dnd = True
            except Exception:
                self.dnd = False
        if not self.dnd:
            hint += "\nDrop on the Nioh 3 Mod Forge icon or use Browse."
        self.zone_hint.configure(text=hint)

    # ---- actions -----------------------------------------------------------
    def _say(self, text: str):
        self.status.configure(text=text)

    def _run(self, fn):
        try:
            fn()
        except Exception as e:  # every refusal ends up in the status line
            self._log("ERROR", type(e).__name__ + ": " + str(e))
            self._say(str(e))

    def _discover(self):
        path = ""
        if os.path.isfile(self.settings):
            with open(self.settings, "r", encoding="utf-8") as f:
                path = f.read().strip()
        candidates = ([path] if path else []) + lib.default_game_dirs()
        for c in candidates:
            if c and os.path.isfile(os.path.join(c, lib.GAME_EXE)):
                self.select(c, persist=False)
                return

    def select(self, path: str, persist: bool):
        cand = lib.Library(path)
        cand.read()
        if persist:
            os.makedirs(os.path.dirname(self.settings), exist_ok=True)
            tmp = self.settings + ".tmp"
            with open(tmp, "w", encoding="utf-8") as f:
                f.write(cand.root)
            os.replace(tmp, self.settings)
        self.library = cand
        self.settings_store = settings_mod.SettingsStore(cand.root)
        self.keybind_store = keybinds_mod.KeybindStore(cand.root)
        if self.selected_category_id is None and self.settings_store.categories:
            self.selected_category_id = self.settings_store.categories[0].id
        self.refresh()
        self.refresh_settings()
        self._reload_keybinds_safe()
        self.update_live_badge()
        self._log("SELECT_FOLDER", "mods=" + str(len(cand.read())) + " persist=" + str(persist))
        self._say("Changes apply the next time the game starts.")

    def _style_tabs(self):
        tab = self.active_tab
        n_conf = len(self.keybind_store.conflicts) if self.keybind_store else 0
        for btn, active in ((self.tab_mods_btn, tab == "mods"), (self.tab_settings_btn, tab == "settings")):
            btn._bg = PANEL if active else LACQUER
            btn._fg = PAPER if active else GOLD_DIM
            btn._edge = GOLD_HOT if active else EDGE
            btn.configure(bg=btn._bg, fg=btn._fg, highlightbackground=btn._edge)
        kb_text = f"Keybinds ({n_conf})" if n_conf > 0 else "Keybinds"
        self.tab_keybinds_btn._fg = AMBER_TEXT if n_conf > 0 else (PAPER if tab == "keybinds" else GOLD_DIM)
        self.tab_keybinds_btn._edge = GOLD_HOT if tab == "keybinds" else (AMBER if n_conf > 0 else EDGE)
        self.tab_keybinds_btn._bg = PANEL if tab == "keybinds" else (AMBER_BG if n_conf > 0 else LACQUER)
        self.tab_keybinds_btn.configure(
            text=kb_text,
            bg=self.tab_keybinds_btn._bg,
            fg=self.tab_keybinds_btn._fg,
            highlightbackground=self.tab_keybinds_btn._edge,
        )

    def switch_tab(self, tab: str):
        t = (tab or "mods").lower()
        if t not in ("mods", "settings", "keybinds"):
            t = "mods"
        self.active_tab = t
        self.mods_view.pack_forget()
        self.settings_view.pack_forget()
        self.keybinds_view.pack_forget()
        if t == "settings":
            self.settings_view.pack(fill="both", expand=True)
            if self.settings_store is not None:
                self._run(lambda: (self.settings_store.reload(), self.refresh_settings()))
        elif t == "keybinds":
            self.keybinds_view.pack(fill="both", expand=True)
            self._reload_keybinds_safe(reload_settings=True)
        else:
            self.mods_view.pack(fill="both", expand=True)
        self._style_tabs()
        self.update_live_badge()

    def update_live_badge(self):
        running = settings_mod.is_game_running()
        self.live_badge.configure(
            text="● Nioh 3 running · Live apply ready" if running else "● Pre-launch · Edits save to INI",
            fg=GOLD_HOT if running else GOLD_DIM,
            highlightbackground=GOLD if running else EDGE,
        )

    def toggle_experimental(self):
        self.set_show_experimental(not self.show_experimental)

    def set_show_experimental(self, show: bool):
        self.show_experimental = bool(show)
        self.adv_btn.configure(text="Advanced: On" if self.show_experimental else "Advanced: Off",
                               highlightbackground=GOLD if self.show_experimental else EDGE)
        self._run(self.refresh_settings)

    def select_category(self, category_id: str):
        self.selected_category_id = category_id
        self._run(self.refresh_settings)

    def reset_current_section(self):
        if not self.settings_store:
            return
        cat = next((c for c in self.settings_store.categories if c.id == self.selected_category_id), None)
        if not cat:
            return

        def go():
            res = self.settings_store.reset_category(cat)
            self.refresh_settings()
            self._reload_keybinds_safe()
            self.update_live_badge()
            self._say(res.message)
        self._run(go)

    def _on_settings_search_changed(self):
        if self.settings_search_var.get():
            self.settings_search_hint.place_forget()
        else:
            self.settings_search_hint.place(in_=self.settings_search_entry, x=0, y=0, relheight=1.0)
        self._run(self.refresh_settings)

    def refresh_settings(self):
        for w in self.cat_list.winfo_children():
            w.destroy()
        for w in self.settings_list.winfo_children():
            w.destroy()
        self.settings_rows = []
        if not self.library or not self.settings_store:
            self.settings_cat_title.configure(text="Settings")
            self.settings_ini_label.configure(text="")
            self.settings_count_label.configure(text="0 settings")
            self.reset_sec_btn.set_enabled(False)
            tk.Label(self.settings_list, text="Choose a game folder to edit mod settings.",
                     bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
            return

        query = self.settings_search_var.get()
        searching = bool(query.strip())
        visible_cats = [
            c for c in self.settings_store.categories
            if searching or any(self.show_experimental or not it.experimental for it in c.items)
        ]
        if visible_cats and not any(c.id == self.selected_category_id for c in visible_cats):
            self.selected_category_id = visible_cats[0].id

        last_group = None
        for cat in visible_cats:
            if cat.group != last_group:
                last_group = cat.group
                tk.Label(self.cat_list, text=cat.group.upper(), bg=LACQUER, fg=GOLD,
                         font=self.f_tag, anchor="w").pack(fill="x", padx=8, pady=(8, 2))
            cnt = sum(1 for it in cat.items if (self.show_experimental or not it.experimental) and (not searching or it.matches(query)))
            active = (not searching) and cat.id == self.selected_category_id
            row = tk.Frame(self.cat_list, bg=BAR_HI if active else LACQUER, cursor="hand2")
            row.pack(fill="x", padx=4, pady=1)
            tk.Frame(row, width=3, bg=GOLD_HOT if active else LACQUER).pack(side="left", fill="y")
            lbl = tk.Label(row, text=cat.name, bg=BAR_HI if active else LACQUER,
                           fg=PAPER if active else ASH, font=self.f_small, anchor="w", padx=6, pady=4)
            lbl.pack(side="left", fill="x", expand=True)
            clbl = tk.Label(row, text=str(cnt), bg=BAR_HI if active else LACQUER,
                            fg=GOLD_HOT if active else GOLD_DIM, font=self.f_small, padx=6, pady=4)
            clbl.pack(side="right")
            for w in (row, lbl, clbl):
                w.bind("<Button-1>", lambda e, cid=cat.id: (self.settings_search_var.set("") if searching else None, self.select_category(cid)))

        total_vis = sum(1 for c in self.settings_store.categories for it in c.items if self.show_experimental or not it.experimental)
        if searching:
            hits = [
                (c, it) for c in self.settings_store.categories for it in c.items
                if (self.show_experimental or not it.experimental) and it.matches(query)
            ]
            self.settings_cat_title.configure(text=f'Search results for "{query.strip()}"')
            self.settings_ini_label.configure(text=f"{len(hits)} match" + ("" if len(hits) == 1 else "es"))
            self.settings_count_label.configure(text=f"{len(hits)} of {total_vis} settings")
            self.reset_sec_btn.set_enabled(False)
            if not hits:
                tk.Label(self.settings_list, text=f'No settings match "{query.strip()}". Try Advanced: On or press Esc.',
                         bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
                return
            last_c = None
            for cat, it in hits:
                if cat.id != last_c:
                    last_c = cat.id
                    tk.Label(self.settings_list, text=f"{cat.group} › {cat.name}  ({cat.ini_display})",
                             bg=INK, fg=GOLD, font=self.f_tag, anchor="w").pack(fill="x", pady=(8, 2))
                self._setting_row(it)
            return

        current = next((c for c in visible_cats if c.id == self.selected_category_id), None)
        if not current:
            self.settings_cat_title.configure(text="Settings")
            self.settings_ini_label.configure(text="")
            self.settings_count_label.configure(text="0 settings")
            self.reset_sec_btn.set_enabled(False)
            return
        items = [it for it in current.items if self.show_experimental or not it.experimental]
        self.settings_cat_title.configure(text=current.name)
        self.settings_ini_label.configure(text=current.ini_display)
        self.settings_count_label.configure(text=f"{len(items)} shown · {total_vis} total")
        self.reset_sec_btn.set_enabled(any(it.kind != "manual" for it in items))
        for it in items:
            self._setting_row(it)

    def _apply_setting(self, item: settings_mod.SettingItem, new_value: str):
        def go():
            res = self.settings_store.set_value(item, new_value)
            self._log("SETTING_CHANGE", _item_name(item) + "=" + str(new_value) + " -> " + str(getattr(res, "message", "")))
            self.refresh_settings()
            self._reload_keybinds_safe()
            self.update_live_badge()
            self._say(res.message)
        self._run(go)

    def _setting_row(self, item: settings_mod.SettingItem):
        bg = BAR
        lit = item.is_modified or (item.kind == "toggle" and item.value == "1")
        row = tk.Frame(self.settings_list, bg=bg, highlightthickness=1, highlightbackground=EDGE)
        row.pack(fill="x", pady=(0, 6))
        tk.Frame(row, width=4, bg=GOLD_HOT if lit else DIM).pack(side="left", fill="y")

        right = tk.Frame(row, bg=bg)
        right.pack(side="right", padx=10, pady=8)
        if item.kind == "toggle":
            on = item.value in ("1", "true", "True")
            btn = InkButton(right, "On" if on else "Off",
                            lambda it=item, cur=on: self._apply_setting(it, "0" if cur else "1"),
                            font=self.f_body, padx=16, pady=4)
            btn.configure(fg=GOLD_HOT if on else PAPER, highlightbackground=GOLD if on else EDGE)
            btn.pack()
        elif item.kind == "choice" and item.choices:
            labels = [lbl for _, lbl in item.choices]
            raw_by_lbl = {lbl: raw for raw, lbl in item.choices}
            cur_lbl = item.display_value()
            if cur_lbl not in raw_by_lbl:
                labels.append(cur_lbl)
                raw_by_lbl[cur_lbl] = item.value
            var = tk.StringVar(value=cur_lbl)
            menu = tk.OptionMenu(right, var, *labels,
                                 command=lambda chosen, it=item, mp=raw_by_lbl: self._apply_setting(it, mp[chosen]))
            menu.configure(bg=PANEL, fg=PAPER, activebackground=BAR_HI, activeforeground=GOLD_HOT,
                           highlightthickness=1, highlightbackground=EDGE, relief="flat", font=self.f_small, width=22)
            menu["menu"].configure(bg=BAR, fg=PAPER, activebackground=BAR_HI, activeforeground=GOLD_HOT, font=self.f_small)
            menu.pack()
        elif item.kind == "number":
            try:
                cur_num = float(item.value)
            except ValueError:
                cur_num = float(item.default or item.lo)
            step = item.step if item.step > 0 else 1.0
            val_lbl = tk.Label(right, text=settings_mod.format_number(item, cur_num), bg=bg, fg=GOLD_HOT,
                               font=self.f_tag, width=6, anchor="e")
            val_lbl.pack(side="left", padx=(0, 6))
            InkButton(right, "-", lambda it=item, v=cur_num - step: self._apply_setting(it, str(v)),
                      font=self.f_small, padx=7, pady=3).pack(side="left", padx=(0, 4))
            InkButton(right, "+", lambda it=item, v=cur_num + step: self._apply_setting(it, str(v)),
                      font=self.f_small, padx=7, pady=3).pack(side="left")
        else:
            tk.Label(right, text=item.display_value(), bg=bg, fg=GOLD_DIM, font=self.f_small).pack()

        cap = tk.Frame(row, bg=bg)
        cap.pack(side="left", fill="x", expand=True, padx=10, pady=8)
        top = tk.Frame(cap, bg=bg)
        top.pack(anchor="w", fill="x")
        tk.Label(top, text=item.label, bg=bg, fg=PAPER, font=(self.sans, 10, "bold")).pack(side="left")
        badge_txt = "LIVE" if item.live else "NEXT LAUNCH"
        tk.Label(top, text=badge_txt, bg=BAR_HI if item.live else PANEL, fg=GOLD_HOT if item.live else ASH,
                 font=self.f_tag, padx=5, pady=1).pack(side="left", padx=(8, 0))
        detail = f"[{item.section}] {item.key}" + (f" — {item.help}" if item.help else "")
        tk.Label(cap, text=detail, bg=bg, fg=ASH, font=self.f_small, anchor="w", justify="left", wraplength=480).pack(anchor="w", pady=(2, 0))
        self.settings_rows.append({"item": item, "frame": row})

    # ---- Tab 3: Keybinds ---------------------------------------------------
    def _reload_keybinds_safe(self, reload_settings: bool = False):
        """Fail-soft reload of keybinds so corrupt/missing INIs never break Mods or Settings."""
        try:
            if reload_settings and self.settings_store is not None:
                self.settings_store.reload()
            if self.keybind_store is not None and self.library is not None and self.settings_store is not None:
                self.keybind_store.reload(self.library, self.settings_store)
            self.refresh_keybinds()
        except Exception:
            try:
                self._style_tabs()
            except Exception:
                pass

    def toggle_disabled_keybinds(self):
        self.set_show_disabled_keybinds(not self.show_disabled_keybinds)

    def set_show_disabled_keybinds(self, show: bool):
        self.show_disabled_keybinds = bool(show)
        self.disabled_mods_btn._edge = GOLD if self.show_disabled_keybinds else EDGE
        self.disabled_mods_btn.configure(
            text="Disabled mods: On" if self.show_disabled_keybinds else "Disabled mods: Off",
            highlightbackground=self.disabled_mods_btn._edge,
        )
        self._run(self.refresh_keybinds)

    def _on_keybinds_search_changed(self):
        if self.keybinds_search_var.get():
            self.keybinds_search_hint.place_forget()
        else:
            self.keybinds_search_hint.place(in_=self.keybinds_search_entry, x=0, y=0, relheight=1.0)
        self._run(self.refresh_keybinds)

    def refresh_keybinds(self):
        for w in self.keybinds_list.winfo_children():
            w.destroy()
        self.keybind_rows = []
        self._style_tabs()

        if not self.library or not self.keybind_store:
            self.conflict_banner.pack_forget()
            self.auto_resolve_btn.set_enabled(False)
            self.keybinds_count_label.configure(text="0 keybinds")
            tk.Label(self.keybinds_list, text="Choose a game folder to inspect and rebind mod shortcuts.",
                     bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
            return

        conflicts = self.keybind_store.conflicts
        n_conf = len(conflicts)
        self.auto_resolve_btn.set_enabled(n_conf > 0)
        if n_conf > 0:
            parts = []
            for c in conflicts:
                mods_txt = ", ".join(dict.fromkeys(e.mod_display_name for e in c.entries))
                parts.append(f"{c.display_key} ({mods_txt})")
            plural = "" if n_conf == 1 else "s"
            self.conflict_banner_label.configure(
                text=f"⚠ {n_conf} active shortcut conflict{plural}: " + "  ·  ".join(parts)
            )
            self.conflict_banner.pack(fill="x", pady=(0, 8), before=self.keybinds_list_wrap)
        else:
            self.conflict_banner.pack_forget()

        query = self.keybinds_search_var.get()
        searching = bool(query.strip())
        all_entries = self.keybind_store.entries
        visible = [
            e for e in all_entries
            if (self.show_disabled_keybinds or e.is_mod_enabled) and (not searching or e.matches(query))
        ]
        active_total = sum(1 for e in all_entries if e.is_active)
        if searching:
            self.keybinds_count_label.configure(text=f"{len(visible)} of {len(all_entries)} keybinds")
        else:
            self.keybinds_count_label.configure(text=f"{len(visible)} shown · {active_total} active")

        if not all_entries:
            tk.Label(self.keybinds_list, text="No mod keybinds detected in this game folder yet.",
                     bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
            return
        if not visible:
            hint = (
                f'No keybinds match "{query.strip()}". Try Disabled mods: On or press Esc.'
                if searching
                else "No keybinds from enabled mods. Turn on Disabled mods to inspect resting mods."
            )
            tk.Label(self.keybinds_list, text=hint, bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
            return

        grouped: List[tuple] = []
        by_group = {}
        for e in visible:
            gkey = (e.mod_display_name, e.mod_key.lower())
            if gkey not in by_group:
                by_group[gkey] = [e.mod_display_name, e.is_mod_enabled, []]
                grouped.append(by_group[gkey])
            by_group[gkey][2].append(e)

        for mod_title, mod_on, items in grouped:
            has_conf = any(e.conflict_group > 0 for e in items)
            hdr = tk.Frame(self.keybinds_list, bg=AMBER_BG if has_conf else LACQUER,
                           highlightthickness=1, highlightbackground=AMBER if has_conf else EDGE)
            hdr.pack(fill="x", pady=(6, 4))
            tk.Label(hdr, text=mod_title, bg=hdr["bg"], fg=AMBER_TEXT if has_conf else PAPER,
                     font=(self.sans, 10, "bold"), padx=8, pady=4).pack(side="left")
            state_lbl = "ACTIVE" if mod_on else "MOD OFF"
            tk.Label(hdr, text=state_lbl, bg=hdr["bg"], fg=GOLD if mod_on else DIM,
                     font=self.f_tag, padx=6, pady=4).pack(side="left")
            tk.Label(hdr, text=str(len(items)), bg=hdr["bg"], fg=ASH,
                     font=self.f_small, padx=10, pady=4).pack(side="right")
            for entry in items:
                self._keybind_row(entry)

    def _keybind_row(self, entry: keybinds_mod.KeybindEntry):
        is_conf = entry.conflict_group > 0
        bg = AMBER_BG if is_conf else BAR
        border = AMBER if is_conf else (GOLD if entry.is_active and entry.is_modified else EDGE)
        accent = AMBER if is_conf else (GOLD_HOT if entry.is_active and entry.is_modified else (GOLD if entry.is_active else DIM))

        row = tk.Frame(self.keybinds_list, bg=bg, highlightthickness=1, highlightbackground=border)
        row.pack(fill="x", pady=(0, 6))
        tk.Frame(row, width=4, bg=accent).pack(side="left", fill="y")

        right = tk.Frame(row, bg=bg)
        right.pack(side="right", padx=10, pady=8)

        badge_fg = AMBER_TEXT if is_conf else (GOLD_HOT if entry.is_active else DIM)
        badge_edge = AMBER if is_conf else (GOLD if entry.is_active else EDGE)
        badge = tk.Label(right, text=entry.display_key, bg=PANEL, fg=badge_fg,
                         font=(self.sans, 10, "bold"), padx=10, pady=4,
                         highlightthickness=1, highlightbackground=badge_edge)
        badge.pack(side="left", padx=(0, 8))

        if entry.editable and entry.format == keybinds_mod.KeybindFormat.GAMEPAD:
            choices = list(keybinds_mod.KeyMap.GAMEPAD_CHOICES)
            cur = entry.raw_value.strip() if entry.raw_value and entry.raw_value.strip() else "None"
            if cur not in choices:
                choices.append(cur)
            var = tk.StringVar(value=cur)
            menu = tk.OptionMenu(right, var, *choices,
                                 command=lambda chosen, ent=entry: self.rebind_gamepad_entry(ent, chosen))
            menu.configure(bg=PANEL, fg=PAPER, activebackground=BAR_HI, activeforeground=GOLD_HOT,
                           highlightthickness=1, highlightbackground=EDGE, relief="flat", font=self.f_small, width=12)
            menu["menu"].configure(bg=BAR, fg=PAPER, activebackground=BAR_HI, activeforeground=GOLD_HOT, font=self.f_small)
            menu.pack(side="left", padx=(0, 6))
        elif entry.editable:
            InkButton(right, "Rebind", lambda ent=entry: self.open_rebind_dialog(ent),
                      font=self.f_small, padx=10, pady=4).pack(side="left", padx=(0, 6))
        else:
            tk.Label(right, text="Read-only", bg=bg, fg=DIM, font=self.f_small, padx=6).pack(side="left", padx=(0, 6))

        if entry.editable:
            rst = InkButton(right, "Reset", lambda ent=entry: self.reset_keybind_entry(ent),
                            font=self.f_small, padx=8, pady=4)
            rst.set_enabled(entry.is_modified)
            rst.pack(side="left")

        cap = tk.Frame(row, bg=bg)
        cap.pack(side="left", fill="x", expand=True, padx=10, pady=8)
        top = tk.Frame(cap, bg=bg)
        top.pack(anchor="w", fill="x")
        tk.Label(top, text=entry.label, bg=bg, fg=PAPER if entry.is_mod_enabled else ASH,
                 font=(self.sans, 10, "bold")).pack(side="left")
        if is_conf:
            tk.Label(top, text="CONFLICT", bg=AMBER, fg=INK, font=self.f_tag, padx=5, pady=1).pack(side="left", padx=(8, 0))
        elif not entry.is_mod_enabled:
            tk.Label(top, text="MOD OFF", bg=PANEL, fg=DIM, font=self.f_tag, padx=5, pady=1).pack(side="left", padx=(8, 0))
        elif not entry.is_feature_enabled:
            tk.Label(top, text="FEATURE OFF", bg=PANEL, fg=DIM, font=self.f_tag, padx=5, pady=1).pack(side="left", padx=(8, 0))
        elif entry.is_modified:
            tk.Label(top, text="CUSTOM", bg=BAR_HI, fg=GOLD_HOT, font=self.f_tag, padx=5, pady=1).pack(side="left", padx=(8, 0))

        detail = f"[{entry.section}] {entry.key} · {entry.ini_display}" + (f" — {entry.help}" if entry.help else "")
        tk.Label(cap, text=detail, bg=bg, fg=ASH, font=self.f_small, anchor="w", justify="left", wraplength=480).pack(anchor="w", pady=(2, 0))
        if is_conf and entry.conflicts_with:
            tk.Label(cap, text="Conflicts with: " + ", ".join(entry.conflicts_with),
                     bg=bg, fg=AMBER_TEXT, font=self.f_small, anchor="w", justify="left", wraplength=480).pack(anchor="w", pady=(2, 0))

        self.keybind_rows.append({"entry": entry, "frame": row, "badge": badge})

    def rebind_keyboard_entry(
        self, entry: keybinds_mod.KeybindEntry, vk: int, ctrl: bool = False, shift: bool = False, alt: bool = False
    ) -> bool:
        if not self.keybind_store:
            return False
        ok = {"v": False}

        def go():
            res = self.keybind_store.rebind_keyboard(entry, vk, ctrl, shift, alt)
            self._log("KEYBIND_CHANGE", _item_name(entry) + " -> vk " + str(vk) + (" ctrl" if ctrl else "") + (" shift" if shift else "") + (" alt" if alt else "")
                      + "; " + str(getattr(res, "message", "")))
            self.refresh_keybinds()
            self.update_live_badge()
            self._say(res.message)
            ok["v"] = True
        self._run(go)
        return ok["v"]

    def rebind_gamepad_entry(self, entry: keybinds_mod.KeybindEntry, raw_value: str):
        if not self.keybind_store:
            return

        def go():
            res = self.keybind_store.rebind_gamepad(entry, raw_value)
            self._log("KEYBIND_CHANGE", _item_name(entry) + " -> pad " + str(raw_value) + "; " + str(getattr(res, "message", "")))
            self.refresh_keybinds()
            self._say(res.message)
        self._run(go)

    def reset_keybind_entry(self, entry: keybinds_mod.KeybindEntry):
        if not self.keybind_store:
            return

        def go():
            res = self.keybind_store.reset_entry(entry)
            self._log("KEYBIND_RESET", _item_name(entry))
            self.refresh_keybinds()
            self.update_live_badge()
            self._say(res.message)
        self._run(go)

    def auto_resolve_keybinds(self):
        if not self.keybind_store:
            return

        def go():
            res = self.keybind_store.auto_resolve_conflicts()
            self._log("KEYBIND_AUTORESOLVE", str(getattr(res, "message", "")))
            self.refresh_keybinds()
            self.update_live_badge()
            self._say(res.message)
        self._run(go)

    def open_rebind_dialog(self, entry: keybinds_mod.KeybindEntry):
        if not self.keybind_store or not entry.editable:
            return
        top = tk.Toplevel(self.root, bg=PANEL, highlightthickness=1, highlightbackground=GOLD)
        top.title("Rebind shortcut")
        top.transient(self.root)
        tk.Label(top, text=entry.label, bg=PANEL, fg=PAPER, font=self.f_head).pack(anchor="w", padx=18, pady=(14, 2))
        tk.Label(top, text=f"{entry.mod_display_name} · [{entry.section}] {entry.key}  (current: {entry.display_key})",
                 bg=PANEL, fg=ASH, font=self.f_small).pack(anchor="w", padx=18)

        if entry.format == keybinds_mod.KeybindFormat.SKILL_MOD_YAML:
            prompt_txt = "Press F1–F12 (optionally with Ctrl, Shift, or Alt)…"
        elif entry.restrict_to_engine_keys and not entry.is_triple_tap:
            prompt_txt = "Press F1–F12, Insert, Home, End, Page Up, Page Down, Pause, or Scroll Lock…"
        elif entry.supports_modifiers:
            prompt_txt = "Press any key (Ctrl / Shift / Alt combinations supported)…"
        else:
            prompt_txt = "Press any key to bind…"

        capture_box = tk.Label(top, text=prompt_txt, bg=INK, fg=GOLD_HOT, font=(self.sans, 11, "bold"),
                               padx=16, pady=18, highlightthickness=1, highlightbackground=GOLD, width=48)
        capture_box.pack(fill="x", padx=18, pady=12)
        err_lbl = tk.Label(top, text="", bg=PANEL, fg=AMBER_TEXT, font=self.f_small, anchor="w")
        err_lbl.pack(fill="x", padx=18)

        allow_standalone_mod = (
            not entry.supports_modifiers
            and not entry.restrict_to_engine_keys
            and entry.format == keybinds_mod.KeybindFormat.KEY_NAME
        )

        def commit(vk: int, ctrl: bool = False, shift: bool = False, alt: bool = False):
            try:
                res = self.keybind_store.rebind_keyboard(entry, vk, ctrl, shift, alt)
                self.refresh_keybinds()
                self.update_live_badge()
                self._say(res.message)
                top.destroy()
            except Exception as exc:
                err_lbl.configure(text=str(exc))

        def on_key(e):
            if e.keysym == "Escape" and not entry.is_triple_tap:
                top.destroy()
                return "break"
            vk = keybinds_mod.KeyMap.tk_keysym_to_vk(e.keysym, allow_modifiers=allow_standalone_mod)
            if vk == 0:
                return "break"
            state = getattr(e, "state", 0) or 0
            ctrl = bool(state & 0x0004) if entry.supports_modifiers else False
            shift = bool(state & 0x0001) if entry.supports_modifiers else False
            alt = bool(state & 0x0008 or state & 0x20000) if entry.supports_modifiers else False
            commit(vk, ctrl, shift, alt)
            return "break"

        top.bind("<KeyPress>", on_key)
        if not entry.restrict_to_engine_keys and entry.format != keybinds_mod.KeybindFormat.SKILL_MOD_YAML:
            top.bind("<Button-8>", lambda _e: commit(0x05))
            top.bind("<Button-9>", lambda _e: commit(0x06))

        bar = tk.Frame(top, bg=PANEL)
        bar.pack(fill="x", padx=18, pady=(8, 14))
        InkButton(bar, "Unbind (Off)", lambda: commit(0), font=self.f_small, padx=10, pady=4).pack(side="left")
        if entry.mod_key.lower() == "plugins/yokaimorphrevival.dll":
            InkButton(bar, "LAlt", lambda: commit(0xA4), font=self.f_small, padx=8, pady=4).pack(side="left", padx=(6, 0))
            InkButton(bar, "M4", lambda: commit(0x05), font=self.f_small, padx=8, pady=4).pack(side="left", padx=(6, 0))
            InkButton(bar, "M5", lambda: commit(0x06), font=self.f_small, padx=8, pady=4).pack(side="left", padx=(6, 0))
        if entry.is_triple_tap:
            InkButton(bar, "Bind Esc", lambda: commit(0x1B), font=self.f_small, padx=8, pady=4).pack(side="left", padx=(6, 0))
        InkButton(bar, "Cancel", top.destroy, font=self.f_small, padx=10, pady=4).pack(side="right")
        top.focus_set()
        top.grab_set()
        self.root.wait_window(top)

    def choose_folder(self):
        d = filedialog.askdirectory(title="Choose the folder containing Nioh3.exe", mustexist=True)
        if d:
            self._run(lambda: self.select(d, persist=True))

    def browse(self):
        if not self.library:
            return
        files = filedialog.askopenfilenames(title="Offer mods",
                                            filetypes=[("Mods & Outfits", "*.asi *.ASI *.zip *.ZIP *.rar *.RAR *.7z *.7Z"), ("All files", "*")])
        if files:
            self.import_paths(list(files))

    def on_drop(self, data: str):
        self.import_paths(lib.parse_drop(data, self.root.tk.splitlist))

    def import_paths(self, paths: List[str]):
        if not self.library:
            self._say("Choose the game folder before importing mods.")
            return
        self._log("DROP", str(len(paths)) + " item(s): " + ", ".join(
            (os.path.basename(p.rstrip("/\\")) + ("/" if os.path.isdir(p) else " (%d KB)" % (os.path.getsize(p) // 1024) if os.path.isfile(p) else " (missing)"))
            for p in paths[:20]) + (", ..." if len(paths) > 20 else "") + "; auto-fix " + ("on" if self.auto_fix_loader else "off"))
        try:
            ok, errors = self.library.import_paths(paths, auto_fix_loader=self.auto_fix_loader)
        except Exception as e:  # noqa: BLE001
            self._log("IMPORT_REJECT", type(e).__name__ + ": " + str(e))
            raise
        for e in errors[:30]:
            self._log("IMPORT_REJECT", e)
        for n in (getattr(self.library, "soft_notes", None) or [])[:30]:
            self._log("IMPORT_SKIP", n)
        for n in (getattr(self.library, "pack_notes", None) or [])[:10]:
            self._log("IMPORT_NOTE", n)
        self._log("IMPORT_RESULT", "ok=" + str(len(ok)) + " errors=" + str(len(errors)) + " skipped/notes="
                  + str(len(getattr(self.library, "soft_notes", None) or [])) + (" imported=" + ",".join(ok[:10]) if ok else ""))
        self._run(self.refresh)
        self._reload_keybinds_safe()
        notes = getattr(self.library, "pack_notes", None) or []
        soft = lib.soft_note_suffix(self.library)
        if notes and not errors:
            self._say(notes[0] + soft)
            return
        n = len(ok)
        msg = f"{n} mod imported, off until you light its crest." if n == 1 else \
            f"{n} mods imported, off until you light their crests."
        if errors:
            msg += f" {len(errors)} skipped. {errors[0]}"
        self._say(msg + soft)

    def clear_search(self):
        if self.search_var.get():
            self.search_var.set("")

    def _on_search_escape(self, _e=None):
        self.clear_search()
        return "break"

    def _on_root_escape(self, _e=None):
        if self.active_tab == "settings" and self.settings_search_var.get():
            self.settings_search_var.set("")
            return "break"
        if self.active_tab == "keybinds" and self.keybinds_search_var.get():
            self.keybinds_search_var.set("")
            return "break"
        if self.search_var.get():
            self.clear_search()
            return "break"
        return None

    def _on_search_changed(self):
        if self.search_var.get():
            self.search_hint.place_forget()
        else:
            self.search_hint.place(in_=self.search_entry, x=0, y=0, relheight=1.0)
        self._run(self.refresh)

    def toggle(self, mod: lib.Mod):
        # report #304: turning off a mod others need asks first and names them (they go off with it)
        if mod.is_module and mod.enabled and self.library:
            try:
                deps = self.library.dependents_turned_off_by([mod])
            except Exception:
                deps = []
            if deps:
                from tkinter import messagebox
                names = ", ".join(d.shown_name for d in deps)
                if not messagebox.askyesno("Turn off " + mod.shown_name + "?",
                                           f"{names} {'needs' if len(deps) == 1 else 'need'} {mod.shown_name} to work.\n\n"
                                           f"Turning {mod.shown_name} off also turns off {names}.\n\nTurn {'it' if len(deps) == 1 else 'them'} off too?",
                                           icon="warning", default="no", parent=self.root):
                    return
        def go():
            self.library.last_dep_changes = []
            now = self.library.toggle(mod)
            dep_notes = self.library.last_dep_changes or []
            self._log("FEATURE_TOGGLE" if mod.is_feature else "MOD_TOGGLE", mod.name + " -> " + ("ON" if now else "OFF")
                      + ("; " + "; ".join(dep_notes) if dep_notes else ""))
            self.refresh()
            self._reload_keybinds_safe()
            label = mod.shown_name
            if mod.is_module:
                self._say(label + (" is lit. It loads the next time the game starts." if now else
                                   " rests. Disabled in Nioh3Engine.ini [Mods]."))
            else:
                self._say(label + (" is lit. It loads the next time the game starts." if now else
                                   " rests. The file stays in the folder under a parked name."))
            if dep_notes:
                self._say(label + (" is lit; " if now else " rests; ") + "; ".join(dep_notes) + ".")
        self._run(go)

    def delete_mod(self, mod: lib.Mod, confirmed: Optional[bool] = None, delete_config: bool = False):
        if not self.library:
            return
        if confirmed is None:
            cfg = self.library.companion_config_path(mod)
            top = tk.Toplevel(self.root, bg=PANEL, highlightthickness=1, highlightbackground=AMBER)
            top.title("Delete Mod — Nioh 3 Mod Forge")
            top.transient(self.root)
            tk.Label(top, text="DELETE MOD", bg=PANEL, fg="#E27D6A", font=self.f_tag).pack(anchor="w", padx=18, pady=(14, 2))
            tk.Label(top, text=f'Permanently remove "{mod.shown_name}" ({mod.name})?', bg=PANEL, fg=PAPER,
                     font=self.f_body, wraplength=380, justify="left").pack(anchor="w", padx=18, pady=(2, 8))
            del_cfg_var = tk.BooleanVar(value=False)
            if cfg:
                tk.Checkbutton(top, text=f"Also delete companion config ({os.path.basename(cfg)})",
                               variable=del_cfg_var, bg=PANEL, fg=ASH, selectcolor=INK,
                               activebackground=PANEL, activeforeground=PAPER, font=self.f_small).pack(anchor="w", padx=18, pady=(0, 10))
            res = {"ok": False}

            def do_ok():
                res["ok"] = True
                top.destroy()

            bar = tk.Frame(top, bg=PANEL)
            bar.pack(fill="x", padx=18, pady=(4, 14))
            InkButton(bar, "Delete Mod", do_ok, danger=True, font=self.f_body).pack(side="right")
            InkButton(bar, "Cancel", top.destroy, font=self.f_body).pack(side="right", padx=8)
            top.bind("<Escape>", lambda e: top.destroy())
            top.grab_set()
            self.root.wait_window(top)
            if not res["ok"]:
                return
            delete_config = bool(del_cfg_var.get())
        elif not confirmed:
            return

        def go():
            removed = self.library.delete(mod, delete_config=delete_config)
            self._log("MOD_DELETE", mod.name + " removed=" + ",".join(removed))
            self.refresh()
            self._reload_keybinds_safe(reload_settings=True)
            self._say(f"Deleted {mod.shown_name} ({', '.join(removed)}).")
        self._run(go)

    def rename(self, mod: lib.Mod, title: Optional[str] = None):
        if title is None:
            title = self._ask_title(mod)
            if title is None:
                return

        def go():
            self.library.set_title(mod.name, title)
            self._log("MOD_RENAME", mod.name + " -> " + title.strip())
            self.refresh()
            self._say(("Named " + title.strip() + ". ") if title.strip() else "Name cleared. ")
        self._run(go)

    def show_folders(self):
        """Folders & files window: one row per place the mods and Mod Forge use (lib.forge_locations)."""
        top = tk.Toplevel(self.root, bg=PANEL, highlightthickness=1, highlightbackground=GOLD)
        top.title("Folders & files")
        top.transient(self.root)
        top.geometry("820x600")
        tk.Label(top, text="Folders & files", bg=PANEL, fg=PAPER, font=self.f_head).pack(anchor="w", padx=18, pady=(14, 2))
        tk.Label(top, text="Opens each place in your file manager (files open their folder). Missing places are greyed out.",
                 bg=PANEL, fg=ASH, font=self.f_small).pack(anchor="w", padx=18)
        holder = tk.Frame(top, bg=PANEL)
        holder.pack(fill="both", expand=True, padx=18, pady=10)
        canvas = tk.Canvas(holder, bg=PANEL, highlightthickness=0)
        bar = tk.Scrollbar(holder, orient="vertical", command=canvas.yview)
        inner = tk.Frame(canvas, bg=PANEL)
        win = canvas.create_window(0, 0, window=inner, anchor="nw")
        inner.bind("<Configure>", lambda e: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.bind("<Configure>", lambda e: canvas.itemconfigure(win, width=e.width))
        canvas.configure(yscrollcommand=bar.set)
        bar.pack(side="right", fill="y")
        canvas.pack(side="left", fill="both", expand=True)
        for seq, delta in (("<Button-4>", -3), ("<Button-5>", 3)):
            top.bind(seq, lambda e, d=delta: canvas.yview_scroll(d, "units"))
        top.bind("<MouseWheel>", lambda e: canvas.yview_scroll(-1 if e.delta > 0 else 1, "units"))
        locs = lib.forge_locations(self.library.root if self.library else None, self.settings)
        self.folder_locations = locs

        def opener(loc):
            def go():
                try:
                    self._say(lib.open_location(loc))
                except Exception as e:
                    self._say(str(e))
            return go

        def copier(loc):
            def go():
                top.clipboard_clear()
                top.clipboard_append(loc.path)
                self._say("Copied: " + loc.path)
            return go

        for group in lib.LOCATION_GROUPS:
            rows = [l for l in locs if l.group == group]
            if not rows:
                continue
            tk.Label(inner, text=group.upper(), bg=PANEL, fg=GOLD, font=self.f_tag).pack(anchor="w", pady=(10, 2))
            for loc in rows:
                row = tk.Frame(inner, bg=PANEL, highlightthickness=1, highlightbackground=EDGE)
                row.pack(fill="x", pady=2)
                btns = tk.Frame(row, bg=PANEL)
                btns.pack(side="right", padx=8, pady=6)
                ob = InkButton(btns, ("Show file" if loc.is_file else "Open folder") if loc.exists else "(not found)",
                               opener(loc), font=self.f_small, padx=10, pady=3)
                ob.set_enabled(loc.exists)
                ob.pack(side="left")
                cb = InkButton(btns, "Copy path", copier(loc), font=self.f_small, padx=10, pady=3)
                cb.set_enabled(bool(loc.path))
                cb.pack(side="left", padx=(6, 0))
                text = tk.Frame(row, bg=PANEL)
                text.pack(side="left", fill="x", expand=True, padx=8, pady=4)
                tk.Label(text, text=loc.label, bg=PANEL, fg=PAPER if loc.exists else DIM, font=self.f_body,
                         anchor="w").pack(anchor="w")
                tk.Label(text, text=loc.description, bg=PANEL, fg=ASH if loc.exists else DIM, font=self.f_small,
                         anchor="w", justify="left", wraplength=520).pack(anchor="w")
                if loc.path:
                    tk.Label(text, text=loc.path, bg=PANEL, fg=DIM, font=self.f_small, anchor="w").pack(anchor="w")
        foot = tk.Frame(top, bg=PANEL)
        foot.pack(fill="x", padx=18, pady=(0, 14))
        InkButton(foot, "Close", top.destroy, font=self.f_body).pack(side="right")
        top.bind("<Escape>", lambda e: top.destroy())
        return top

    def _ask_title(self, mod: lib.Mod) -> Optional[str]:
        top = tk.Toplevel(self.root, bg=PANEL, highlightthickness=1, highlightbackground=GOLD)
        top.title("Name this mod")
        top.transient(self.root)
        tk.Label(top, text="Name this mod", bg=PANEL, fg=PAPER, font=self.f_head).pack(anchor="w", padx=18, pady=(14, 2))
        tk.Label(top, text=mod.name + "  (the file keeps its name; leave blank to show it)", bg=PANEL, fg=ASH,
                 font=self.f_small).pack(anchor="w", padx=18)
        var = tk.StringVar(value=mod.title)
        ent = tk.Entry(top, textvariable=var, bg=INK, fg=PAPER, insertbackground=GOLD_HOT, font=self.f_body,
                       relief="flat", highlightthickness=1, highlightbackground=EDGE, highlightcolor=GOLD_HOT, width=40)
        ent.pack(fill="x", padx=18, pady=10)
        result = {"v": None}

        def ok(_e=None):
            result["v"] = var.get()
            top.destroy()
        bar = tk.Frame(top, bg=PANEL)
        bar.pack(fill="x", padx=18, pady=(0, 14))
        InkButton(bar, "Save", ok, primary=True, font=self.f_body).pack(side="right")
        InkButton(bar, "Cancel", top.destroy, font=self.f_body).pack(side="right", padx=8)
        ent.bind("<Return>", ok)
        ent.bind("<Escape>", lambda e: top.destroy())
        ent.focus_set()
        top.grab_set()
        self.root.wait_window(top)
        return result["v"]

    def toggle_auto_fix(self):
        self.auto_fix_loader = not self.auto_fix_loader
        self.autofix_btn.configure(
            text="Auto-fix ASI / dinput8: On" if self.auto_fix_loader else "Auto-fix ASI / dinput8: Off",
            fg=GOLD_HOT if self.auto_fix_loader else ASH,
            highlightbackground=GOLD if self.auto_fix_loader else EDGE,
        )
        self._say("Auto-fix ASI / dinput8 is " + ("On." if self.auto_fix_loader else "Off."))

    def disable_outdated_mods(self) -> int:
        if not self.library:
            return 0
        mods = self.library.read()
        compat = lib.inspect_mod_compat(self.library.root, mods)
        disabled = 0
        for bad in compat.enabled_outdated:
            target = next((m for m in mods if m.name.lower() == bad.mod_name.lower() and m.enabled and not m.conflict), None)
            if target is not None:
                self.library.toggle(target)
                disabled += 1
        if disabled > 0:
            self.refresh()
            self._reload_keybinds_safe()
            self._say(f"Disabled {disabled} outdated mod(s) for DLC2 safety.")
        return disabled

    def remove_duplicate_loaders(self) -> int:
        if not self.library:
            return 0
        parked, kept = lib.fix_duplicate_loaders(self.library.root)
        if parked:
            self.refresh()
            self._say(f"Safely parked extra ASI loader ({', '.join(parked)} -> *.shrine-off); kept {kept} active.")
        return len(parked)

    def toggle_all_mods(self):
        if not self.library:
            return
        def go():
            mods = [m for m in self.library.read() if not m.conflict]
            if not mods:
                self._say("No mods to toggle.")
                return
            any_on = any(m.enabled for m in mods)
            changed = 0
            for m in mods:  # explicit states: a stale list must not flip a Requires-cascaded mod back
                if m.enabled == any_on and self.library.set_enabled(m, not any_on):
                    changed += 1
            self.refresh()
            self._reload_keybinds_safe()
            self._log("TOGGLE_ALL_MODS", ("ALL_OFF" if any_on else "ALL_ON") + " count=" + str(changed))
            self._say(f"Disabled {changed} mod(s)." if any_on else f"Enabled {changed} mod(s).")
        self._run(go)

    def toggle_details(self):
        self.show_details = not self.show_details
        self.details_btn.configure(text="details ▾" if self.show_details else "details ▸")
        self.refresh()

    def launch(self):
        def go():
            clashes = self.library.clashes() if self.library else []
            try:
                try:
                    said = self.launcher()
                except launch_mod.GameRunningError as e:
                    if not e.pids or not self.offer_end_game(e.pids, "launching it again"):
                        raise
                    said = self.launcher()
            except Exception as e:  # noqa: BLE001
                self._log("LAUNCH_FAILED", str(e))
                raise
            self._begin_launch_watch()
            if clashes:
                self._say("Launching anyway. Clashing mods: " + "; ".join(m.clash_text for m in clashes))
            else:
                self._say((said or "Launch requested through Steam.") + " The crests that are lit now are what this start loads.")
        self._run(go)

    # ---- activity log, last launch, report ----------------------------------
    def _log(self, action: str, detail: str) -> None:
        report_mod.log(self.library.root if self.library else None, action, detail)

    def _log_click(self, btn) -> None:
        try:
            win = btn.winfo_toplevel()
            where = "main" if win is self.root else (win.title() or "dialog")
            label = str(btn.cget("text"))
        except Exception:  # noqa: BLE001
            where, label = "?", "?"
        self._log("UI_CLICK", where + ": " + label)

    def _begin_launch_watch(self) -> None:
        if not self.library:
            return
        cfg = launch_mod.load(self.settings)
        method = str(getattr(cfg, "method", "") or (cfg.get("method", "") if isinstance(cfg, dict) else "") or "steam")
        method = {"steam": "Steam", "custom": "Custom command"}.get(method.lower(), method)
        enabled = [m.name for m in self.library.read() if m.enabled]
        self.last_launch = report_mod.begin_launch(self.settings, self.library.root, method, False, enabled)
        self._show_launch_line()
        self._launch_poll()

    def _launch_poll(self) -> None:
        if self._launch_poll_id:
            try:
                self.root.after_cancel(self._launch_poll_id)
            except Exception:  # noqa: BLE001
                pass
            self._launch_poll_id = None
        if not self.last_launch or not self.library:
            return
        keep = True
        try:
            keep = report_mod.tick(self.settings, self.library.root, self.last_launch)
        except Exception:  # noqa: BLE001
            pass
        self._show_launch_line()
        if keep:
            self._launch_poll_id = self.root.after(3000, self._launch_poll)

    def _show_launch_line(self) -> None:
        st = self.last_launch
        if not st or not st.get("summary"):
            self.launch_line.pack_forget()
            return
        bad = bool(st.get("failed") or st.get("crashes")) or st.get("status") in ("no-loader-log", "incomplete")
        self.launch_text.configure(text=st["summary"], fg=AMBER if bad else ASH)
        if not self.launch_line.winfo_ismapped():
            self.launch_line.pack(side="bottom", fill="x", after=self.footer)

    def launch_details_text(self) -> str:
        st = self.last_launch
        if not st:
            return "No launch from Mod Forge recorded yet."
        if self.library:
            report_mod.evaluate(self.library.root, st)
        return report_mod.scrub(st.get("summary", "") + "\n\n" + "\n".join(st.get("details", [])))

    def show_launch_details(self) -> None:
        text = self.launch_details_text()
        self._log("LAUNCH_DETAILS_OPEN", (self.last_launch or {}).get("summary", ""))
        top = tk.Toplevel(self.root, bg=PANEL)
        top.title("Last launch - what loaded")
        top.transient(self.root)
        box = tk.Text(top, bg=INK, fg=PAPER, font=("DejaVu Sans Mono", 10), wrap="none", width=110, height=30, highlightthickness=0)
        box.insert("1.0", text)
        box.configure(state="disabled")
        box.pack(fill="both", expand=True, padx=12, pady=(12, 6))
        bar = tk.Frame(top, bg=PANEL)
        bar.pack(fill="x", padx=12, pady=(0, 12))

        def copy():
            self.root.clipboard_clear()
            self.root.clipboard_append(text)
        InkButton(bar, "Close", top.destroy, font=self.f_body).pack(side="right")
        InkButton(bar, "Copy", copy, font=self.f_body).pack(side="right", padx=8)
        top.bind("<Escape>", lambda e: top.destroy())

    def open_report(self, button: str = "Report issue button") -> None:
        """Report window (same flow as Windows ToolsView.ReportIssueOrCrash): text, category, contact, consent, preview, Send."""
        import threading
        root_dir = self.library.root if self.library else None
        origin = "Report a problem window (" + button + ")"
        self._log("REPORT_OPEN", origin)
        top = tk.Toplevel(self.root, bg=PANEL)
        top.title("Report a problem")
        top.transient(self.root)
        tk.Label(top, text="Report a problem", bg=PANEL, fg=PAPER, font=self.f_head).pack(anchor="w", padx=18, pady=(14, 2))
        tk.Label(top, text="Goes straight to the mod team, the same way as the Report box in the game's mod menu.", bg=PANEL, fg=ASH,
                 font=self.f_small).pack(anchor="w", padx=18)
        cat = tk.StringVar(value=report_mod.CATEGORIES[0])
        tk.OptionMenu(top, cat, *report_mod.CATEGORIES).pack(anchor="w", padx=18, pady=(10, 4))
        tk.Label(top, text="What went wrong? (what you did, what you expected, what happened)", bg=PANEL, fg=ASH, font=self.f_small).pack(anchor="w", padx=18)
        box = tk.Text(top, width=70, height=8, bg=INK, fg=PAPER, insertbackground=GOLD, wrap="word", font=self.f_body)
        box.pack(fill="x", padx=18, pady=(2, 8))
        tk.Label(top, text="Contact (optional: Discord or Nexus name)", bg=PANEL, fg=ASH, font=self.f_small).pack(anchor="w", padx=18)
        contact = tk.Entry(top, bg=INK, fg=PAPER, insertbackground=GOLD, font=self.f_body)
        contact.pack(fill="x", padx=18, pady=(2, 8))
        share = tk.BooleanVar(value=True)
        tk.Checkbutton(top, text="Attach logs and diagnostics (needed to send). Your user name, PC name and Steam id are removed.", variable=share,
                       bg=PANEL, fg=ASH, selectcolor=INK, activebackground=PANEL, activeforeground=PAPER, font=self.f_small,
                       wraplength=520, justify="left").pack(anchor="w", padx=18)
        included = tk.Label(top, text="Included: preparing the list of what will be sent...", bg=PANEL, fg=ASH, font=self.f_small, wraplength=560, justify="left")
        included.pack(anchor="w", padx=18, pady=(8, 0))
        status = tk.Label(top, text="", bg=PANEL, fg=ASH, font=self.f_body, wraplength=560, justify="left")
        status.pack(anchor="w", padx=18, pady=(8, 0))
        bar = tk.Frame(top, bg=PANEL)
        bar.pack(fill="x", padx=18, pady=(8, 14))
        state = {"preview": None, "busy": False, "sent": False}

        def prepared(text: str) -> None:
            state["preview"] = text
            try:
                included.configure(text=text)
            except Exception:  # noqa: BLE001 (window closed)
                pass

        def prep() -> None:
            try:
                pv = report_mod.prepare(root_dir, self.library, "", origin, self.settings)["preview"]
            except Exception as e:  # noqa: BLE001
                pv = "Included: system + game build, mods, last launch, activity log, crash logs, file list, configs and logs (preview failed: " + str(e) + ")"
            self.root.after(0, lambda: prepared(pv))
        threading.Thread(target=prep, daemon=True).start()

        def done(res: dict) -> None:
            state["busy"] = False
            state["sent"] = bool(res.get("ok"))
            try:
                status.configure(text=res.get("status", ""), fg=GOLD if res.get("ok") else AMBER)
            except Exception:  # noqa: BLE001
                pass
            self._say(res.get("status", ""))

        def send() -> None:
            if state["busy"] or state["sent"]:
                return
            text = box.get("1.0", "end").strip()
            if not text:
                status.configure(text="Type what went wrong first.")
                return
            if not share.get():
                status.configure(text="Tick 'Attach logs and diagnostics' to send (like 'Share data' in the game menu).")
                return
            state["busy"] = True
            status.configure(text="Sending (report, then the logs bundle)...")
            args = (root_dir, self.library, cat.get(), text, contact.get(), True, origin, state["preview"], self.settings)

            def work():
                try:
                    res = report_mod.send(*args)
                except Exception as e:  # noqa: BLE001
                    res = {"ok": False, "status": "Not sent: " + str(e)}
                self.root.after(0, lambda: done(res))
            threading.Thread(target=work, daemon=True).start()
        InkButton(bar, "Send", send, primary=True, font=self.f_body).pack(side="right")
        InkButton(bar, "Close", top.destroy, font=self.f_body).pack(side="right", padx=8)
        top.bind("<Escape>", lambda e: top.destroy())
        self.report_window = {"top": top, "box": box, "contact": contact, "share": share, "category": cat, "status": status,
                              "included": included, "send": send, "state": state}

    # ---- launch with -------------------------------------------------------
    def _configured_launch(self) -> str:
        return launch_mod.launch(launch_mod.load(self.settings), steam_launch,
                                 is_running=settings_mod.is_game_running, game_pids=settings_mod.game_pids)

    def _ask_end_game(self, text: str) -> bool:
        from tkinter import messagebox
        return bool(messagebox.askyesno("End Nioh 3", text, icon="warning", default="no", parent=self.root))

    def offer_end_game(self, pids: List[int], action: str) -> bool:
        """Mod Forge still sees Nioh 3 (these PIDs). Ask, then end exactly them. True once the game is gone."""
        pids = [p for p in pids if p in set(settings_mod.game_pids())]
        if not pids:
            return not settings_mod.is_game_running()
        who = settings_mod.describe_pids(pids)
        if not self.confirm_end_game(f"Mod Forge still sees Nioh 3 running ({who}).\n\n"
                                     f"End Nioh 3 before {action}? Unsaved progress in the game is lost."):
            return False
        self._log("END_GAME", who)
        left = settings_mod.end_game(pids)
        if left or settings_mod.is_game_running():
            raise lib.ShrineError(f"Nioh 3 ({settings_mod.describe_pids(left) or who}) did not end. Close it from your "
                                  "system monitor, then try again.")
        self._say(f"Ended Nioh 3 ({who}).")
        self.update_live_badge()
        return True

    def apply_launch_with(self, method: str, program: str = "", args: str = "", cwd: str = "") -> dict:
        """Save the Launch with fields; returns what the dialog shows. Raises ShrineError on bad quoting."""
        cfg = launch_mod.from_fields(method, program, args, cwd)
        launch_mod.save(self.settings, cfg)
        fields = launch_mod.to_fields(cfg)
        self._say("Launch with: " + fields["status"].replace("\n", " "))
        return fields

    def open_launch_with(self):
        fields = launch_mod.to_fields(launch_mod.load(self.settings))
        top = tk.Toplevel(self.root, bg=INK)
        top.title("Launch with")
        top.transient(self.root)
        self.launch_with_dialog = top
        method = tk.StringVar(value=fields["method"])
        tk.Label(top, text="How Launch Nioh 3 starts the game", bg=INK, fg=PAPER, font=self.f_body,
                 anchor="w").pack(fill="x", padx=14, pady=(12, 6))
        for key in launch_mod.METHODS:
            tk.Radiobutton(top, text=launch_mod.LABELS[key], variable=method, value=key, bg=INK, fg=PAPER,
                           selectcolor=PANEL, activebackground=INK, activeforeground=GOLD_HOT,
                           font=self.f_body, anchor="w").pack(fill="x", padx=14)
        boxes = {}
        for key, label in (("program", "Program (full path, or a command on PATH such as lutris)"),
                           ("args", "Arguments (optional; split like a shell line but never run through a shell; NAME=value words are set as environment variables)"),
                           ("cwd", "Working folder (optional)")):
            tk.Label(top, text=label, bg=INK, fg=ASH, font=self.f_small, anchor="w").pack(fill="x", padx=14, pady=(8, 2))
            var = tk.StringVar(value=fields[key])
            tk.Entry(top, textvariable=var, bg=PANEL, fg=PAPER, insertbackground=GOLD_HOT, relief="flat",
                     width=64).pack(fill="x", padx=14)
            boxes[key] = var
        hint = tk.Label(top, text=fields["hint"], bg=INK, fg=DIM, font=self.f_small, anchor="w", justify="left",
                        wraplength=520)
        hint.pack(fill="x", padx=14, pady=(6, 0))
        self.launch_with_hint = hint
        status = tk.Label(top, text=fields["status"], bg=INK, fg=AMBER_TEXT if not fields["ok"] else GOLD_DIM,
                          font=self.f_small, anchor="w", justify="left", wraplength=520)
        status.pack(fill="x", padx=14, pady=(10, 2))
        self.launch_with_status = status

        def preview(*_):
            try:
                res = launch_mod.to_fields(launch_mod.from_fields(method.get(), boxes["program"].get(),
                                                                  boxes["args"].get(), boxes["cwd"].get()))
            except lib.ShrineError as exc:
                status.configure(text=str(exc), fg=AMBER_TEXT)
                return
            status.configure(text=res["status"], fg=GOLD_DIM if res["ok"] else AMBER_TEXT)
            hint.configure(text=res["hint"])
        for var in list(boxes.values()) + [method]:
            var.trace_add("write", preview)
        tk.Label(top, text="Nioh3.exe can't start by itself on Linux (it needs Proton), so use Steam or your launcher's command.",
                 bg=INK, fg=DIM, font=self.f_small, anchor="w", justify="left", wraplength=520).pack(fill="x", padx=14)
        tk.Label(top, text=launch_mod.NOTE, bg=INK, fg=DIM, font=self.f_small, anchor="w", justify="left",
                 wraplength=520).pack(fill="x", padx=14, pady=(2, 8))

        def save():
            try:
                res = self.apply_launch_with(method.get(), boxes["program"].get(), boxes["args"].get(), boxes["cwd"].get())
            except lib.ShrineError as exc:
                status.configure(text=str(exc), fg=AMBER_TEXT)
                return
            status.configure(text=res["status"], fg=GOLD_DIM if res["ok"] else AMBER_TEXT)
            hint.configure(text=res["hint"])
            if res["ok"]:
                top.destroy()

        row = tk.Frame(top, bg=INK)
        row.pack(fill="x", padx=14, pady=(4, 12))
        InkButton(row, "Save", save, primary=True, font=self.f_small, padx=14, pady=6).pack(side="right")
        InkButton(row, "Close", top.destroy, font=self.f_small, padx=12, pady=6).pack(side="right", padx=(0, 6))

    # ---- render ------------------------------------------------------------
    def refresh(self):
        ready = self.library is not None
        self.browse_btn.set_enabled(ready)
        self.launch_btn.set_enabled(ready)
        self.toggle_all_btn.set_enabled(ready)
        self.folder_label.configure(text=(self.library.root if (ready and self.show_details) else
                                          ("Nioh 3 found" if ready else "Select your Nioh 3 installation")))
        for w in self.list.winfo_children():
            w.destroy()
        for w in self.compat_banners.winfo_children():
            w.destroy()
        self.rows = []
        self.categories_shown = []
        self.no_match_label = None
        mods = self.library.read() if ready else []
        if ready and self.auto_fix_loader and not settings_mod.is_game_running():
            try:
                parked, kept = lib.fix_duplicate_loaders(self.library.root)
            except OSError:
                parked, kept = [], ""
            if parked:
                self._say(f"Fixed: two ASI loaders. Kept {kept}, parked {', '.join(parked)} as *.shrine-off (rename it back to undo).")
        self.compat_report = lib.inspect_mod_compat(self.library.root, mods) if ready else lib.CompatReport()
        if ready and self.compat_report.enabled_outdated:
            bad_names = ", ".join(b.mod_name for b in self.compat_report.enabled_outdated)
            bf = tk.Frame(self.compat_banners, bg="#2B120E", highlightthickness=1, highlightbackground="#E85A3F")
            bf.pack(fill="x", pady=(0, 6))
            InkButton(bf, "Disable Outdated", lambda: self._run(self.disable_outdated_mods),
                      danger=True, font=self.f_small, padx=10, pady=4).pack(side="right", padx=10, pady=6)
            tk.Label(bf, text=f"⚠ Outdated for DLC2: {bad_names} — uses pre-DLC2 memory offsets and will crash/hang on DLC2.",
                     bg="#2B120E", fg="#FFD6CC", font=self.f_small, anchor="w", justify="left", wraplength=640).pack(
                side="left", fill="x", expand=True, padx=10, pady=6)
        if ready and self.compat_report.duplicate_loaders:
            dup_txt = ", ".join(self.compat_report.all_ual_loaders)
            bf2 = tk.Frame(self.compat_banners, bg="#24190E", highlightthickness=1, highlightbackground=GOLD)
            bf2.pack(fill="x", pady=(0, 6))
            InkButton(bf2, "Remove Extra Loader", lambda: self._run(self.remove_duplicate_loaders),
                      font=self.f_small, padx=10, pady=4).pack(side="right", padx=10, pady=6)
            tk.Label(bf2, text=f"⚠ Duplicate ASI loader ({dup_txt}) — can load .asi mods twice. Park extra loader(s) and keep {self.compat_report.primary_loader}.",
                     bg="#24190E", fg=GOLD_HOT, font=self.f_small, anchor="w", justify="left", wraplength=640).pack(
                side="left", fill="x", expand=True, padx=10, pady=6)
        query = self.search_var.get()
        searching = bool(query.strip())
        matched = lib.filter_mods(mods, query)
        if searching:
            self.count_label.configure(text=f"{len(matched)} of {len(mods)} mods")
        else:
            lit = sum(1 for m in mods if m.enabled and not m.conflict)
            self.count_label.configure(text=f"{lit} ACTIVE  /  {len(mods)} MODS")
        any_on = any(m.enabled and not m.conflict for m in mods)
        self.toggle_all_btn.configure(text="Disable all mods" if any_on else "Enable all mods")
        if not mods:
            tk.Label(self.list, text=("No mods installed yet. Drop a mod above." if ready else
                                      "Choose a game folder to see your mods."),
                     bg=INK, fg=ASH, font=self.f_body).pack(anchor="w", pady=8)
        elif searching and not matched:
            self.no_match_label = tk.Label(
                self.list,
                text=f'No mods match "{query.strip()}". Press Esc to clear the search.',
                bg=INK, fg=ASH, font=self.f_body,
            )
            self.no_match_label.pack(anchor="w", pady=8)
        elif ready:
            categories, has_layout = self.library.read_categories(mods)
            by_name = {m.name.lower(): m for m in mods}
            visible_cats = lib.filter_categories(categories, by_name, query)
            if has_layout or len(categories) > 1:
                for cat in visible_cats:
                    self._category_header(cat.name, len(cat.mods))
                    self.categories_shown.append(cat.name)
                    for fname in cat.mods:
                        self._row(by_name[fname.lower()])
            else:
                for m in matched:
                    self._row(m)
        clashes = [m for m in mods if m.conflict]
        loader_clashes = lib.scan_loader_clashes(self.library.root) if ready else []
        if clashes or loader_clashes or self.compat_report.enabled_outdated:
            parts = [m.clash_text for m in clashes] + [f"{l} / {r}: {why}" for l, r, why in loader_clashes]
            if self.compat_report.enabled_outdated:
                parts.append("Outdated for DLC2: " + ", ".join(b.mod_name for b in self.compat_report.enabled_outdated))
            self.clash_seal.configure(text="ALERT: " + "; ".join(parts))
            self.clash_seal.pack(side="left", padx=(14, 0), pady=10, before=self.status)
            self.launch_btn.set_style("Launch anyway", danger=True)
        else:
            self.clash_seal.pack_forget()
            self.launch_btn.set_style("Launch Nioh 3", danger=False)
        if self.show_details and ready:
            d = tk.Frame(self.list, bg=INK)
            d.pack(fill="x", pady=(6, 0))
            tk.Label(d, text="Parked files end in " + lib.PARKED + ". Names live in " + lib.NAMES_FILE + ".",
                     bg=INK, fg=GOLD_DIM, font=self.f_small).pack(side="left")
            r = tk.Label(d, text="refresh", bg=INK, fg=GOLD, font=self.f_small, cursor="hand2")
            r.pack(side="right")
            r.bind("<Button-1>", lambda e: self._run(self.refresh))

    def _category_header(self, name: str, count: int):
        hdr = tk.Frame(self.list, bg=LACQUER)
        hdr.pack(fill="x", pady=(4, 4))
        tk.Label(hdr, text=name, bg=LACQUER, fg=PAPER, font=(self.sans, 10, "bold"),
                 padx=8, pady=4).pack(side="left")
        tk.Label(hdr, text=str(count), bg=LACQUER, fg=ASH, font=self.f_small,
                 padx=10, pady=4).pack(side="right")

    def _row(self, m: lib.Mod):
        bg = BAR
        row = tk.Frame(self.list, bg=bg, highlightthickness=1,
                       highlightbackground=GOLD if (m.conflict or m.enabled) else EDGE)
        row.pack(fill="x", pady=(0, 6))
        tk.Frame(row, width=4, bg=GOLD_HOT if (m.conflict or m.enabled) else DIM).pack(side="left", fill="y")

        crest = tk.Canvas(row, width=54, height=54, bg=bg, highlightthickness=0,
                          cursor="arrow" if m.conflict else "hand2")
        crest.pack(side="left", padx=(10, 6), pady=6)
        if m.conflict:
            crest.create_rectangle(9, 9, 45, 45, fill=GOLD, outline=GOLD_HOT)
            crest.create_text(27, 27, text="!", fill=INK, font=(self.sans, 18, "bold"))
        elif m.enabled:
            crest.create_oval(5, 5, 49, 49, outline=GOLD_HOT, width=2)
            crest.create_oval(12, 12, 42, 42, fill=GOLD, outline=GOLD_HOT)
            crest.create_oval(21, 21, 33, 33, fill=INK, outline="")
        else:
            crest.create_oval(5, 5, 49, 49, outline=DIM, width=2)
            crest.create_oval(12, 12, 42, 42, fill=INK, outline=DIM)
            crest.create_oval(21, 21, 33, 33, fill=DIM, outline="")
        if not m.conflict:
            crest.bind("<Button-1>", lambda e, mod=m: self.toggle(mod))

        right = tk.Frame(row, bg=bg)
        right.pack(side="right", padx=14)
        state = "CLASH" if m.conflict else ("ACTIVE" if m.enabled else "OFF")
        tk.Label(right, text=state, bg=bg, fg=GOLD_HOT if m.conflict else (GOLD if m.enabled else ASH),
                 font=self.f_tag).pack(anchor="e")
        rn = tk.Label(right, text="name ✎", bg=bg, fg=GOLD_DIM, font=self.f_small, cursor="hand2")
        rn.pack(anchor="e")
        rn.bind("<Button-1>", lambda e, mod=m: self.rename(mod))
        dl = tk.Label(right, text="delete ✕", bg=bg, fg="#C27D70", font=self.f_small, cursor="hand2")
        dl.pack(anchor="e")
        dl.bind("<Button-1>", lambda e, mod=m: self.delete_mod(mod))

        cap = tk.Frame(row, bg=bg)
        cap.pack(side="left", fill="x", expand=True, pady=6)
        shown = m.shown_name
        title_bar = tk.Frame(cap, bg=bg)
        title_bar.pack(anchor="w", fill="x")
        title = tk.Label(title_bar, text=shown, bg=bg, fg=PAPER if (m.enabled or m.conflict) else ASH,
                         font=self.f_row, anchor="w")
        title.pack(side="left")
        if m.is_skin:
            tk.Label(title_bar, text="SKIN", bg="#261724", fg="#E8A4D8",
                     font=self.f_tag, padx=6, pady=1, highlightthickness=1, highlightbackground="#8F5584").pack(side="left", padx=(8, 0))
        compat = self.compat_report.for_mod(m.name)
        if compat is not None:
            if compat.kind == "outdated_broken":
                tk.Label(title_bar, text=compat.badge, bg="#4A1710", fg="#FFD6CC",
                         font=self.f_tag, padx=6, pady=1, highlightthickness=1, highlightbackground="#E85A3F").pack(side="left", padx=(8, 0))
            else:
                tk.Label(title_bar, text=compat.badge, bg="#33200D", fg=GOLD_HOT,
                         font=self.f_tag, padx=6, pady=1, highlightthickness=1, highlightbackground=GOLD).pack(side="left", padx=(8, 0))
        sub = None
        if m.title or (m.display_name and m.display_name.lower() != m.name.lower()):
            sub = tk.Label(cap, text=m.name, bg=bg, fg=ASH, font=self.f_small, anchor="w")
            sub.pack(anchor="w")
        clash = None
        if m.conflict:
            clash = tk.Label(cap, text="Clash: " + m.clash_text + ". Resolve it in the game folder.",
                             bg=bg, fg=GOLD_HOT, font=self.f_small, anchor="w")
            clash.pack(anchor="w")
        elif compat is not None and compat.kind == "outdated_broken" and m.enabled:
            tk.Label(cap, text=compat.short_reason, bg=bg, fg="#FF8C73", font=self.f_small, anchor="w").pack(anchor="w")
        if self.show_details:
            kb = max(1, -(-m.size // 1024))
            tk.Label(cap, text=f"{kb:,} KB   " + ", ".join(m.files), bg=bg, fg=GOLD_DIM,
                     font=self.f_small, anchor="w").pack(anchor="w")
        self.rows.append({"mod": m, "frame": row, "title": title, "file": sub, "clash": clash, "crest": crest})

    def _open_v3_page(self) -> None:
        open_v3_download_page()
        self.say("Opened the download page (github.com/AhmxdNYC/Nioh-3-Engine/releases/latest).")

    def show_v3_reinstall_dialog(self) -> None:
        dlg = tk.Toplevel(self.root)
        dlg.title(V3_TITLE)
        dlg.configure(bg=LACQUER)
        dlg.resizable(False, False)
        dlg.transient(self.root)
        tk.Frame(dlg, height=3, bg=GOLD_HOT).pack(fill="x")
        inner = tk.Frame(dlg, bg=LACQUER, padx=22, pady=18)
        inner.pack(fill="both", expand=True)
        badge = tk.Label(inner, text=V3_SUBTITLE, bg=AMBER_BG, fg=AMBER_TEXT,
                         font=(self.sans, 9, "bold"), padx=8, pady=3,
                         highlightthickness=1, highlightbackground=AMBER)
        badge.pack(anchor="w", pady=(0, 10))
        tk.Label(inner, text=V3_TITLE, bg=LACQUER, fg=PAPER,
                 font=(self.sans, 14, "bold"), anchor="w", justify="left", wraplength=490).pack(anchor="w", pady=(0, 10))
        tk.Label(inner, text=V3_BODY_1, bg=LACQUER, fg=PAPER,
                 font=self.f_body, anchor="w", justify="left", wraplength=490).pack(anchor="w", pady=(0, 8))
        tk.Label(inner, text=V3_BODY_2, bg=LACQUER, fg=ASH,
                 font=self.f_body, anchor="w", justify="left", wraplength=490).pack(anchor="w", pady=(0, 14))
        link_box = tk.Frame(inner, bg=PANEL, padx=12, pady=9, highlightthickness=1, highlightbackground=EDGE)
        link_box.pack(fill="x", pady=(0, 16))
        link_lbl = tk.Label(link_box, text="github.com/AhmxdNYC/Nioh-3-Engine/releases/latest",
                            bg=PANEL, fg=GOLD_HOT, font=(self.sans, 10, "bold", "underline"),
                            cursor="hand2", anchor="w")
        link_lbl.pack(anchor="w")
        link_lbl.bind("<Button-1>", lambda _e: (self._open_v3_page(), dlg.destroy()))
        tk.Label(link_box, text="Website: nioh3-mod-feedback.vercel.app",
                 bg=PANEL, fg=GOLD_DIM, font=self.f_small, anchor="w").pack(anchor="w", pady=(2, 0))
        btns = tk.Frame(inner, bg=LACQUER)
        btns.pack(fill="x")
        InkButton(btns, "Open Download Page", lambda: (self._open_v3_page(), dlg.destroy()),
                  primary=True, font=self.f_body, padx=14, pady=6).pack(side="right")
        InkButton(btns, "Dismiss", dlg.destroy, font=self.f_body, padx=14, pady=6).pack(side="right", padx=(0, 8))
        dlg.bind("<Escape>", lambda _e: dlg.destroy())
        try:
            dlg.grab_set()
        except tk.TclError:
            pass

    # ---- screenshot ----------------------------------------------------------
    def capture(self, path: str) -> None:
        self.root.update_idletasks()
        self.root.update()
        x, y = self.root.winfo_rootx(), self.root.winfo_rooty()
        w, h = self.root.winfo_width(), self.root.winfo_height()
        from PIL import ImageGrab
        if os.name == "nt":
            img = ImageGrab.grab(bbox=(x, y, x + w, y + h), all_screens=True)
        else:
            img = ImageGrab.grab(bbox=(x, y, x + w, y + h), xdisplay=os.environ.get("DISPLAY"))
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        img.save(path)


def make_root() -> tk.Tk:
    if TkinterDnD is not None:
        try:
            return TkinterDnD.Tk()
        except Exception:
            pass
    return tk.Tk()


def web_fallback(a: argparse.Namespace, reason: str) -> int:
    """No usable Tk: serve the same UI and show it in a native webview window if possible, else a browser."""
    import shrine_web
    os.environ.setdefault(shrine_web.FALLBACK_REASON_ENV, reason)
    web_argv = ["--settings", a.settings]
    if a.root:
        web_argv += ["--root", a.root]
    return shrine_web.main(web_argv)


def selftest(a: argparse.Namespace) -> int:
    """Build the full window once and close it (CI check for the native build). 0 = Tk works."""
    import tempfile
    if not HAS_TK:
        print(f"SELFTEST FAIL: tkinter missing ({TK_IMPORT_ERROR})", flush=True)
        return 3
    try:
        root = make_root()
    except Exception as exc:
        print(f"SELFTEST FAIL: Tk could not open a window ({exc})", flush=True)
        return 4
    with tempfile.TemporaryDirectory() as td:
        app = ShrineApp(root, settings=os.path.join(td, "settings.txt"), initial_root=a.root, discover=False)
        for tab in ("settings", "keybinds", "mods"):
            app.switch_tab(tab)
            root.update()
        root.destroy()
    print(f"SELFTEST OK: Tk {tk.TkVersion} window built (rules {lib.RULES_PATH})", flush=True)
    return 0


def main(argv=None) -> int:
    raw_argv = list(sys.argv[1:] if argv is None else argv)
    passthrough: List[str] = []
    if "--" in raw_argv:
        idx = raw_argv.index("--")
        passthrough = raw_argv[idx + 1:]
        raw_argv = raw_argv[:idx]
    ap = argparse.ArgumentParser(description="Nioh 3 Mod Forge (Linux / SteamOS)")
    ap.add_argument("--root", help="game folder containing Nioh3.exe")
    ap.add_argument("--settings", default=lib.settings_path())
    ap.add_argument("--search", help="initial search filter text")
    ap.add_argument("--tab", choices=["mods", "settings", "keybinds"], default="mods", help="initial tab")
    ap.add_argument("--shot", help="render the window to a PNG and exit")
    ap.add_argument("--launch-game", action="store_true", help="Steam pre-launch wrapper mode")
    ap.add_argument("--web", action="store_true", help="use the web UI instead of the Tk window")
    ap.add_argument("--selftest", action="store_true", help="build the window once, print SELFTEST OK/FAIL, exit")
    ap.add_argument("files", nargs="*", help="mods to import (drop onto the icon)")
    a = ap.parse_args(raw_argv)
    if a.launch_game:
        if passthrough:
            return subprocess.call(passthrough)
        try:
            print(launch_mod.launch(launch_mod.load(a.settings), steam_launch))
        except lib.ShrineError as exc:
            print("Nioh 3 was not started: " + str(exc), file=sys.stderr)
            return 1
        return 0
    a.files = list(a.files) + passthrough  # shrine.desktop drops: "-- FILE..." (names may start with "-")
    if a.selftest:
        return selftest(a)
    if not a.shot:
        lib.ensure_linux_desktop_entry(__file__)
    if a.web:
        return web_fallback(a, "--web was given")
    if not HAS_TK:
        return web_fallback(a, f"tkinter is not installed for {sys.executable}")
    try:
        root = make_root()
    except Exception as exc:
        return web_fallback(a, f"Tk could not open a window: {exc}")
    app = ShrineApp(root, settings=a.settings, initial_root=a.root, discover=a.root is None, show_v3_modal=not a.shot)
    if a.tab in ("settings", "keybinds"):
        app.switch_tab(a.tab)
    if a.search:
        if a.tab == "settings":
            app.settings_search_var.set(a.search)
        elif a.tab == "keybinds":
            app.keybinds_search_var.set(a.search)
        else:
            app.search_var.set(a.search)
    if a.files:
        app.import_paths(a.files)
    if a.shot:
        root.update()
        root.after(400, lambda: (app.capture(a.shot), root.destroy()))
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())

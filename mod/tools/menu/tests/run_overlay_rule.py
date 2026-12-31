"""Every overlay hides by the menu's one rule (menu/overlay_rule.h). No game.   py -I mod/tools/menu/tests/run_overlay_rule.py

1. overlay_rule_test.cpp: the rule itself.
2. The sources: each file that makes an overlay window asks the rule (overlay_hide, or a helper that calls it), and nobody hides an overlay
   with a menu check of its own. A new window that is no overlay goes into NOT_OVERLAYS with the reason. Images drawn through the "overlay"
   service need nothing: the drawing applies the rule to every layer (checked here and in tools/overlay_alone).
"""
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[2]
NOT_OVERLAYS = {
    "common/overlay_wnd.h": "the helper that makes the window; its callers ask",
    "combatcolors/ap_fx_preview.h": "the colour preview of a menu row",
    "tools/trips/trips_cover.h": "the cover over a load",
    "training/boss_ai/boss_hotkeys_game.h": "a short message after a key",
}
WINDOW = re.compile(r"CreateWindowExW?\s*\(\s*[^;]*WS_EX_(?:LAYERED|TOPMOST)|\bN3OverlayCreate\s*\(")
RULE = re.compile(r"\b(?:MtOverlayHidden|N3OverlayHidden|N3OverlayHideNow|OvGameMenuHide|ScOverlayHiddenAny|OverlayHide)\s*\(|->overlay_hide\s*\(")
OWN_CHECK = re.compile(r"const int want\b[^;]*\b(?:GateMenuOpen|MtMenuOpen|menu_open)\s*\(")


def code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def faults(files):
    """[(file, what is wrong)] of {path below mod/: text}."""
    out, windows = [], set()
    for name, text in files.items():
        text = code(text)
        if not WINDOW.search(text):
            continue
        windows.add(name)
        if name in NOT_OVERLAYS:
            continue
        if not RULE.search(text):
            out.append((name, "makes an overlay window and never asks if overlays hide: use N3OverlayHidden() (common/ef_svc.h) or MtOverlayHidden() (common/mod_tick.h)"))
        if OWN_CHECK.search(text):
            out.append((name, "hides its overlay with a mod menu check of its own: the rule covers that"))
    return out + [(n, "is in NOT_OVERLAYS but makes no window") for n in NOT_OVERLAYS if n not in windows]


def sources():
    out = {}
    for p in MOD.rglob("*"):
        rel = p.relative_to(MOD)
        if p.suffix in (".c", ".cpp", ".h") and not {"tests", "build", "third_party"} & set(rel.parts):
            out[rel.as_posix()] = p.read_text(encoding="utf-8", errors="replace")
    return out


def main():
    bad = 0

    def check(ok, what):
        nonlocal bad
        if not ok:
            bad += 1
            print("FAIL", what)

    files = sources()
    for name, what in faults(files):
        check(False, f"mod/{name} {what}")
    # the check itself: a new overlay without the rule, and one with its own menu check, are found
    window = "HWND w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST, cls);"
    check(len(faults({**files, "new/overlay.c": window + " // N3OverlayHidden()"})) == 1, "a new overlay that does not ask is not found")
    check(len(faults({**files, "new/overlay.c": "HWND w = N3OverlayCreate(L\"x\");"})) == 1, "a new overlay made by the helper is not found")
    check(not faults({**files, "new/overlay.c": window + " const int want = on && !N3OverlayHidden();"}), "an overlay that asks is refused")
    check(len(faults({**files, "new/overlay.c": window + " const int want = on && !GateMenuOpen() && !N3OverlayHidden();"})) == 1, "an own menu check is not found")
    # the images: every layer but the menu's own goes through the rule, and the service notes who sent it
    check("i != kMenuLayer && g_menu->hide_layer(i)) continue;" in files["overlay/osd/draw_ctx.h"], "the overlay draws a layer without the rule")
    services = files["tools/menu/tool_services.h"]
    check(services.count("ovrule::LayerFrom(") == 2, "layer_set and card do not both note who sent the picture")
    osd = code(files["overlay/osd/fade.h"])
    for what in (r"g_cfg\.fpsCounter", r"padviz::g_on", r"inputhist::g_on"):
        check(re.search(r"if \(" + what + r" && !ovHide\)", osd), f"the menu's own overlay {what} is drawn without the rule")
    card = re.search(r"\n\s*SrCardTick\(([^;]*)\);", files["style_meter/style_meter_game.h"])
    check(card and "!hide" in card.group(1), "the Style Meter's result card is up under a menu")

    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        exe = pathlib.Path(tmp) / "overlay_rule_test.exe"
        r = subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O1", "-Wall", "-Wextra",
                            str(HERE / "overlay_rule_test.cpp"), "-o", str(exe)])
        check(r.returncode == 0 and subprocess.run([str(exe)], timeout=60).returncode == 0, "overlay_rule_test")
    print("run_overlay_rule:", f"{bad} FAILED" if bad else "PASS")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())

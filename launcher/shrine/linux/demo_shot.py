"""Render the Shrine window over a disposable demo folder and save a PNG.

python3 demo_shot.py OUT.png   (never opens the live game folder)
"""
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shrine_lib as lib  # noqa: E402
import shrine_tk  # noqa: E402


def sized(path, kb, seed):
    with open(path, "wb") as f:
        f.write(bytes((seed + i) % 256 for i in range(kb * 1024)))


def show_quietly(root):
    """Windows only: show the window topmost at 0,0 without activating it."""
    import ctypes
    root.geometry("1080x780+0+0")
    root.update_idletasks()
    hwnd = int(root.wm_frame(), 16)
    u = ctypes.windll.user32
    u.ShowWindow(hwnd, 4)  # SW_SHOWNOACTIVATE
    u.SetWindowPos(hwnd, 1, 0, 0, 0, 0, 0x0001 | 0x0010 | 0x0040)  # bottom of z-order, no activate


def print_window(root):
    """Windows only: copy the window's own DWM surface (works while other windows cover it)."""
    import ctypes
    from ctypes import wintypes
    from PIL import Image
    u, gdi = ctypes.windll.user32, ctypes.windll.gdi32
    hwnd = int(root.wm_frame(), 16)
    r = wintypes.RECT()
    u.GetWindowRect(hwnd, ctypes.byref(r))
    w, h = r.right - r.left, r.bottom - r.top
    hdc = u.GetDC(hwnd)
    mem = gdi.CreateCompatibleDC(hdc)
    bmp = gdi.CreateCompatibleBitmap(hdc, w, h)
    gdi.SelectObject(mem, bmp)
    u.PrintWindow(hwnd, mem, 2)  # PW_RENDERFULLCONTENT
    buf = ctypes.create_string_buffer(w * h * 4)
    bih = (ctypes.c_uint32 * 10)(40, w, (-h) & 0xFFFFFFFF, 1 | (32 << 16), 0, 0, 0, 0, 0, 0)
    gdi.GetDIBits(mem, bmp, 0, h, buf, bih, 0)
    gdi.DeleteObject(bmp)
    gdi.DeleteDC(mem)
    u.ReleaseDC(hwnd, hdc)
    img = Image.frombuffer("RGB", (w, h), buf, "raw", "BGRX", 0, 1)
    cx, cy = root.winfo_rootx() - r.left, root.winfo_rooty() - r.top
    return img.crop((cx, cy, cx + root.winfo_width(), cy + root.winfo_height()))


def main(out):
    tmp = tempfile.mkdtemp(prefix="shrine-demo-")
    try:
        g = os.path.join(tmp, "Nioh3")
        os.makedirs(g)
        open(os.path.join(g, "Nioh3.exe"), "wb").write(b"MZ")
        sized(os.path.join(g, "Nioh3EngineFix.asi"), 180, 1)
        sized(os.path.join(g, "Nioh3Training.asi"), 96, 2)
        sized(os.path.join(g, "StyleMeter.asi" + lib.PARKED), 48, 3)
        sized(os.path.join(g, "Duplicate.asi"), 12, 4)
        sized(os.path.join(g, "Duplicate.asi" + lib.PARKED), 12, 5)
        L = lib.Library(g)
        L.set_title("Nioh3EngineFix.asi", "Engine Fix")
        L.set_title("StyleMeter.asi", "Style Meter")
        root = shrine_tk.make_root()
        if os.name == "nt":
            root.withdraw()  # never steal focus from a game or the desktop
        app = shrine_tk.ShrineApp(root, settings=os.path.join(tmp, "cfg.txt"), initial_root=g, discover=False,
                                  launcher=lambda: None)
        if os.name == "nt":
            show_quietly(root)
        root.update()
        if os.name == "nt":
            root.after(900, lambda: (print_window(root).save(out), root.destroy()))
        else:
            root.after(700, lambda: (app.capture(out), root.destroy()))
        root.mainloop()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("shot", out, os.path.getsize(out))


if __name__ == "__main__":
    main(sys.argv[1])

"""Draws docs/perf-charts/*.svg from docs/perf-data/*.json.

    py tools/perf-charts/draw.py            all charts
    py tools/perf-charts/draw.py NAME ...   only these
    py tools/perf-charts/draw.py --png DIR  also PNGs into DIR, to look at

Every data file names its conditions and its source; both are printed on the picture. One panel holds one set of conditions.
Needs matplotlib. Same data = same file, byte for byte (with the same matplotlib version).
"""
import json
import math
import os
import sys
import textwrap

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, Rectangle

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = os.path.join(ROOT, "docs", "perf-data")
OUT = os.path.join(ROOT, "docs", "perf-charts")
INK, INK2, GRID, AXIS = "#191919", "#666666", "#e7e7e7", "#c2c2c2"
COLOR = {"base": "#8a8a8a", "change": "#257de0", "second": "#f47230"}
WIDTH = 9.6     # inches; 72 points each
ROW = 0.36

plt.rcParams.update({"font.family": "DejaVu Sans", "svg.fonttype": "path", "svg.hashsalt": "nioh3"})


def num(v):
    return f"{v:,.0f}" if abs(v) >= 1000 or float(v).is_integer() else f"{v:g}"


def panel(ax, p, wide):
    rows = p["rows"]
    n = len(rows)
    vals = [v for r in rows for v in r["values"]]
    errs = [(r.get("err") or 0) for r in rows]
    lo, hi = p.get("lim") or (min(0, min(vals)), max(v + e for v, e in zip([max(r["values"]) for r in rows], errs)) * (1.12 if wide else 1.24))
    if lo < 0:
        lo -= (hi - lo) * 0.05
    ax.set_xlim(lo, hi)
    ax.set_ylim(n - 0.4, -0.6)
    px = ax.get_window_extent().width * 72 / ax.figure.dpi / (hi - lo)     # points per unit, across
    py = ax.get_window_extent().height * 72 / ax.figure.dpi / (n + 0.2)      # and down
    for i, r in enumerate(rows):
        c = COLOR[r["role"]]
        if p["mark"] == "bar":
            v = r["values"][0]
            h, rad = 0.5, 3 / px
            w = abs(v)
            if w > 2 * rad:
                x = 0 if v > 0 else v
                ax.add_patch(FancyBboxPatch((x, i - h / 2), w, h, boxstyle=f"round,pad=0,rounding_size={rad}",
                                            mutation_aspect=px / py, fc=c, ec="none", zorder=3))
                ax.add_patch(Rectangle((0 if v > 0 else -rad, i - h / 2), rad, h, fc=c, ec="none", zorder=3))
            elif w:
                ax.add_patch(Rectangle((min(0, v), i - h / 2), w, h, fc=c, ec="none", zorder=3))
            e = r.get("err")
            if e:
                ax.plot([v - e, v + e], [i, i], color=INK, lw=1.2, zorder=4)
            sign = "+" if p["unit"] == "%" and v > 0 and lo < 0 else ""
            ax.annotate(sign + num(v), (max(v, 0) + (e or 0), i), xytext=(5, 0), textcoords="offset points", va="center", fontsize=9, color=INK)
        else:
            ax.plot([lo, hi], [i, i], color=GRID, lw=0.8, zorder=1)
            ax.plot(r["values"], [i] * len(r["values"]), "o", ms=8.5, mfc=c, mec="white", mew=1.4, zorder=3, clip_on=False)
            m = sum(r["values"]) / len(r["values"])
            if len(r["values"]) > 1:
                ax.plot([m, m], [i - 0.3, i + 0.3], color=INK, lw=1.4, zorder=4)
    ax.set_yticks(range(n), [r["label"] for r in rows], fontsize=9, color=INK)
    ax.tick_params(length=0, labelcolor=INK2, axis="x", labelsize=8)
    ax.tick_params(length=0, axis="y")
    ax.xaxis.set_major_locator(matplotlib.ticker.MaxNLocator(6 if wide else 4))
    if p["mark"] == "bar":
        ax.grid(axis="x", color=GRID, lw=0.8, zorder=0)
        ax.axvline(0, color=AXIS, lw=1, zorder=2)
    ax.set_axisbelow(True)
    for s in ax.spines.values():
        s.set_visible(False)
    ax.set_title(p["title"], fontsize=9.5, color=INK, loc="left", pad=6, fontweight="bold")
    ax.set_xlabel(p["unit"], fontsize=8.5, color=INK2, loc="left")


def draw(name, png):
    with open(os.path.join(DATA, name + ".json"), encoding="utf-8") as f:
        d = json.load(f)
    cols = d["cols"]
    ps = d["panels"]
    nrow = math.ceil(len(ps) / cols)
    rows = max(len(p["rows"]) for p in ps)
    dots = any(p["mark"] == "dot" and any(len(r["values"]) > 1 for r in p["rows"]) for p in ps)
    note = d["conditions"] + (" The black tick is the mean." if dots else "")
    title = textwrap.wrap(d["title"], 88)
    sub = textwrap.wrap(note, 128)
    src = textwrap.wrap("Source: " + d["source"], 140)
    top = 0.22 + 0.25 * len(title) + 0.17 * len(sub) + 0.42
    bot = 0.62 + 0.15 * len(src)
    ph, gap = rows * ROW, 0.92
    height = top + nrow * ph + (nrow - 1) * gap + bot
    fig = plt.figure(figsize=(WIDTH, height), dpi=100, facecolor="white")
    longest = max(len(r["label"]) for p in ps for r in p["rows"])
    left = 0.25 + longest * 0.078
    same = all([r["label"] for r in p["rows"]] == [r["label"] for r in ps[0]["rows"]] for p in ps)
    inner = 0.3 if same else left
    w = (WIDTH - left - 0.4 - (cols - 1) * inner) / cols
    for i, p in enumerate(ps):
        c, r = i % cols, i // cols
        ax = fig.add_axes([(left + c * (w + inner)) / WIDTH, (height - top - (r + 1) * ph - r * gap) / height, w / WIDTH, ph / height])
        panel(ax, p, cols == 1)
        if same and c:
            ax.set_yticklabels([])
    y = height - 0.3
    for t in title:
        fig.text(0.2 / WIDTH, y / height, t, fontsize=12, color=INK, fontweight="bold", va="center")
        y -= 0.25
    for t in sub:
        fig.text(0.2 / WIDTH, y / height, t, fontsize=8.5, color=INK2, va="center")
        y -= 0.17
    y = 0.12 + 0.15 * (len(src) - 1)
    for t in src:
        fig.text(0.2 / WIDTH, y / height, t, fontsize=7.5, color=INK2, va="center")
        y -= 0.15
    os.makedirs(OUT, exist_ok=True)
    fig.savefig(os.path.join(OUT, name + ".svg"), metadata={"Date": None, "Creator": None})
    if png:
        fig.savefig(os.path.join(png, name + ".png"))
    plt.close(fig)


def main():
    a = sys.argv[1:]
    png = None
    if "--png" in a:
        i = a.index("--png")
        png = a[i + 1]
        del a[i:i + 2]
    for n in a or sorted(f[:-5] for f in os.listdir(DATA) if f.endswith(".json")):
        draw(n, png)
        print("docs/perf-charts/" + n + ".svg")


main()

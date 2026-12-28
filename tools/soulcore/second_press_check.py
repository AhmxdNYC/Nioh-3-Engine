r"""second_press_check.py - the second press of EVERY transformation core, in the running game, one after another.

    py -I tools/soulcore/second_press_check.py OUT.tsv --in-session [--from N] [--only 5B402,16127] [--modes 012]

Starts nothing by itself and is not part of any suite: somebody has to call it, with Nioh3SoulCores.ini [Remote] Pipe = 1 and
[SecondPress] On = 1, Check = 1 set, inside a run or practice
session with an enemy in reach. --in-session says that you looked: without it nothing starts (never test with the character outside of one).
The list of cores comes from the running game (spirit sccat), so cores of a new DLC are in it. For each: equip it left, fill the gauge, use it
without a second press, with one as Samurai, with one as Ninja. The mod answers what happened; one row per use. The core that was
equipped before is put back at the end, also after an error or Ctrl+C. Nothing else is changed.
"""
import re
import sys
import time

PIPE = r"\\.\pipe\nioh3soulcores"
MODES = {"0": "no press", "1": "Samurai", "2": "Ninja"}


def ask(line):
    with open(PIPE, "r+b", buffering=0) as p:
        p.write((line + "\n").encode())
        b = b""
        while not b.endswith(b"\n"):
            c = p.read(1)
            if not c:
                break
            b += c
    return b.decode("utf-8", "replace").strip()


def cores():
    out, off, n = [], 0, 1
    while off < n:
        r = ask("spirit sccat %d" % off)
        m = re.match(r"ok n=(\d+) ", r)
        got = re.findall(r" ([0-9A-F]+):([0-9A-F]+)", r)
        if not m or not got:
            raise SystemExit("no core list from the game: " + r)
        n = int(m.group(1))
        out += got
        off += len(got)
    return out


def verdict(reply):
    """'ok ...' / 'bad ...' / 'error ...' -> (state, the fields)"""
    state = reply.split(" ", 1)[0] if reply else "error"
    f = dict(re.findall(r"(\w+)=((?:[^=]*?)(?= \w+=|$))", reply))
    return state, f


def main():
    a = sys.argv[1:]
    if not a or a[0].startswith("-"):
        raise SystemExit(__doc__)
    if "--in-session" not in a:
        raise SystemExit("stopped: start a run or practice session first, then say --in-session")
    opt = lambda k, d: a[a.index(k) + 1] if k in a else d  # noqa: E731
    only = {x.upper() for x in opt("--only", "").split(",") if x}
    modes = opt("--modes", "012")
    todo = [c for c in cores() if not only or c[1] in only or c[0] in only][int(opt("--from", "0")):]
    before = re.search(r"slots=([0-9A-F]+),", ask("spirit sccat 0"))
    bad = 0
    keys = ["window", "windowMs", "case", "planHits", "speedPct", "pressed", "hitCame", "hitObjectsAfter", "hitsAfter", "hpAfter", "useHits", "useHp", "free", "back", "ms"]
    with open(a[0], "w", encoding="utf-8") as o:
        o.write("\t".join(["item", "yokai", "press", "result"] + keys + ["reply"]) + "\n")
        try:
            for i, (item, chr_) in enumerate(todo):
                eq = ask("spirit scequipitem 0 %s" % item)
                time.sleep(2)
                for m in modes:
                    if not eq.startswith("ok"):
                        state, f, r = "error", {}, eq
                    else:
                        ask("tenshin fill")
                        time.sleep(0.3)
                        r = ask("spirit spcheck %s in-session" % m)
                        state, f = verdict(r)
                        if state == "ok" and f.get("core", "").upper() != chr_.upper() and int(chr_, 16):
                            state = "wrong core"
                    bad += state != "ok"
                    o.write("\t".join([item, chr_, MODES[m], state] + [f.get(k, "") for k in keys] + [r]) + "\n")
                    o.flush()
                    print("%d/%d %s %s %s: %s" % (i + 1, len(todo), item, chr_, MODES[m], r[:150]), flush=True)
                    time.sleep(1)
        finally:
            if before and int(before.group(1), 16):
                print("put back:", ask("spirit scequipitem 0 %s" % before.group(1)))
    print("%d uses, %d not right" % (len(todo) * len(modes), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

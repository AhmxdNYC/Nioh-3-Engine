"""The Style Meter must not call a game function on a boss that was removed (crash 2026-12-22 21:44:03, Nioh3StyleMeter -> Nioh3.exe+0x25FB6C).
Compiles the real SmGrappleTick from stylemeter.c against a fake actor table."""
import pathlib
import subprocess
import sys
import tempfile

here = pathlib.Path(__file__).resolve().parent
s = (here.parent / "stylemeter.c").read_text(encoding="utf-8")
a = s.index("static void SmGrappleTick(void) {")
body = s[a:s.index("\n}", a) + 2]
code = r"""
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint8_t g_actor[0x400], g_st[0x200], g_ai[16]; static int g_in, g_calls; static volatile LONG g_sm_grappleEv;
static int Rd64(uint64_t p, uint64_t* o) { *o = *(uint64_t*)p; return 1; }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { (void)a; *c = 5; *m = 10; return 1; }
static int ActorInTable(uint64_t a) { return g_in && a == (uint64_t)g_actor; }
static int KbCollect(uint64_t* o, int max, uint32_t* who) { (void)max; (void)who; o[0] = (uint64_t)g_actor; return 1; }
static int KbState(uint64_t ai, uint32_t id) { (void)ai; (void)id; ++g_calls; return 0; }
#include "kb_grapple_calc.h"
""" + body + r"""
int main(void) {
    *(uint64_t*)(g_actor + 0x3A0) = (uint64_t)g_st; *(uint64_t*)(g_actor + 0x3B0) = (uint64_t)g_ai;
    SmGrappleTick();
    if (g_calls) { puts("FAIL: a game function was called on a removed boss"); return 1; }
    g_in = 1; SmGrappleTick();
    if (!g_calls) { puts("FAIL: a living boss is not read any more"); return 1; }
    puts("gone_actor: ok"); return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    c = pathlib.Path(td) / "t.c"; c.write_text(code, encoding="utf-8"); exe = pathlib.Path(td) / "t.exe"
    subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-mcx16", "-fms-extensions", "-Xclang", "-fasync-exceptions",
                    "-I", str(here.parents[1] / "common"), str(c), "-o", str(exe)], check=True)
    sys.exit(subprocess.run([str(exe)]).returncode)

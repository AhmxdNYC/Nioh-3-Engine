// #154769 fgrates::Pick - FG rendered/displayed rates. Ally FG ON at the 60 cap (performance-ally #154762): the game
// thread presents to the FG proxy (bottom hook sees 0/s), presenter 62/s, ticks 60/s, real frames ~31/s. Before the fix
// the tick rate stood in for "rendered" -> ratio 1.03 -> paused. The PC thread mode and the fallback must not change.
#include "../../perf/fgrates.h"
#include <cmath>
#include <cstdio>

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}
static bool Near(double a, double b) { return std::fabs(a - b) < 0.05; }

int main() {
    using namespace fgrates;
    // Ally, FG ON at the 60 cap, proxy counted
    In a;
    a.gameR = 0; a.fsrR = 62; a.proxyR = 31; a.hi = 62; a.lo = 62; a.chains = 1; a.tickFps = 60; a.presenterRecent = true;
    Out o = Pick(a);
    Check(o.mode == kProxy, "Ally FG ON: proxy mode");
    Check(Near(o.rendered, 31) && Near(o.displayed, 62), "Ally FG ON: 31 rendered / 62 shown");
    Check(o.active && Near(o.ratio, 2.0), "Ally FG ON: running, ratio 2.00");
    // same window without the proxy count: the old miscount (ticks as rendered) stays the fallback
    In b = a;
    b.proxyR = 0;
    o = Pick(b);
    Check(o.mode == kFallback && Near(o.rendered, 60) && !o.active, "no proxy count: old tick fallback (ratio 1.03, not running)");
    // Ally FG ON, presenter passes frames through (menu/cutscene): proxy == shown -> not running
    In c = a;
    c.fsrR = 60; c.hi = 60; c.proxyR = 60; c.wasActive = true;
    o = Pick(c);
    Check(o.mode == kProxy && !o.active && Near(o.ratio, 1.0), "Ally menu pass-through: proxy 60 = shown 60, not running");
    // hysteresis: running stays on down to 1.08x, starts only above 1.15x
    In d = a;
    d.proxyR = 55; d.hi = 62;  // 1.127x
    Check(!Pick(d).active, "1.13x from off: not started");
    d.wasActive = true;
    Check(Pick(d).active, "1.13x while running: stays running");
    // presenter gone: the proxy count alone never selects proxy mode
    In e = a;
    e.presenterRecent = false;
    Check(Pick(e).mode != kProxy, "no presenter: no proxy mode");
    // PC thread mode: game thread counted below the proxy, unchanged even if a proxy count exists
    In p;
    p.gameR = 58; p.fsrR = 116; p.proxyR = 58; p.hi = 116; p.chains = 1; p.tickFps = 60; p.presenterRecent = true;
    o = Pick(p);
    Check(o.mode == kThread && Near(o.rendered, 58) && Near(o.displayed, 116) && o.active, "PC thread mode unchanged: 58 -> 116");
    // FG off, one chain: rendered = presents, not running
    In f;
    f.gameR = 50; f.hi = 50; f.chains = 1; f.tickFps = 54.6;
    o = Pick(f);
    Check(o.mode == kFallback && Near(o.rendered, 50) && !o.active, "FG off: rendered = presents 50");
    // two chains (old Streamline path): quieter chain = rendered
    In g;
    g.gameR = 40; g.hi = 80; g.lo = 40; g.chains = 2; g.tickFps = 40;
    o = Pick(g);
    Check(Near(o.rendered, 40) && o.active, "two chains: 40 -> 80 running");
    std::printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}

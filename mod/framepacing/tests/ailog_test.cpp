// ailog_test.cpp - AiLog (GH #256, ailog_calc.h): which samples log, the line budget and the line text. No game.
#undef NDEBUG
#include <cassert>
#include <cstring>
#include "../ailog_calc.h"
#include "../tg_rates_calc.h"

static ailog::Snap S(uint32_t act, int req, uint32_t cls, float dist) {
    ailog::Snap s;
    s.ok = true; s.act = act; s.req = req; s.plan = 3; s.cls = cls; s.atk = 40; s.dist = dist;
    return s;
}

int main() {
    using namespace ailog;
    Slot sl;
    Snap a = S(0x4E2C, -1, 0x7B21, 5.0f);
    assert(Want(sl, a, 1000) == 1);                       // first sight, near
    assert(Want(sl, S(0x4E2C, -1, 0x7B21, 31.0f), 1000) == 0);  // far: never
    assert(Want(sl, S(0x4E2C, -1, 0x7B21, -1.0f), 1000) == 0);  // no player position
    Snap bad = a; bad.ok = false;
    assert(Want(sl, bad, 1000) == 0);
    sl.seen = true; sl.prev = a; sl.lastLine = 1000;
    assert(Want(sl, a, 1500) == 0);                       // same decision, < 1 s
    assert(Want(sl, a, 2000) == 2);                       // heartbeat
    assert(Want(sl, S(0x4E2D, -1, 0x7B21, 5.0f), 1100) == 1);  // action change
    assert(Want(sl, S(0x4E2C, 7, 0x7B21, 5.0f), 1100) == 1);   // request change
    assert(Want(sl, S(0x4E2C, -1, 0x732, 5.0f), 1100) == 1);   // approach class change (to closing-fast)
    // #189073: steady <-> leaving with the same decision is a counted flip, not a line
    assert(Want(sl, S(0x4E2C, -1, 0x798B, 5.0f), 1100) == 0);
    assert(IsFlip(a, S(0x4E2C, -1, 0x798B, 5.0f)) && !IsFlip(a, S(0x4E2C, -1, 0x732, 5.0f)));
    assert(!IsFlip(a, S(0x4E2D, -1, 0x798B, 5.0f)));       // action changed too: a real line
    assert(Want(sl, S(0x4E2D, -1, 0x798B, 5.0f), 1100) == 1);
    Cap cp;
    assert(cp.Take(100, 250) == 1 && cp.Take(100, 250) == 1 && cp.Take(100, 250) == 2 && cp.Take(1, 250) == 0 && cp.capped);
    Budget b;
    for (uint32_t i = 0; i < kLinesPerMin; ++i) assert(b.Take(10));
    assert(!b.Take(20) && !b.Take(30) && b.dropped == 2);
    assert(b.Take(60010));                                // next window
    char line[640];  // the size aitimer120.cpp uses (#196781)
    Step st; st.stock = 1.0f; st.real = 1.846f; st.n = 2; st.frames = 2;
    Rates r; r.fps = 65; r.tgTicks = 64; r.tgRendered = 65; r.tgCap = 0; r.tgState = 0; r.tgKnown = true;
    Snap c = S(0x4E2C, -1, 0x798B, 6.5f);
    assert(Format(line, sizeof line, 1, 0x1234567890ABull, c, -1.25f, st, r, 3) > 0);
    assert(strstr(line, "AILOG chg chr 1234567890AB act 0x4E2C req none plan 3 cls 0x798B leaving atk 40 dist 6.5 dd -1.25"));
    assert(strstr(line, "step 1.000 real 1.846 n 2 x2 |"));
    StepStats ss;
    ss.Add(1.0f); ss.Add(0.5f); ss.Add(1.0f); ss.Add(0.5f);
    ss.Fill(st);
    assert(st.count == 4 && st.min == 0.5f && st.max == 1.0f && st.mean == 0.75f);
    char line2[512];
    assert(Format(line2, sizeof line2, 1, 1, c, 0, st, r, 0) > 0);
    assert(strstr(line2, "step 1.000 real 1.846 n 2 x2 (4 steps min 0.500 max 1.000 mean 0.750) |"));
    assert(strstr(line, "fps 65 TG ticks 64/rendered 65 cap 0 st 0 (+3 lines dropped)"));
    assert(Format(line, sizeof line, 2, 1, S(0xFFFFFFFF, 12, 0x732, 1.0f), 0, Step{}, r, 0) > 0);
    assert(strstr(line, "AILOG beat") && strstr(line, "act none req 12") && strstr(line, "closing-fast"));
    assert(!strstr(line, "dropped") && !strstr(line, "flips"));
    assert(Format(line, sizeof line, 2, 1, c, 0.5f, Step{}, r, 0, 7) > 0);
    assert(strstr(line, "dd +0.50 flips 7 | step"));
    assert(!strstr(line, "| tmr"));                   // GH #244: no timer fields read = no tail
    Snap t = c; t.tm = true; t.mode = 2; t.mul = 0; t.f25f = 1; t.f3b5 = 1; t.eq = 583; t.roll = 583; t.range = 0; t.fire = 600;
    assert(Format(line, sizeof line, 2, 1, t, 0, Step{}, r, 3) > 0);
    assert(strstr(line, "(+3 lines dropped) | tmr mode 2 mul 0 f25f 1 f3b5 1 eq 583 roll 583+0 fire 600"));
    assert(!strstr(line, "c1a"));                     // cache bytes not read = no condition fields
    t.cOk = true; t.c1a = 1; t.c1b = 0; t.v1a = 1; t.v1b = 0; t.p1a = 1; t.p1b = 0;
    assert(Format(line, sizeof line, 2, 1, t, 0, Step{}, r, 3) > 0);
    assert(strstr(line, "fire 600 c1a 1 c1b 0 v 1/0 prev 1/0"));
    assert(!strstr(line, " sp "));                    // #196781: distance values not read = no sp fields
    t.spOk = true; t.d4 = 1250; t.d5 = 950; t.d6 = 1250; t.pd6 = 1262; t.off0 = 300; t.off1 = 150; t.off2 = -200;
    assert(Format(line, sizeof line, 2, 1, t, 0, Step{}, r, 3) > 0);
    assert(strstr(line, "prev 1/0 sp d4 1250 d5 950 d6 1250 pd6 1262 off 300/150/-200"));
    assert(!strstr(line, " clk "));                   // GH #333: behaviour clock not read = no clk field
    t.clk = 512;
    assert(Format(line, sizeof line, 2, 1, t, 0, Step{}, r, 3) > 0);
    assert(strstr(line, "off 300/150/-200 clk 512"));
    t.c1a = t.c1b = t.v1a = t.v1b = t.p1a = t.p1b = 255;  // worst case bytes
    t.d4 = t.d5 = t.d6 = t.pd6 = t.off0 = t.off1 = t.off2 = -2000000000;
    t.clk = 2000000000;
    t.atk = 2000000000; t.eq = -2000000000; t.roll = -2000000000; t.range = -2000000000; t.fire = -2000000000; t.dist = 123456.0f;
    {  // governor rates from EngineFix's ctx keys: all four there = shown, any missing = "TG unknown", never 0
        static int64_t have[4];
        auto get = [](const char* k, int64_t def) -> int64_t {
            const char* const n[4] = {"ef.tg.ticks_k1000", "ef.tg.rendered_k1000", "ef.tg.cap", "ef.tg.state"};
            for (int i = 0; i < 4; ++i) if (!strcmp(k, n[i])) return have[i] == N3CTX_EF_NONE ? def : have[i];
            assert(!"unexpected key");
            return def;
        };
        have[0] = 59940; have[1] = 118200; have[2] = 75; have[3] = 1;
        Rates g; g.fps = 118;
        tgrates::Read(get, g);
        assert(g.tgKnown);
        assert(Format(line, sizeof line, 1, 1, c, 0, Step{}, g, 0) > 0);
        assert(strstr(line, "| fps 118 TG ticks 60/rendered 118 cap 75 st 1"));
        for (int i = 0; i < 4; ++i) {
            const int64_t keep = have[i];
            have[i] = N3CTX_EF_NONE;
            Rates u; u.fps = 118;
            tgrates::Read(get, u);
            assert(!u.tgKnown);
            assert(Format(line, sizeof line, 1, 1, c, 0, Step{}, u, 2) > 0);
            assert(strstr(line, "| fps 118 TG unknown (+2 lines dropped)") && !strstr(line, "ticks"));
            have[i] = keep;
        }
    }
    {  // worst case: the return value (full length) proves nothing was cut (regression #193358)
        const int n = Format(line, sizeof line, 1, ~0ull, t, -99999.0f, st, r, 4000000000u, 4000000000u);
        assert(n > 0 && (size_t)n < sizeof line);
    }
    {  // GH #290: the approach-rate segment right after the step, before fps (the report keeps the first 460 chars)
        Snap ar = S(0x3EF, -1, 0x798B, 14.5f);
        Step sr;
        sr.stock = 1.0f; sr.real = 1.29f; sr.n = 2; sr.frames = 2;
        sr.rate = true; sr.len = 1.183f; sr.est = 1.29f; sr.raw = 1.183f; sr.src = 1;
        RateTrack tr;
        auto real = [](int d, int n, float len) { return len > 1.0f && (len - n > 0.02f || n - len > 0.02f) ? (int)(d / len) : d / n; };
        auto stock = [](int d, int n) { return n > 0 ? d / n : d; };
        assert(!tr.Add(4800, 1, 1.183f, 1.29f, true, real, stock));          // first step: no previous value 6
        assert(tr.Add(4791, 1, 1.183f, 1.29f, true, real, stock));           // d 9 over 1.183 -> 7, over 1.29 -> 6
        assert(tr.v == 7 && tr.was == 6 && tr.vmin == 7 && tr.vmax == 7 && tr.vn == 1);
        assert(tr.Add(4785, 1, 1.183f, 1.29f, true, real, stock) && tr.v == 5 && tr.vmin == 5 && tr.vmax == 7 && tr.vn == 2);
        tr.Fill(sr);
        char ln[900];
        assert(Format(ln, sizeof ln, 1, 1, ar, -0.07f, sr, r, 0) > 0);
        assert(strstr(ln, "n 2 x2 | rate v 5 was 4 (2 steps 5..7) len 1.183 qpc raw 1.183 est 1.290 | fps"));
        ar.thrOk = true; ar.thr0 = 26; ar.thr1 = 6; ar.thr2 = -6; ar.am = 0x18;
        assert(Format(ln, sizeof ln, 1, 1, ar, -0.07f, sr, r, 0) > 0);
        assert(strstr(ln, "| rate v 5 was 4 (2 steps 5..7) thr 26/6/-6 am 0x18 len 1.183 qpc raw"));
        tr.Reset();
        tr.Fill(sr);
        sr.src = 3;
        assert(Format(ln, sizeof ln, 1, 1, ar, 0, sr, r, 0) > 0);
        assert(strstr(ln, "| rate thr 26/6/-6 am 0x18 len 1.183 range raw 1.183 est 1.290 | fps"));
        // stock divide (Rate site not patched): v = was = d / n
        RateTrack ts;
        ts.Add(100, 2, 1.0f, 1.0f, false, real, stock);
        assert(ts.Add(91, 2, 1.0f, 1.0f, false, real, stock) && ts.v == 4 && ts.was == 4);
        assert(strcmp(SrcName(0), "game") == 0 && strcmp(SrcName(5), "cadence") == 0 && strcmp(SrcName(99), "?") == 0);
        // worst case with the rate segment still fits the 900-byte line buffer of aitimer120.cpp
        sr.v = sr.was = sr.vmin = sr.vmax = -2000000000; sr.vn = 4000000000u; sr.len = sr.raw = sr.est = 1.0e9f;
        t.thrOk = true; t.thr0 = t.thr1 = t.thr2 = -2000000000; t.am = -1;
        const int n = Format(ln, sizeof ln, 1, ~0ull, t, -99999.0f, sr, r, 4000000000u, 4000000000u);
        assert(n > 0 && (size_t)n < sizeof ln);
    }
    float p[3] = {0, 0, 0}, q[3] = {300, 400, 0};
    assert(Dist(p, q) == 5.0f);
    return 0;
}

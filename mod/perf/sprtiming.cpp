// sprtiming.cpp - see ../shared/ef/sprtiming.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include "../shared/ef/sprtiming.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"

extern "C" {
extern uint64_t spr_gfxFn, spr_ufFn, spr_slow, spr_gN, spr_gSum, spr_gMax, spr_gSlow, spr_uN, spr_uSum, spr_uMax, spr_uSlow;
}

namespace sprtiming {

Settings set;

namespace {

bool s_sprDone = false;
double g_sprTicksPerUs = 0.0;

void Load(const ef::LoadCtx& c) { set.spr = c.num(L"Patches", L"SPR", set.spr); }

// SPR (notes\stutter.md): count/time runtime graphics-PSO creates and upload-heap fallbacks. Measurement only.
void Install(const ef::InstallCtx& c) {
    s_sprDone = c.on("SPR", [&]() {
        patcher::Item* g = c.item("SPg");
        patcher::Item* u = c.item("SPu");
        const uintptr_t gf = ef::Callee(g->addr), uf = ef::Callee(u->addr);
        if (gf != g->expect || uf != u->expect) {
            PSkip_Off("EngineFix", "SPR", "SPR");  // #163749
            return false;
        }
        LARGE_INTEGER q0, q1;  // rdtsc ticks per ms
        QueryPerformanceCounter(&q0);
        const uint64_t t0 = __rdtsc();
        Sleep(20);
        QueryPerformanceCounter(&q1);
        const uint64_t t1 = __rdtsc();
        const double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)c.qpcFreq;
        const double perUs = us > 0 ? (double)(t1 - t0) / us : 0.0;
        if (perUs < 100.0 || perUs > 10000.0) { c.log("SPR: rdtsc calibration looks wrong (%.1f ticks/us)", perUs); return false; }
        g_sprTicksPerUs = perUs;
        spr_slow = (uint64_t)(perUs * 1000.0);
        spr_gfxFn = (uint64_t)gf;
        spr_ufFn = (uint64_t)uf;
        return true;
    });
}

void Tick(unsigned sec) {
    if (!s_sprDone || sec % 30) return;
    static uint64_t pgN, pgS, puN, puS, pgSl, puSl;
    const uint64_t gN = spr_gN, gS = spr_gSum, gM = spr_gMax, gSl = spr_gSlow, uN = spr_uN, uS = spr_uSum, uM = spr_uMax, uSl = spr_uSlow;
    const double t = g_sprTicksPerUs > 0 ? g_sprTicksPerUs : 1.0;
    auto avg = [&](uint64_t s, uint64_t n) { return n ? (double)s / (double)n / t : 0.0; };
    N3EngineFix_Log("stats spr: runtime gfx PSO creates %llu (+%llu in 30 s, avg %.0f us, max %.0f us, >=1 ms: %llu) | "
        "upload-heap dedicated fallbacks %llu (+%llu in 30 s, avg %.0f us, max %.0f us, >=1 ms: %llu)",
        (unsigned long long)gN, (unsigned long long)(gN - pgN), avg(gS - pgS, gN - pgN), (double)gM / t, (unsigned long long)gSl,
        (unsigned long long)uN, (unsigned long long)(uN - puN), avg(uS - puS, uN - puN), (double)uM / t, (unsigned long long)uSl);
    pgN = gN; pgS = gS; puN = uN; puS = uS; pgSl = gSl; puSl = uSl;
    (void)pgSl; (void)puSl;
}

}  // namespace

const ef::Feature kSPR = {"SPR", &Load, &Install, &Tick};

}  // namespace sprtiming

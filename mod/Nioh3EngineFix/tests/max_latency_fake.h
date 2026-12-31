// max_latency_fake.h - src/max_latency.h without a swapchain, for tests of the menu rows: the real setting, and the status the test sets.
#pragma once
#include "../src/max_latency.h"
namespace maxlatency {
inline Setting g_fake;
inline Status (*g_fakeNow)() = nullptr;
int Want() { return g_fake.want; }
void SetWant(int v) { g_fake.want = v; }
void SetIni(int v) { g_fake.SetIni(v, false); }
int Ini() { return g_fake.Ini(); }
Status Now() { return g_fakeNow ? g_fakeNow() : Status{}; }
}

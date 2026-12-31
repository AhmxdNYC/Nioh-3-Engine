// reports_client.cpp - see reports_client.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string_view>
#include "../n3engine/src/core_api.h"
#include "coremod.h"
#include "../shared/abi/reports_abi.h"
#include "reports_client.h"

namespace reports {
namespace {

// The loader starts Reports before the mods, so the first look finds it. Without it, look again at most once a second: every log
// line comes through here.
const N3ReportsApi* Api() {
    static std::atomic<const N3ReportsApi*> api{nullptr};
    static std::atomic<ULONGLONG> next{0};
    if (const N3ReportsApi* a = api.load(std::memory_order_acquire)) return a;
    const ULONGLONG now = GetTickCount64();
    if (now < next.load(std::memory_order_relaxed)) return nullptr;
    next.store(now + 1000, std::memory_order_relaxed);
    const auto* a = static_cast<const N3ReportsApi*>(N3SvcGet(CoreApi(), N3_REPORTS_SVC, 2));
    if (!N3_SVC_HAS(a, N3ReportsApi, sent_log)) return nullptr;
    api.store(a, std::memory_order_release);
    return a;
}

// Menu steps, for a report when the input ring has nothing (it records pads, hotkeys and menu choices).
struct Step { SYSTEMTIME at; char dev[8], what[16]; };
constexpr int kSteps = 200;
Step g_steps[kSteps];
int g_stepHead = 0, g_stepCount = 0;
SRWLOCK g_stepLock = SRWLOCK_INIT;

int (*g_tail)(char* dst, int cap, int maxN);  // RegisterInput

uint32_t Input(void*, char* out, uint32_t cap, uint32_t flags) {
    out[0] = 0;
    const bool crash = (flags & N3RP_WRITE_CRASH) != 0;
    int used = 0;
    // it stops at the first entry that does not fit, and that would be the newest: ask for fewer until all fit
    for (int n = crash ? 150 : 400; n > 0; n -= 50) {
        used = g_tail(out, (int)cap, n);
        if (used + 200 < (int)cap) break;
    }
    if (used > 0 || crash) return (uint32_t)used;
    AcquireSRWLockShared(&g_stepLock);
    for (int i = 0; i < g_stepCount; ++i) {
        const Step& s = g_steps[(g_stepHead - g_stepCount + i + kSteps) % kSteps];
        const int n = snprintf(out + used, cap - (size_t)used,
                               "%s{\"t\":\"%04u-%02u-%02uT%02u:%02u:%02u\",\"event\":\"menu\",\"fields\":{\"dev\":\"%s\",\"what\":\"%s\",\"edge\":\"down\"}}",
                               used ? "," : "", s.at.wYear, s.at.wMonth, s.at.wDay, s.at.wHour, s.at.wMinute, s.at.wSecond, s.dev, s.what);
        if (n < 0 || used + n >= (int)cap) { out[used] = 0; break; }
        used += n;
    }
    ReleaseSRWLockShared(&g_stepLock);
    return (uint32_t)used;
}

}  // namespace

bool Ready() { return Api() != nullptr; }

bool RegisterInput(int (*tail)(char* dst, int cap, int maxN)) {
    static bool done = false;
    if (done) return true;
    if (!tail) return false;
    const N3ReportsApi* a = Api();
    if (!a) return false;
    g_tail = tail;
    a->source_set(N3RP_SOURCE_INPUT, &Input, nullptr);
    return done = true;
}
void NoteLog(const char* mod, const char* line) { if (const N3ReportsApi* a = Api()) a->note_log(mod, line); }
void SetState(const char* key, const char* value) { if (const N3ReportsApi* a = Api()) a->state_set(key, value); }
void SetStateF(const char* key, const char* fmt, ...) {
    char v[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(v, sizeof v, fmt, ap);
    va_end(ap);
    SetState(key, v);
}
void NoteInput(const char* dev, const char* what) {
    AcquireSRWLockExclusive(&g_stepLock);
    Step& s = g_steps[g_stepHead];
    GetLocalTime(&s.at);
    snprintf(s.dev, sizeof s.dev, "%s", dev);
    snprintf(s.what, sizeof s.what, "%s", what);
    g_stepHead = (g_stepHead + 1) % kSteps;
    if (g_stepCount < kSteps) ++g_stepCount;
    ReleaseSRWLockExclusive(&g_stepLock);
}
size_t GpuRemovedText(char* out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    const N3ReportsApi* a = Api();
    return a ? a->gpu_removed_text(nullptr, out, (uint32_t)cap) : 0;
}

bool Snapshot(char* path, unsigned cap) {
    if (path && cap) path[0] = 0;
    const N3ReportsApi* a = Api();
    return a && a->snapshot(path, cap) != 0;
}
bool Send(const char* text, const char* via, uint64_t anchorMs, char* msg, size_t cap) {
    const N3ReportsApi* a = Api();
    if (!a) {
        snprintf(msg, cap, "%s", kMissing);
        return false;
    }
    const N3ReportMessage m = {sizeof m, 1, text, via, anchorMs};
    return a->send(&m, msg, (uint32_t)cap) != 0;
}
State Status(char* msg, size_t cap) {
    if (msg && cap) msg[0] = 0;
    const N3ReportsApi* a = Api();
    return a ? (State)a->status(msg, (uint32_t)cap) : State::Idle;
}
void ClearStatus() { if (const N3ReportsApi* a = Api()) a->status_clear(); }
const char* Url() {
    const N3ReportsApi* a = Api();
    return a ? a->site_url() : "";
}
bool CopyUrl() {
    const N3ReportsApi* a = Api();
    return a && a->site_copy() != 0;
}
void OpenUrl() { if (const N3ReportsApi* a = Api()) a->site_open(); }
void OpenFolder(const char* report) { if (const N3ReportsApi* a = Api()) a->folder_open(report); }
std::string SentLog() {
    const N3ReportsApi* a = Api();
    if (!a) return {};
    std::string s(1u << 20, '\0');
    s.resize(a->sent_log(&s[0], (uint32_t)s.size()));
    return s;
}

bool ShareData() {
    const N3ReportsApi* a = Api();
    return a && a->share_get() != 0;
}
void SetShareData(bool on) { if (const N3ReportsApi* a = Api()) a->share_set(on ? 1 : 0); }
static_assert(std::string_view(kPublicList) == N3_REPORTS_PUBLIC);
bool ShareAsked() {
    const N3ReportsApi* a = Api();
    return !N3_SVC_HAS(a, N3ReportsApi, reports_open) || a->share_asked() != 0;
}
bool AskShare() {
    const N3ReportsApi* a = Api();
    return N3_SVC_HAS(a, N3ReportsApi, reports_open) && a->share_ask() != 0;
}
void OpenReports() {
    const N3ReportsApi* a = Api();
    if (N3_SVC_HAS(a, N3ReportsApi, reports_open)) a->reports_open();
}

}  // namespace reports

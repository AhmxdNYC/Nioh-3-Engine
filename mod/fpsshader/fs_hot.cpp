// fs_hot.cpp - ShaderHot: twin PSOs for a live shader A/B (see fs_swap.h).
#include "fs_swap.h"
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include "../common/d3dpso.h"
#include "../n3engine/src/core_api.h"
#include "../shared/abi/pso_abi.h"
#include "../common/shader_set_name.h"

namespace fshot {
namespace {

constexpr int kMaxSets = 16;
constexpr const char* kOwner = "FpsShaders";
struct Set {
    char name[N3_SHADER_SET_NAME_MAX + 1] = {};
    volatile long on = 0;    // the tool's bind gate, read per bind
    volatile int64_t altBinds = 0;
    int onFiles = 0, offFiles = 0;
    volatile LONG twins = 0, fails = 0;
};
Set g_sets[kMaxSets];
int g_n = 0;
fsswap::StartInfo g_i;
const N3PsoApi* g_pso = nullptr;
const N3PsoSwitchApi* g_sw = nullptr;  // the sets' switches, in the same tool
fsplan::Store g_store("HOT");
std::unordered_set<const void*> g_filed;  // PSOs with a twin (each holds our reference, so an address is never reused)
SRWLOCK g_filedLock = SRWLOCK_INIT;

#define LOG(...)                                     \
    do {                                             \
        if (g_i.log) g_i.log("HOT: " __VA_ARGS__);   \
    } while (0)

bool On() { return !g_i.flag || *g_i.flag != 0; }

const fsplan::Repl* Pick(void* ctx, const psokey::BlobInfo& bi, const void*) {
    const fsplan::Repl* r = g_store.Get(bi);
    return r && static_cast<fscalc::TwinPick*>(ctx)->Take(r->hotSet, r->hotPol) ? r : nullptr;
}

void Twin(const N3PsoCall* c) {
    fsplan::Plan plan;
    fscalc::TwinPick pick;
    if (!fsplan::Build(c->kind, c->desc, g_store, &Pick, &pick, plan)) return;
    Set& s = g_sets[pick.set];
    IUnknown* base = nullptr;  // the pointer the engine binds (ID3D12PipelineState), with our own reference
    if (FAILED(static_cast<IUnknown*>(c->pso)->QueryInterface(d3dpso::kIID_Pso, reinterpret_cast<void**>(&base))) || !base) return;
    AcquireSRWLockExclusive(&g_filedLock);
    const bool fresh = g_filed.insert(base).second;
    ReleaseSRWLockExclusive(&g_filedLock);
    if (!fresh) {
        base->Release();
        return;
    }
    IUnknown* alt = nullptr;
    const HRESULT hr = g_pso->create_raw(c->kind, c->device, plan.desc, reinterpret_cast<void**>(&alt));
    if (FAILED(hr) || !alt) {
        for (int i = 0; i < plan.nUses; ++i) g_store.Disable(plan.uses[i], hr, "no twin, the game's PSO stays bound in both states");
    } else if (g_pso->bind_add(base, alt, &s.on, pick.pol, &s.altBinds)) {
        const LONG n = InterlockedIncrement(&s.twins);
        if (n <= 8) {
            char kn[40];
            psokey::KeyName(plan.uses[0], kn);
            LOG("set '%s': twin %ld ready - game PSO %p (shader %s) <-> twin %p, bound while the set is %s%s", s.name, (long)n, (void*)base,
                kn, (void*)alt, pick.pol ? "ON" : "OFF", pick.conflicts ? " (another hot set in this PSO left stock)" : "");
        }
        return;  // both references stay for the session: a command list may still use them
    } else {
        alt->Release();
    }
    InterlockedIncrement(&s.fails);
    AcquireSRWLockExclusive(&g_filedLock);
    g_filed.erase(base);
    ReleaseSRWLockExclusive(&g_filedLock);
    base->Release();
}
void OnPso(void*, const N3PsoCall* c) {
    try {
        Twin(c);
    } catch (...) {
    }
}

void IndexSet(const std::wstring& dir, int set) {
    Set& s = g_sets[set];
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        fsplan::Repl r;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !fscalc::FileKey(fd.cFileName, true, r.key, r.hotPol)) continue;
        r.path = dir + L"\\" + fd.cFileName;
        r.hotSet = set;
        const int pol = r.hotPol;
        if (const fsplan::Repl* had = g_store.Add(std::move(r))) {
            LOG("%ls: the same shader key is already in set '%s' (%ls) - ignored", fd.cFileName, g_sets[had->hotSet].name, had->path.c_str());
            continue;
        }
        ++(pol ? s.onFiles : s.offFiles);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void IndexSets(const std::wstring& folder) {
    WIN32_FIND_DATAW sd;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &sd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(sd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || sd.cFileName[0] == L'.') continue;
        if (g_n >= kMaxSets) {
            LOG("more than %d sets in %ls - '%ls' ignored", kMaxSets, folder.c_str(), sd.cFileName);
            continue;
        }
        Set& s = g_sets[g_n];
        char a[MAX_PATH];
        int k = 0;
        for (const wchar_t* c = sd.cFileName; *c && k < MAX_PATH - 1; ++c) a[k++] = *c < 0x7F ? (char)*c : '_';
        a[k] = 0;
        N3ShaderSetName(a, s.name);
        bool dup = false;
        for (int i = 0; i < g_n; ++i) dup = dup || !strcmp(g_sets[i].name, s.name);
        if (dup) {
            LOG("'%ls': another folder already is set '%s' - ignored", sd.cFileName, s.name);
            continue;
        }
        IndexSet(folder + L"\\" + sd.cFileName, g_n);
        if (!s.onFiles && !s.offFiles) {
            LOG("'%ls' holds no on_/off_ shader files - not a set", sd.cFileName);
            continue;
        }
        s.on = fscalc::HotStart(s.onFiles, s.offFiles);
        LOG("set '%s': %d file(s) (%d on_, %d off_), starts %s%s", s.name, s.onFiles + s.offFiles, s.onFiles, s.offFiles, s.on ? "ON" : "OFF",
            s.onFiles && s.offFiles ? " - WARNING: mixed on_/off_ files, each twin follows its own file's state" : "");
        ++g_n;
    } while (FindNextFileW(h, &sd));
    FindClose(h);
}

// The live switches: the Pso tool's service "psoswitch" (anybody sets them) and [Mods] FpsShaders (0 = the game's own PSOs in every set).
DWORD WINAPI Poll(void*) {
    bool routed = true;
    for (;; Sleep(100)) {
        if (On() != routed) {
            routed = !routed;
            g_pso->bind_route(kOwner, routed ? 1 : 0);
        }
        for (int i = 0; i < g_n; ++i) {
            Set& s = g_sets[i];
            const int now = g_sw ? g_sw->get(s.name) : -1;
            const long want = now < 0 ? s.on : now;
            if (want == s.on) continue;
            InterlockedExchange(&s.on, want);
            LOG("set '%s' -> %s (%ld twin(s), %ld failed; twin binds so far %lld)", s.name, want ? "ON" : "OFF", (long)s.twins, (long)s.fails,
                (long long)s.altBinds);
        }
    }
}

}  // namespace

bool Start(const fsswap::StartInfo& info, const N3PsoApi* pso) {
    g_i = info;
    g_pso = pso;
    g_store.SetLog(g_i.log);
    const std::wstring folder = fsplan::IniFolder(g_i.ini, L"ShaderHot", L"Nioh3EngineFix_hot");
    IndexSets(folder);
    if (!g_n) {
        LOG("[ShaderHot] Enabled = 1 but %ls holds no set (sub-folder with on_/off_ shader files) - ShaderHot off", folder.c_str());
        return false;
    }
    if (!g_pso->observe(20, &OnPso, nullptr, kOwner)) {
        LOG("REFUSED by the Pso tool - ShaderHot off");
        g_n = 0;
        return false;
    }
    g_pso->bind_route(kOwner, 1);
    g_sw = static_cast<const N3PsoSwitchApi*>(N3SvcGet(g_i.core, N3_PSOSWITCH_SVC, 1));
    for (int i = 0; g_sw && i < g_n; ++i) g_sw->add(g_sets[i].name, g_sets[i].on, kOwner);
    LOG("DIAGNOSTIC ON - %d shader set(s) from %ls get twin PSOs; the live switch (LiveCtl 'Hot.<set> = 0/1') picks which one is bound. "
        "A/B testing only: never play with ShaderHot on.", g_n, folder.c_str());
    if (HANDLE h = CreateThread(nullptr, 0, Poll, nullptr, 0, nullptr)) CloseHandle(h);
    return true;
}

void StatusLine(char* buf, size_t n) {
    if (!buf || !n) return;
    buf[0] = 0;
    size_t o = 0;
    for (int i = 0; i < g_n && o + 96 < n; ++i) {
        const Set& s = g_sets[i];
        const int w = snprintf(buf + o, n - o, "%s%s=%s (%ld twin(s), %ld failed, %d file(s), %lld twin binds)", i ? "; " : "", s.name,
                               s.on ? "ON" : "OFF", (long)s.twins, (long)s.fails, s.onFiles + s.offFiles, (long long)s.altBinds);
        if (w < 0 || (o += (size_t)w) >= n) break;
    }
}

}  // namespace fshot

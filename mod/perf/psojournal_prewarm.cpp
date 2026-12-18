// psojournal_prewarm.cpp - PJ boot gate + title-screen prewarm (rewrite M5 F10 split of psojournal.cpp; design:
// psojournal.h, notes\stutter.md 3.1).

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "psojournal_internal.h"

namespace pj {
namespace detail {

// ---- prewarm ---------------------------------------------------------------------------------------------------------------
struct Prewarm {
    HANDLE file = INVALID_HANDLE_VALUE;
    ID3D12Device* dev = nullptr;
    const Set* set = nullptr;
    const Set* set2 = nullptr;  // the set holding CreatePipelineState (Device2 vtable)
    ID3D12Device* dev2 = nullptr;
    std::unordered_map<Key, std::vector<uint8_t>, KeyHash> sh;  // shader blobs read so far (payload incl. key)
    std::unordered_map<Key, void*, KeyHash> rs;                // root signatures created for the prewarm (own reference)
    bool ownRs = false;                                        // the record being built uses a root signature of ours

    bool Payload(const std::unordered_map<Key, Loc, KeyHash>& idx, const Key& k, std::vector<uint8_t>& out) {
        Loc l;
        AcquireSRWLockShared(&g_idxLock);
        auto it = idx.find(k);
        const bool f = it != idx.end();
        if (f) l = it->second;
        ReleaseSRWLockShared(&g_idxLock);
        if (!f) return false;
        out.resize(l.len);
        if (!ReadAt(file, l.off, out.data(), l.len) || Hash128(out.data(), l.len).a != l.sum) return false;
        Key got;
        memcpy(&got, out.data(), 16);
        return got == k;
    }
    const std::vector<uint8_t>* Shader(const Key& k) {
        auto it = sh.find(k);
        if (it != sh.end()) return it->second.empty() ? nullptr : &it->second;
        std::vector<uint8_t>& v = sh[k];
        if (!Payload(g_fileSh, k, v)) v.clear();
        return v.empty() ? nullptr : &v;
    }
    void* RootSig(const Key& k) {
        AcquireSRWLockShared(&g_lock);  // the engine's own object for this blob (PJH holds a reference)
        auto eo = g_rsObj.find(k);
        void* eng = eo != g_rsObj.end() ? eo->second : nullptr;
        ReleaseSRWLockShared(&g_lock);
        if (eng) return eng;
        ownRs = true;
        auto it = rs.find(k);
        if (it != rs.end()) return it->second;
        void* r = nullptr;
        std::vector<uint8_t> v;
        if (Payload(g_fileRs, k, v) && v.size() > 24) {
            UINT node;
            memcpy(&node, v.data() + 16, 4);
            if (FAILED(set->rs(dev, node, v.data() + 24, v.size() - 24, kIID_RootSig, &r))) r = nullptr;
        }
        rs[k] = r;
        return r;
    }
    // 0 ok, 1 missing blob, 2 bad record
    int Build(const std::vector<uint8_t>& rec, std::vector<uint64_t>& fixed, std::vector<D3D12_INPUT_ELEMENT_DESC>& il,
              std::vector<std::string>& names, uint8_t& kind) {
        const uint8_t* p = rec.data();
        const size_t n = rec.size();
        size_t pos = 0;
        ownRs = false;
        uint8_t ver, nSh, hasIl;
        uint32_t flen, rsOff, zero;
        Key rsKey;
        if (!Get(p, n, pos, kind) || !Get(p, n, pos, ver) || !Get(p, n, pos, nSh) || !Get(p, n, pos, hasIl) ||
            !Get(p, n, pos, flen) || !Get(p, n, pos, rsOff) || !Get(p, n, pos, zero) || !Get(p, n, pos, rsKey))
            return 2;
        if (ver != 1 || kind < 1 || kind > 3 || flen % 8 || pos + flen > n || nSh > 8) return 2;
        if (kind == 1 && flen != Round8(sizeof(D3D12_GRAPHICS_PIPELINE_STATE_DESC))) return 2;
        if (kind == 2 && flen != Round8(sizeof(D3D12_COMPUTE_PIPELINE_STATE_DESC))) return 2;
        fixed.assign(flen / 8, 0);
        uint8_t* f = reinterpret_cast<uint8_t*>(fixed.data());
        memcpy(f, p + pos, flen);
        pos += flen;
        auto ptrAt = [&](uint32_t off, size_t need) { return off % 8 == 0 && off + need <= flen; };
        if (rsOff != ~0u) {
            if (!ptrAt(rsOff, 8)) return 2;
            void* r = RootSig(rsKey);
            if (!r) return 1;
            memcpy(f + rsOff, &r, 8);
        }
        for (int i = 0; i < nSh; ++i) {
            uint32_t off, len;
            Key k;
            if (!Get(p, n, pos, off) || !Get(p, n, pos, len) || !Get(p, n, pos, k) || !ptrAt(off, 16)) return 2;
            const std::vector<uint8_t>* b = Shader(k);
            if (!b || b->size() != 16 + (size_t)len) return 1;
            const D3D12_SHADER_BYTECODE bc = {b->data() + 16, len};
            memcpy(f + off, &bc, sizeof bc);
        }
        if (hasIl) {
            uint32_t off, cnt;
            if (!Get(p, n, pos, off) || !Get(p, n, pos, cnt) || !ptrAt(off, 16) || cnt > 64) return 2;
            il.resize(cnt);
            names.resize(cnt);
            for (uint32_t i = 0; i < cnt; ++i) {
                uint32_t e[6];
                uint8_t ln;
                if (pos + sizeof e > n) return 2;
                memcpy(e, p + pos, sizeof e);
                pos += sizeof e;
                if (!Get(p, n, pos, ln) || pos + ln > n) return 2;
                names[i].assign(reinterpret_cast<const char*>(p + pos), ln);
                pos += ln;
                il[i] = {nullptr, e[0], (DXGI_FORMAT)e[1], e[2], e[3], (D3D12_INPUT_CLASSIFICATION)e[4], e[5]};
            }
            for (uint32_t i = 0; i < cnt; ++i) il[i].SemanticName = names[i].c_str();
            const D3D12_INPUT_LAYOUT_DESC d = {il.data(), cnt};
            memcpy(f + off, &d, sizeof d);
        }
        return pos == n ? 0 : 2;
    }
    // keep: PJH holds the new PSO for the engine's create of the same desc (id) instead of releasing it at once
    HRESULT Create(uint8_t kind, std::vector<uint64_t>& fixed, const Key& id, bool keep) {
        void* pso = nullptr;
        HRESULT hr = E_FAIL;
        if (kind == 1) hr = set->gfx(dev, reinterpret_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(fixed.data()), kIID_Pso, &pso);
        if (kind == 2) hr = set->cs(dev, reinterpret_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(fixed.data()), kIID_Pso, &pso);
        if (kind == 3) {
            if (!set2 || !set2->stream || !dev2) return E_NOINTERFACE;
            const D3D12_PIPELINE_STATE_STREAM_DESC sd = {fixed.size() * 8, fixed.data()};
            hr = set2->stream(dev2, &sd, kIID_Pso, &pso);
        }
        if (SUCCEEDED(hr) && pso) {
            IUnknown* o = static_cast<IUnknown*>(pso);
            bool kept = false;
            if (keep && !ownRs) {
                AcquireSRWLockExclusive(&g_lock);
                auto f = g_rec.find(id);
                const bool engineHas = f != g_rec.end() && (f->second & kEngine);
                if (!engineHas && g_kept.size() < g_cfg.keepMax && g_kept.emplace(id, o).second) kept = true;
                ReleaseSRWLockExclusive(&g_lock);
                if (kept) g_keptN.fetch_add(1, std::memory_order_relaxed);
                else if (!engineHas) g_keepRefused.fetch_add(1, std::memory_order_relaxed);
            }
            if (!kept) o->Release();
        }
        return hr;
    }
};

bool TitleIdle() {
    if (!g_cfg.known || !g_cfg.base) return true;
    uintptr_t gm = 0;
    uint8_t f = 1;
    return SafeCopy(&gm, reinterpret_cast<const void*>(g_cfg.base + Grva(kGameMainPtr)), sizeof gm) && gm &&
           SafeCopy(&f, reinterpret_cast<const void*>(gm + kGm58A), 1) && f == 0;
}

void RunPrewarm() {
    Prewarm pw;
    pw.dev = static_cast<ID3D12Device*>(g_gameDev);
    pw.dev->AddRef();
    pw.set = SetOf(pw.dev);
    void* d2 = nullptr;
    if (SUCCEEDED(pw.dev->QueryInterface(kIID_Device2, &d2)) && d2) {
        pw.dev2 = static_cast<ID3D12Device*>(d2);
        pw.set2 = SetOf(d2);
        InterlockedExchangePointer(&g_gameDev2, d2);  // no reference: the device lives as long as the game renders
    }
    pw.file = CreateFileW(g_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    if (!pw.set || pw.file == INVALID_HANDLE_VALUE) {
        LOG("prewarm skipped (%s)", !pw.set ? "device vtable not hooked" : "journal not readable");
    } else {
        g_pwState = 1;
        g_pwCand = (uint32_t)g_startRecs.size();
        LOG("prewarm start: %zu journaled PSOs (title idle, quiet %d ms)", g_startRecs.size(), g_cfg.quietMs);
        const int64_t t0 = Qpc();
        std::vector<uint64_t> fixed;
        std::vector<D3D12_INPUT_ELEMENT_DESC> il;
        std::vector<std::string> names;
        for (const std::vector<uint8_t>& rec : g_startRecs) {
            while (!TitleIdle()) Sleep(100);  // a level load started: its own PSO lists come first, resume after it
            const Key id = Hash128(rec.data(), rec.size());
            bool already;
            AcquireSRWLockExclusive(&g_lock);
            uint8_t& fl = g_rec[id];
            already = (fl & kCreated) != 0;
            fl |= kCreated | kKnown;  // created by us now: also not again by a second pass
            ReleaseSRWLockExclusive(&g_lock);
            if (already) {
                ++g_pwAlready;
                continue;
            }
            uint8_t kind = 0;
            il.clear();
            names.clear();
            const int b = pw.Build(rec, fixed, il, names, kind);
            if (b) {
                ++g_pwMissing;
                continue;
            }
            const int64_t c0 = Qpc();
            const HRESULT hr = pw.Create(kind, fixed, id, g_cfg.handover != 0);
            const double ms = (double)(Qpc() - c0) * g_qpcMs;
            if (SUCCEEDED(hr)) {
                ++g_pwOk;
                g_pwMs += ms;
                if (ms > g_pwMaxMs) g_pwMaxMs = ms;
            } else {
                if (g_pwFailed++ < 8) LOG("prewarm: a journaled %s PSO was refused (hr %08lX)",
                                          kind == 1 ? "graphics" : kind == 2 ? "compute" : "stream", (unsigned long)hr);
            }
        }
        LOG("prewarm done in %.1f s: %u created (%.0f ms total, max %.1f ms), %u already created by the game, %u refused, "
            "%u with a missing/corrupt blob",
            (double)(Qpc() - t0) * g_qpcMs / 1000.0, g_pwOk.load(), g_pwMs, g_pwMaxMs, g_pwAlready.load(), g_pwFailed.load(),
            g_pwMissing.load());
    }
    for (auto& e : pw.rs)
        if (e.second) static_cast<IUnknown*>(e.second)->Release();
    if (pw.file != INVALID_HANDLE_VALUE) CloseHandle(pw.file);
    if (pw.dev2) pw.dev2->Release();
    pw.dev->Release();
    std::vector<std::vector<uint8_t>>().swap(g_startRecs);
}

// boot gate (every mode): the engine has created PSOs (its boot list), none for quietMs, and no level load is running.
// Creates before it are the boot list (made in every launch: not journaled; PL loads / stores them); creates after it are
// runtime creates (journaled; PJH).
void BootGate() {
    for (;;) {
        const int64_t last = g_lastCreate;
        if (last && (double)(Qpc() - last) * g_qpcMs >= g_cfg.quietMs && TitleIdle()) break;
        Sleep(250);
    }
    g_bootDone.store(true, std::memory_order_release);
    if (g_cfg.pl) OnBootDone();  // logs the boot list + closes / writes the library on its own thread
    else LogBoot();
}
// PL without PJ: only the gate
DWORD WINAPI GateMain(LPVOID) {
    while (!g_gameDev) Sleep(50);
    BootGate();
    return 0;
}

DWORD WINAPI PrewarmMain(LPVOID) {
    WaitForSingleObject(g_loadedEvent, INFINITE);
    BootGate();
    LOG("boot PSO list done: %llu engine creates so far (not journaled); runtime creates are journaled from now on",
        (unsigned long long)g_bootCreates.load());
    if (g_cfg.mode != 1 || g_startRecs.empty() || g_file == INVALID_HANDLE_VALUE) {
        std::vector<std::vector<uint8_t>>().swap(g_startRecs);
        g_pwState = 2;
        return 0;
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    t_depth = 1;  // our own creates are not journaled (and pass through every PJ hook)
    try {
        RunPrewarm();
    } catch (...) {
        LOG("prewarm stopped: out of memory");
    }
    g_pwState = 2;
    return 0;
}

}  // namespace detail
}  // namespace pj

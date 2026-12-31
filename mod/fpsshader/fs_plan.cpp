// fs_plan.cpp - see fs_plan.h.
#include "fs_plan.h"
#include <cstdio>
#include <cstring>
#include "../common/d3dpso.h"
#include "../shared/abi/pso_abi.h"

namespace fsplan {
namespace {

bool SafeReadBlob(const void* p, SIZE_T len, psokey::BlobInfo* out) {
    __try {
        return psokey::ParseBlob(static_cast<const uint8_t*>(p), (size_t)len, *out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadWholeFile(const std::wstring& path, std::vector<uint8_t>& out, size_t maxBytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && (uint64_t)sz.QuadPart <= maxBytes;
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size();
    }
    CloseHandle(h);
    return ok;
}

struct Builder {
    Store& store;
    PickFn pick;
    void* ctx;
    Plan& p;
    fscalc::Kinds kinds;

    const Repl* Consider(const D3D12_SHADER_BYTECODE& bc) {
        if (!bc.pShaderBytecode || bc.BytecodeLength < 32) return nullptr;
        psokey::BlobInfo bi;
        if (!SafeReadBlob(bc.pShaderBytecode, bc.BytecodeLength, &bi)) return nullptr;
        const Repl* r = pick(ctx, bi, bc.pShaderBytecode);
        kinds.Add(r ? r->info.dxil : bi.dxil);
        if (r && p.nUses < kMaxStages) p.uses[p.nUses++] = r->key;
        return r;
    }
    bool Usable() {
        if (!p.nUses) return false;
        if (!kinds.Mixed()) return true;
        for (int i = 0; i < p.nUses && store.Log(); ++i) {
            char kn[40];
            psokey::KeyName(p.uses[i], kn);
            store.Log()("%s: %s: not used in a PSO whose other stages are a different container kind (DXBC and DXIL cannot be mixed)",
                        store.Tag(), kn);
        }
        store.CountSkip();
        return false;
    }
};

bool BuildGfx(const void* d, Builder& b) {
    Plan& p = b.p;
    if (!SafeCopy(&p.gfx, d, sizeof p.gfx)) return false;
    D3D12_SHADER_BYTECODE* slots[5] = {&p.gfx.VS, &p.gfx.PS, &p.gfx.DS, &p.gfx.HS, &p.gfx.GS};
    const Repl* r[5] = {};
    for (int i = 0; i < 5; ++i) r[i] = b.Consider(*slots[i]);
    if (!b.Usable()) return false;
    for (int i = 0; i < 5; ++i)
        if (r[i]) *slots[i] = {r[i]->data.data(), r[i]->data.size()};
    p.gfx.CachedPSO = {};
    p.desc = &p.gfx;
    return true;
}

bool BuildCs(const void* d, Builder& b) {
    Plan& p = b.p;
    if (!SafeCopy(&p.cs, d, sizeof p.cs)) return false;
    const Repl* r = b.Consider(p.cs.CS);
    if (!r) return false;
    p.cs.CS = {r->data.data(), r->data.size()};
    p.cs.CachedPSO = {};
    p.desc = &p.cs;
    return true;
}

bool BuildStream(const void* d, Builder& b) {
    Plan& p = b.p;
    D3D12_PIPELINE_STATE_STREAM_DESC sd{};
    if (!SafeCopy(&sd, d, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 20))
        return false;
    p.buf.assign((sd.SizeInBytes + 7) / 8, 0);
    uint8_t* s = reinterpret_cast<uint8_t*>(p.buf.data());
    if (!SafeCopy(s, sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) return false;
    size_t offs[kMaxStages];
    const Repl* hits[kMaxStages];
    int n = 0, seen = 0;
    size_t cachedOff = SIZE_MAX, pos = 0;
    while (pos + 4 <= sd.SizeInBytes) {
        uint32_t type;
        memcpy(&type, s + pos, 4);
        size_t isz, ial;
        if (!d3dpso::InnerLayout(type, isz, ial, true)) return false;  // unknown subobject: leave this PSO alone
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        if (inner + isz > sd.SizeInBytes) return false;
        if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO) cachedOff = inner;
        if (psokey::StreamShaderType(type) && seen < kMaxStages) {
            ++seen;
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, s + inner, sizeof bc);
            if (const Repl* r = b.Consider(bc)) {
                offs[n] = inner;
                hits[n++] = r;
            }
        }
        pos = next;
    }
    if (!b.Usable()) return false;
    for (int i = 0; i < n; ++i) {
        const D3D12_SHADER_BYTECODE bc = {hits[i]->data.data(), hits[i]->data.size()};
        memcpy(s + offs[i], &bc, sizeof bc);
    }
    if (cachedOff != SIZE_MAX) memset(s + cachedOff, 0, sizeof(D3D12_CACHED_PIPELINE_STATE));
    p.stream.SizeInBytes = sd.SizeInBytes;
    p.stream.pPipelineStateSubobjectStream = s;
    p.desc = &p.stream;
    return true;
}

}  // namespace

bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const Repl* Store::Add(Repl&& r) {
    const psokey::Key k = r.key;
    const auto ins = map_.emplace(k, std::move(r));
    return ins.second ? nullptr : &ins.first->second;
}

const Repl* Store::Get(const psokey::BlobInfo& orig) {
    AcquireSRWLockShared(&lock_);
    auto it = map_.find(orig.key);
    if (it == map_.end() && orig.hasHash) it = map_.find(orig.hkey);
    if (it == map_.end()) {
        ReleaseSRWLockShared(&lock_);
        return nullptr;
    }
    Repl* r = &it->second;
    const int st = r->state;
    ReleaseSRWLockShared(&lock_);
    if (st == 1) return r;
    if (st < 0) {
        CountSkip();
        return nullptr;
    }
    std::vector<uint8_t> data;
    psokey::BlobInfo bi;
    char kn[40], why[MAX_PATH + 200] = "";
    psokey::KeyName(r->key, kn);
    if (!ReadWholeFile(r->path, data, 16u << 20))
        snprintf(why, sizeof why, "cannot read %ls", r->path.c_str());
    else if (!psokey::ParseBlob(data.data(), data.size(), bi) || bi.size != data.size())
        snprintf(why, sizeof why, "%ls is not a valid DXBC/DXIL container (or its size field != file size)", r->path.c_str());
    else if (bi.stage != orig.stage)
        snprintf(why, sizeof why, "replacement is a %s shader, the original a %s shader", psokey::StageName(bi.stage), psokey::StageName(orig.stage));
    AcquireSRWLockExclusive(&lock_);
    const bool first = r->state == 0;
    if (first) {
        if (!why[0]) {
            r->data.swap(data);
            r->info = bi;
        }
        r->state = why[0] ? -1 : 1;
    }
    const bool ready = r->state == 1;
    ReleaseSRWLockExclusive(&lock_);
    if (first && log_) {
        char rk[40];
        psokey::KeyName(bi.key, rk);
        if (ready)
            log_("%s: %s: replacement loaded (%s %s, %u bytes, new digest %s)", tag_, kn, psokey::StageName(bi.stage), bi.dxil ? "DXIL" : "DXBC",
                 bi.size, rk);
        else
            log_("%s: %s: %s - not used", tag_, kn, why);
    }
    if (!ready) CountSkip();
    return ready ? r : nullptr;
}

void Store::Disable(const psokey::Key& k, HRESULT hr, const char* then) {
    AcquireSRWLockExclusive(&lock_);
    auto it = map_.find(k);
    const bool first = it != map_.end() && it->second.state == 1;
    if (first) it->second.state = -2;
    ReleaseSRWLockExclusive(&lock_);
    if (!first || !log_) return;
    char kn[40];
    psokey::KeyName(k, kn);
    log_("%s: %s: the runtime REJECTED the PSO with this replacement (hr %08lX) - %s; key disabled for this session", tag_, kn,
         (unsigned long)hr, then);
}

bool Build(uint32_t kind, const void* gameDesc, Store& store, PickFn pick, void* ctx, Plan& p) {
    p.nUses = 0;
    p.desc = nullptr;
    Builder b{store, pick, ctx, p, {}};
    switch (kind) {
        case N3PSO_GFX: return BuildGfx(gameDesc, b);
        case N3PSO_CS: return BuildCs(gameDesc, b);
        case N3PSO_STREAM: return BuildStream(gameDesc, b);
    }
    return false;
}

std::wstring IniFolder(const std::wstring& ini, const wchar_t* sec, const wchar_t* def) {
    wchar_t folder[MAX_PATH] = {};
    GetPrivateProfileStringW(sec, L"Folder", def, folder, MAX_PATH, ini.c_str());
    std::wstring f = folder;
    const bool absolute = f.size() > 1 && (f[1] == L':' || (f[0] == L'\\' && f[1] == L'\\'));
    if (!absolute) {
        const size_t sep = ini.find_last_of(L"\\/");
        f = (sep == std::wstring::npos ? std::wstring(L".") : ini.substr(0, sep)) + L"\\" + f;
    }
    while (!f.empty() && (f.back() == L'\\' || f.back() == L'/')) f.pop_back();
    return f;
}

}  // namespace fsplan

// fs_swap.cpp - ShaderSwap: the Pso tool's rewriter (see fs_swap.h).
#include "fs_swap.h"
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/pso_abi.h"
#include "../shared/fs_ctx_keys.h"

namespace fsswap {
namespace {

StartInfo g_i;
const N3PsoApi* g_pso = nullptr;
bool g_swap = false, g_hot = false;
int g_dumpMode = 0, g_logAll = 0;
std::wstring g_folder;
uintptr_t g_exeLo = 0, g_exeHi = 0;
fsplan::Store g_store("PSOSWAP");
std::unordered_set<psokey::Key, psokey::KeyHash> g_seen;  // shaders already logged / dumped
SRWLOCK g_seenLock = SRWLOCK_INIT;
volatile LONG64 g_shaders = 0, g_exeUnique = 0, g_swapped = 0, g_blobs = 0, g_rejected = 0, g_dumped = 0;

#define LOG(...)                                         \
    do {                                                 \
        if (g_i.log) g_i.log("PSOSWAP: " __VA_ARGS__);   \
    } while (0)

bool On() { return !g_i.flag || *g_i.flag != 0; }

std::string ModuleOfAddr(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(p), &m) || !m)
        return "heap";
    char path[MAX_PATH] = {};
    GetModuleFileNameA(m, path, MAX_PATH);
    const char* s = strrchr(path, '\\');
    return s ? s + 1 : path;
}

void Dump(const psokey::BlobInfo& bi, const void* p) {
    std::vector<uint8_t> copy(bi.size);
    if (!fsplan::SafeCopy(copy.data(), p, bi.size)) return;
    const std::wstring dir = g_folder + L"\\dump";
    CreateDirectoryW(g_folder.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    char kn[40];
    psokey::KeyName(bi.key, kn);
    wchar_t name[64];
    swprintf(name, 64, L"\\%hs.%ls", kn, bi.dxil ? L"dxil" : L"dxbc");
    HANDLE h = CreateFileW((dir + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;  // already there (an earlier session) or no access
    DWORD put = 0;
    const bool ok = WriteFile(h, copy.data(), (DWORD)copy.size(), &put, nullptr) && put == copy.size();
    CloseHandle(h);
    if (ok) InterlockedIncrement64(&g_dumped);
}

void Observe(const psokey::BlobInfo& bi, const void* p) {
    InterlockedIncrement64(&g_shaders);
    const uintptr_t a = (uintptr_t)p;
    const bool inExe = a >= g_exeLo && a < g_exeHi;
    if (!inExe && !g_logAll && g_dumpMode < 2) return;
    AcquireSRWLockExclusive(&g_seenLock);
    const bool fresh = g_seen.insert(bi.key).second;
    ReleaseSRWLockExclusive(&g_seenLock);
    if (!fresh) return;
    char kn[40], hn[48] = "";
    psokey::KeyName(bi.key, kn);
    if (bi.hasHash) {
        memcpy(hn, " hash=", 6);
        psokey::KeyName(bi.hkey, hn + 6);
    }
    if (inExe) {
        InterlockedIncrement64(&g_exeUnique);
        LOG("exe %s %s %u B rva=0x%llx %s%s", psokey::StageName(bi.stage), kn, bi.size, (unsigned long long)(a - g_exeLo),
            bi.dxil ? "DXIL" : "DXBC", hn);
    } else if (g_logAll) {
        LOG("ext %s %s %u B %s %s%s", psokey::StageName(bi.stage), kn, bi.size, ModuleOfAddr(p).c_str(), bi.dxil ? "DXIL" : "DXBC", hn);
    }
    if (g_dumpMode == 2 || (g_dumpMode == 1 && inExe)) Dump(bi, p);
}

const fsplan::Repl* Pick(void*, const psokey::BlobInfo& bi, const void* bytecode) {
    Observe(bi, bytecode);
    return g_store.Get(bi);
}

thread_local fsplan::Plan t_plan;  // valid from plan() to done(): same thread, never nested (the tool's rule)

int RwPlan(void*, const N3PsoCall* c, const void** out) {
    if (!On()) return 0;
    try {
        if (!fsplan::Build(c->kind, c->desc, g_store, &Pick, nullptr, t_plan)) return 0;
    } catch (...) {
        return 0;
    }
    *out = t_plan.desc;
    return 1;
}
void RwDone(void*, const N3PsoCall*, int32_t hr) {
    if (SUCCEEDED(hr)) {
        InterlockedIncrement64(&g_swapped);
        InterlockedAdd64(&g_blobs, t_plan.nUses);
        return;
    }
    InterlockedIncrement64(&g_rejected);
    for (int i = 0; i < t_plan.nUses; ++i) g_store.Disable(t_plan.uses[i], hr, "created from the original desc");
}

int IndexFolder() {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_folder + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        fsplan::Repl r;
        int pol;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !fscalc::FileKey(fd.cFileName, false, r.key, pol)) continue;
        r.path = g_folder + L"\\" + fd.cFileName;
        if (const fsplan::Repl* had = g_store.Add(std::move(r)))
            LOG("%ls: a replacement for the same key is already indexed (%ls) - ignored", fd.cFileName, had->path.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return (int)g_store.Size();
}

void ExeRange() {
    const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    g_exeLo = reinterpret_cast<uintptr_t>(base);
    g_exeHi = g_exeLo + reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
}

const N3PsoApi* FindPso(const Nioh3CoreApi* core) {
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_get) return nullptr;
    uint32_t size = 0;
    auto* t = static_cast<const N3PsoApi*>(core->svc_get(N3_PSO_SVC, N3_PSO_VERSION, &size));
    return t && size >= sizeof(N3PsoApi) ? t : nullptr;
}

}  // namespace

void Start(const StartInfo& info) {
    g_i = info;
    const wchar_t* ini = g_i.ini.c_str();
    const bool swap = GetPrivateProfileIntW(L"ShaderSwap", L"Enabled", 0, ini) == 1;
    const bool hot = GetPrivateProfileIntW(L"ShaderHot", L"Enabled", 0, ini) == 1;
    if (!swap && !hot) return;
    g_pso = FindPso(g_i.core);
    if (!g_pso) {
        LOG("the Pso tool is not loaded (no \"pso\" service v%d): %s%s%s off this session", N3_PSO_VERSION, swap ? "ShaderSwap" : "",
            swap && hot ? " and " : "", hot ? "ShaderHot" : "");
        return;
    }
    if (swap) {
        const int dm = (int)GetPrivateProfileIntW(L"ShaderSwap", L"DumpMode", 0, ini);
        g_dumpMode = dm < 0 ? 0 : dm > 2 ? 2 : dm;
        g_logAll = GetPrivateProfileIntW(L"ShaderSwap", L"LogAll", 0, ini) != 0;
        g_folder = fsplan::IniFolder(g_i.ini, L"ShaderSwap", L"Nioh3EngineFix_shaders");
        g_store.SetLog(g_i.log);
        ExeRange();
        const int files = IndexFolder();
        const N3PsoRewriter rw = {nullptr, &RwPlan, &RwDone};
        g_swap = g_pso->rewrite(&rw, "FpsShaders") != 0;
        LOG("DumpMode=%d LogAll=%d Folder=\"%ls\": %d replacement file(s) indexed%s", g_dumpMode, g_logAll, g_folder.c_str(), files,
            g_swap ? "" : " - REFUSED by the Pso tool (another mod rewrites PSOs), ShaderSwap off");
    }
    if (hot) g_hot = fshot::Start(g_i, g_pso);
    // EngineFix's own pipeline library reads this: library loads would bypass a swap (psocfg.h PlConflict)
    if (g_i.core->ctx_set) g_i.core->ctx_set(N3CTX_FS_SWAP, g_swap ? 1 : 0);
    if ((g_swap || g_hot) && g_i.core->svc_acquire) g_i.core->svc_acquire(N3_PSO_SVC, "FpsShaders");
}

void StatusLine(char* buf, size_t n) {
    if (!buf || !n) return;
    buf[0] = 0;
    size_t o = 0;
    if (g_swap) {
        const int w = snprintf(buf, n, "shader swap: %lld PSOs swapped (%lld blobs), %lld rejected, %llu skipped, %lld shaders seen, %lld exe shaders, %lld dumped",
                               (long long)g_swapped, (long long)g_blobs, (long long)g_rejected, (unsigned long long)g_store.Skipped(),
                               (long long)g_shaders, (long long)g_exeUnique, (long long)g_dumped);
        o = w < 0 ? 0 : (size_t)w < n ? (size_t)w : n - 1;
    }
    if (g_hot && o + 32 < n) {
        o += (size_t)snprintf(buf + o, n - o, "%sshader hot: ", o ? "; " : "");
        fshot::StatusLine(buf + o, n - o);
    }
}

}  // namespace fsswap

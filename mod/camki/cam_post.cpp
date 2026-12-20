// cam_post.cpp - "Camera effects off": CamKi's own RenderConfig hook (2.0.28; was EngineFix ExtraPerf XPOST, which keeps nothing
// of it). Site, fields and rules: cam_post_calc.h. The hook goes in only once a level > 0 is wanted; level 0 is a pass-through
// that gives the engine its values back.
//
// Hook ledger: the 5-byte ApplyGraphicsSettings call is claimed in Core (hook_claim "CamKi") before it is written. EngineFix's
// RCO1 cave is the next instruction but one (site + 0x14, 6 bytes): separate ranges, so each mod owns its own patch and neither
// needs the other loaded. A refused claim (someone else owns these bytes) leaves the site alone and logs who owns it.
#include "rt.h"

#include <tlhelp32.h>

#include "../n3engine/src/core_api.h"
#include "../shared/camki_ini.h"
#include "../shared/codepatch.h"
#include "../shared/n3modules.h"
#include "../shared/pattern_skip.h"
#include "cam_post.h"
#include "cam_post_calc.h"

static const Nioh3CoreApi* g_core;
static volatile LONG g_level;      // 0..2, read by the render thread every frame
static volatile LONG g_state;      // CamPostState
static int g_scans;                // finds tried (one at the first want, one more once a player exists)
static int g_iniDone;              // the one-time copy from EngineFix ran (this process)
static campost::State g_st;        // render thread only
static volatile uint64_t g_frames;

void CamPostSetCore(const Nioh3CoreApi* core) { g_core = core; }
int CamPostLevel(void) { return (int)g_level; }
int CamPostState(void) { return (int)g_state; }

// Render thread, right after ApplyGraphicsSettings refilled S (the stub passes rsi).
extern "C" void CamPostApplyC(uint8_t* S) {
    g_frames = g_frames + 1;
    __try {
        campost::Apply(S, g_st, (int)g_level);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_level, 0);  // a bad S: stop writing (logged by the next tick)
    }
}

static void SaveLevel(int l) {
    wchar_t path[MAX_PATH], v[8];
    if (!BesideAsi(L"" CAMKI_INI_FILE, path)) return;
    swprintf_s(v, L"%d", l);
    WritePrivateProfileStringW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_POSTFX, v, path);
}

void CamPostSetLevel(int l) {
    if (l < 0) l = 0;
    if (l >= campost::kLevels) l = campost::kLevels - 1;
    const LONG old = InterlockedExchange(&g_level, l);
    SaveLevel(l);
    if (old != l) Log("POSTFX camera effects off -> %d (%s)%s", l, campost::LevelName(l), g_state == 1 ? "" : " - hook not in yet");
}

// EngineFix's [ExtraPerf] XPOST / Preset, once, while CamKi's own key is missing (the setting moved here in 2.0.28).
static int CopyFromEngineFix(void) {
    wchar_t exe[MAX_PATH], ef[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t* slash = n && n < MAX_PATH ? wcsrchr(exe, L'\\') : nullptr;
    if (slash) slash[1] = 0;
    if (!N3ModIniW(L"Nioh3EngineFix", slash ? exe : L"", ef, MAX_PATH)) return 0;
    const int preset = (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", -1, ef);
    const int xpost = (int)GetPrivateProfileIntW(L"ExtraPerf", L"XPOST", -1, ef);
    const int l = campost::FromEngineFix(preset, xpost);
    Log("POSTFX: %ls not set yet: copied %d from EngineFix's ini (XPOST %d, Preset %d)", L"" CAMKI_KEY_POSTFX, l, xpost, preset);
    return l;
}

static void ReadLevel(void) {
    wchar_t path[MAX_PATH];
    if (!BesideAsi(L"" CAMKI_INI_FILE, path)) return;
    int l = (int)GetPrivateProfileIntW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_POSTFX, -1, path);
    if (l < 0 && !g_iniDone) {
        l = CopyFromEngineFix();
        SaveLevel(l);
    }
    g_iniDone = 1;
    if (l < 0 || l >= campost::kLevels) l = 0;
    const LONG old = InterlockedExchange(&g_level, l);
    if (old != l) Log("POSTFX camera effects off = %d (%s)", l, campost::LevelName(l));
}

// The one unique match in the game's executable sections; 0 = none (or more than one).
static uint8_t* FindSite(uint64_t base, uint64_t* imageEnd) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    uint8_t* found = nullptr;
    int hits = 0;
    *imageEnd = base + nt->OptionalHeader.SizeOfImage;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t* p = (const uint8_t*)(base + sec[i].VirtualAddress);
        const size_t len = sec[i].Misc.VirtualSize;
        const ptrdiff_t at = campost::FindUnique(p, len);
        if (at == -2) return nullptr;
        if (at >= 0) {
            found = (uint8_t*)p + at;
            ++hits;
        }
    }
    return hits == 1 ? found : nullptr;
}

static int Claim(uintptr_t site, uint32_t len) {
    if (!g_core || !NIOH3_CORE_HAS_V4(g_core) || !g_core->hook_claim) return 1;  // no ledger on this install: nobody else asks either
    if (g_core->hook_claim(site, len, "CamKi")) return 1;
    const char* owner = g_core->hook_owner ? g_core->hook_owner(site) : nullptr;
    Log("POSTFX: ApplyGraphicsSettings call +%llX is owned by %s - not hooked", (unsigned long long)site, owner ? owner : "another mod");
    return 0;
}

static void Install(uint64_t base) {
    uint64_t end = 0;
    uint8_t* hit = FindSite(base, &end);
    if (!hit) return;
    uint8_t* call = hit + campost::kCallOff;
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    const uint64_t orig = (uint64_t)(call + 5) + (int64_t)rel;
    if (call[0] != 0xE8 || orig < base || orig >= end) {  // someone else's rel32 already points out of the game: do not chain blind
        Log("POSTFX: ApplyGraphicsSettings call +%llX is not the game's (target %llX) - not hooked", (unsigned long long)(call - base),
            (unsigned long long)orig);
        InterlockedExchange(&g_state, -1);
        return;
    }
    if (!Claim((uintptr_t)call, (uint32_t)campost::kCallLen)) {
        InterlockedExchange(&g_state, -1);
        return;
    }
    uint8_t* stub = codepatch::AllocNear((uintptr_t)base, (uintptr_t)end, 64);
    if (!stub) {
        Log("POSTFX: no stub memory within rel32 reach - not hooked");
        InterlockedExchange(&g_state, -1);
        return;
    }
    // sub rsp,28h; mov rax,orig; call rax; mov [rsp+20h],rax; mov rcx,rsi; mov rax,CamPostApplyC; call rax; mov rax,[rsp+20h];
    // add rsp,28h; ret. Entry rsp = 8 mod 16, so the calls see 0 mod 16 and their own 20h shadow space; rcx/rdx/r8/r9 reach the
    // game function untouched (it takes no stack arguments: app, -, r12). rsi (S) is callee-saved across it.
    const uint64_t fn = (uint64_t)&CamPostApplyC;
    int n = 0;
    const uint8_t a[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8};
    memcpy(stub + n, a, sizeof a); n += (int)sizeof a;
    memcpy(stub + n, &orig, 8); n += 8;
    const uint8_t b[] = {0xFF, 0xD0, 0x48, 0x89, 0x44, 0x24, 0x20, 0x48, 0x8B, 0xCE, 0x48, 0xB8};
    memcpy(stub + n, b, sizeof b); n += (int)sizeof b;
    memcpy(stub + n, &fn, 8); n += 8;
    const uint8_t c[] = {0xFF, 0xD0, 0x48, 0x8B, 0x44, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x28, 0xC3};
    memcpy(stub + n, c, sizeof c); n += (int)sizeof c;
    FlushInstructionCache(GetCurrentProcess(), stub, (SIZE_T)n);
    uint8_t now[5];
    now[0] = 0xE8;
    const int32_t nrel = (int32_t)((int64_t)(uint64_t)stub - (int64_t)(uint64_t)(call + 5));
    memcpy(now + 1, &nrel, 4);
    if (!codepatch::Patch(call, now, sizeof now)) {
        Log("POSTFX: could not write the call at +%llX - not hooked", (unsigned long long)(call - base));
        InterlockedExchange(&g_state, -1);
        return;
    }
    InterlockedExchange(&g_state, 1);
    Log("POSTFX installed: ApplyGraphicsSettings call +%llX -> stub %p (game %llX), level %d (%s)", (unsigned long long)(call - base),
        (void*)stub, (unsigned long long)(orig - base), (int)g_level, campost::LevelName((int)g_level));
}

void CamPostTick(uint64_t base, int playerSeen) {
    ReadLevel();
    if (!base || g_state != 0 || g_level == 0) return;
    if (g_scans >= 2 || (g_scans == 1 && !playerSeen)) return;  // the first try at once, the last once the code is surely decrypted
    ++g_scans;
    Install(base);
    if (g_state == 0 && g_scans >= 2) {
        Log("POSTFX: ApplyGraphicsSettings pattern not found (or not unique) on this game version - camera effects off unavailable");
        PSkip_Off("CamKiProbe", "POSTFX", nullptr);
        InterlockedExchange(&g_state, -1);
    }
}

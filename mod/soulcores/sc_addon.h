// sc_addon.h - Nioh3SoulCores: the declarations the soul core form code uses (tools plan S25).
// The form hooks, their sites, the overlay and the F2 / F3 / F4 keys moved here from Boss Rematch. They keep their old namespaces
// (addon::bosslog, addon::rematch) so the moved text is unchanged; this DLL has its own copies of the few helpers they call
// (sc_base.cpp: log, ini, memory; sc_sites.cpp: site table; sc_hooks.cpp: entry thunks). Boss Rematch's files are not compiled here.
// C++ side only: uses shared/gamerva.h (the C++ Grva with this DLL's own sc_rvas_gen.h), never common/gamerva.h.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/n3modules.h"
#include "../shared/pattern_skip.h"

namespace addon {

// ---- log (Nioh3SoulCores.log), ini (Nioh3SoulCores.ini beside the DLL) - sc_base.cpp ----
void Log(const char* fmt, ...);
const wchar_t* IniPath();
const wchar_t* ModDir();  // with trailing backslash
int IniInt(const wchar_t* sec, const wchar_t* key, int def);

// ---- SEH-guarded memory access (POD only) ----
template <class T>
inline bool Rd(uint64_t a, T& v) {
    if (a < 0x10000) return false;
    __try {
        v = *(const volatile T*)a;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Copy(void* dst, uint64_t src, size_t n);
bool WrU32(uint64_t a, uint32_t v);
bool WrBytes(uint64_t a, const void* src, size_t n);  // VirtualProtect if needed, restores the protection
void Hex(char* out, size_t cap, uint64_t addr, size_t len);

// ---- the game image (sc_base.cpp ScImageInit) ----
struct Image {
    uintptr_t base = 0, end = 0;
    uint32_t timestamp = 0, sizeOfImage = 0;
    bool knownBuild = false;
    bool dlc2 = false;
};
extern Image g_img;
// game address of rva = Grva(v2.02 rva); 0 when the pattern did not resolve on this build (Rd / Copy reject 0)
inline uint64_t GameAt(uint32_t rva) { return rva ? g_img.base + rva : 0; }
// Build-aware struct layout helpers (v2.02 vs DLC2), the ones the form code reads (same values as Boss Rematch's addon.h)
inline bool IsDlc2() { return g_img.dlc2; }
inline uint32_t ActorHiOff(uint32_t v202Off) { return v202Off + (g_img.dlc2 ? 0x10u : 0u); }
inline uint32_t Actor8E4Off() { return g_img.dlc2 ? 0x8F8u : 0x8E4u; }
inline uint32_t Actor9D4Off() { return g_img.dlc2 ? 0x9E5u : 0x9D4u; }
inline uint32_t OrbFxOff() { return g_img.dlc2 ? 0x654u : 0x644u; }
inline uint32_t ActCtrlIframeOff() { return g_img.dlc2 ? 0xEA4u : 0xEA0u; }

// ---- sites (sc_sites.cpp, table sc_sites_gen.h) ----
uintptr_t Site(const char* name);  // resolved address (0 = not resolved); globals return the variable's address
bool GroupOk(const char* group, const char** why = nullptr);
void ResolveAll();
codeready::Result WaitDecrypted(uint32_t giveUpMs = codeready::kGiveUpMs);  // until the game code is decrypted; before ResolveAll
int SiteIndex(const char* name);
bool SiteHookedByOther(int i);

// ---- hooks (sc_hooks.cpp). Every patch claims its bytes in the Core ledger first (hook_claim); a refused claim = no patch. ----
using Handler = void (*)(uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, const uint64_t* sp);
void OnEntry(const char* site, Handler h);
bool InstallGroup(const char* group, const char** why);
bool InstallCallRetargetAt(uint8_t* p, const char* site, void* fn, void** orig, const char** why);
// E8 call site: while *cell != 0 the call returns *cell (one shot: cell cleared, ++*hits) instead of calling the callee
bool InstallCallKeyOverride(uint8_t* p, const char* site, volatile uint64_t* cell, volatile LONG* hits, const char** why);
// 1 = this DLL may patch [site, site+len) (Core v4 hook_claim, or no v4 Core: nobody else asks either); 0 = another owner holds it
int HookClaim(uintptr_t site, uint32_t len, const char* what);
// the Soul Cores mod flag (Core v3+ mod_flag("SoulCores")); hooks pass straight through while it is 0
bool ModOn();

namespace bosslog {
void TenshinReq();
void TenshinMove(uint32_t v);
void TenshinSetForm(uint32_t v);
void TenshinLoad(uint32_t form, char* out, size_t n);
void TenshinPreload(uint32_t id, bool request, char* out, size_t n);
void TenshinSlots(uint64_t ext, char* out, size_t n);
void TenshinBody(int m);
void TenshinForm(uint32_t v);
void TenshinGo();
bool FormKeyInstall();                         // [Spirit] FormKey: spirit-spawn + input-state hooks and the 0x11793D0 key override (idempotent)
void FormKeyCmd(const char* line, char* reply, size_t n);
void FormKeySealNote(uint64_t chr, uint32_t motion, float dist);
void FormKeySealDesc(uint32_t id);
double SoulTune(int which, int dir, bool* live);
int SealBodyOpacityMenu(int dir);
int FormCoreDiffer();
void FormCoreReset();
bool SoulCoreForms(bool* hooked);
const char* SoulCoreFormsWhy();  // why no soul core can transform (short, for a row); nullptr = they can
bool SoulCoreFormsSet(int dir, bool* formUp);
bool SecondPressOn();  // [SecondPress] On
void SecondPressSet(bool on);
int SecondPressTest(int mode, bool allowed, char* out, size_t cap);  // the check over all cores: one use, 0 no press, 1 Samurai, 2 Ninja
int FormCoreChrOf(const uint16_t* items, int n, uint32_t* chr);
int FormCoreSeen(uint32_t* ids, int* dirs, int max);
bool FormCoreTransforms(uint32_t id);
bool FormCoreToggle(uint32_t id);
bool FormCorePendingTransforms(int dir);
bool FormCorePendingSet(int dir, bool transforms);
int FormCoreMapCopy(uint16_t* items, uint32_t* chrs, int cap);
int FormCoreCallGet(uint32_t id);
int FormCoreCallSet(uint32_t id, int call);
bool FormCoreEquippedIds(uint32_t out[2]);
int SurveyCoreRecord(unsigned item, uint32_t* count, int* total);
int SurveyCoreRecordList(char* out, int cap);
bool FormCoreMoved(uint32_t id);
int ScActorIs(uint64_t chr);
}  // namespace bosslog
namespace fight {
double Now();
}
namespace rematch {
// the soul core pipe commands (sc_commands.cpp): spirit ..., tenshin ...; any other line answers "error"
void Command(const char* line, char* reply, size_t n);
void SpiritSpawnNote(uint64_t state, uint32_t motion);  // #54000: MotionReq from 65ADA6 (chr spawn 65A8A8)
}  // namespace rematch


}  // namespace addon

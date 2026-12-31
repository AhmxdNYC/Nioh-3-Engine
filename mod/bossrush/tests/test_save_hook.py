"""The hooks on the game's save writers (bossrush/one/save_hook.h, PrepareResumeHold in rm_attempt.cpp), on a made-up exe in memory. The real installer
runs with the real save functions of Boss Rush; the other mods hook as the Trips tool (HcChainCall) and the TestKit (its own jump over the call) do.
  * both orders: every save runs through both, both holds work, and with nobody holding it is written once
  * switched on in the middle of a session: the game saves on another thread the whole time, no save is lost and none goes nowhere
  * taken out again: in both orders, and only what is still ours
  * anything not as expected: no match may start, and not one byte of the game has changed
No game code runs and no save is touched.   py -I mod/bossrush/tests/test_save_hook.py"""
from pathlib import Path
import subprocess
import sys
import tempfile
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import pick  # noqa: E402

CODE = r'''
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
static int g_breakAt = -1, g_steps = 0;  // g_steps: hooks the installer went on to write
static void Break(int i);
#define SAVEHOOK_STEP(i) Break(i)
#include "bossrush/one/common/addon.h"
#include "bossrush/one/common/sites_gen.h"
namespace addon {
Image g_img;
static std::string g_log;
void Log(const char* f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_log += b; g_log += '\n'; }
bool Copy(void* d, uint64_t s, size_t n) { memcpy(d, (const void*)s, n); return true; }
unsigned SiteHead(int i, const char** p, unsigned* o) { *p = sites::kDefs[i].pattern; *o = 0; return sites::kDefs[i].head; }
int SiteIndex(const char* name) { for (int i = 0; i < sites::kCount; ++i) if (!strcmp(sites::kDefs[i].name, name)) return i; return -1; }
bool GroupOk(const char*, const char**) { return true; }
static const char* g_gone = "";
enum : uint32_t { SAVE = 0x2000, SAVEFN = 0x2100, B1 = 0x2200, B2 = 0x2300, WRITER = 0x2400, ROLLFN = 0x2500, REST = 0x2600, R1 = 0x2700, R2 = 0x2800, RCALL = 0x2900, SPARE = 0x2A00, SIZE = 0x4000 };
uintptr_t Site(const char* n) {
    if (!strcmp(n, g_gone)) return 0;
    const struct { const char* n; uint32_t at; } k[] = {{"fn:SaveFileWriteAtomic", SAVEFN}, {"call:SaveFileWriteAtomic", SAVE}, {"call:BackupBinWrite", B1}, {"call:BackupBinWrite2", B2}};
    for (auto& s : k) if (!strcmp(s.n, n)) return g_img.base + s.at;
    return 0;
}
}  // namespace addon
#include "bossrush/one/hooks.cpp"
#include "bossrush/one/save_hook.h"
#include "common/writer_calls.h"
#include "common/trip_save.h"
namespace addon {
uint32_t Grva(uint32_t) { return 0; }
std::atomic<bool> g_skip{false};
bool ResumeSkipNow() { return g_skip; }
struct { std::atomic<int> skipped{0}, entered{0}; } g_resume;
@PROD@
static int g_checks, g_bad;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t* g_exe; static bool g_newer;
static void Code(uint32_t at, const char* pat) { WcPat p; WcParse(pat, &p); memcpy(g_exe + at, p.b, p.n); }
static void To(uint32_t at, uint32_t n, uintptr_t to) { const int32_t r = (int32_t)(to - ((uintptr_t)g_exe + at + n + 4)); memcpy(g_exe + at + n, &r, 4); }
static void Jump(uint8_t* at, void* fn) { const uint8_t j[6] = {0xFF, 0x25}; memcpy(at, j, 6); memcpy(at + 6, &fn, 8); }
// ---- the game: what stands behind the calls
std::atomic<int> disk{0}, bak{0}, roll{0}, rest{0};
uint8_t DiskSave(void*, void*, void*, uint32_t, uint32_t* e) { *e = 0; ++disk; return 1; }
uint8_t DiskBak(void*, void*, void*, uint32_t) { ++bak; return 1; }
uint8_t DiskRoll(void*, void*, void*, uint32_t) { ++roll; return 1; }
uint8_t DiskRest(void*, void*, void*, uint32_t) { ++rest; return 1; }
static const uint32_t kAt[6] = {SAVE, B1, B2, R1, R2, RCALL};
static int Calls() { return g_newer ? 6 : 3; }
static void Game(bool newer) {
    if (!g_exe) g_exe = (uint8_t*)VirtualAlloc(nullptr, SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    DWORD old; VirtualProtect(g_exe, SIZE, PAGE_EXECUTE_READWRITE, &old);
    memset(g_exe, 0xCC, SIZE); memset(g_exe, 0, 0x1000);
    ((IMAGE_DOS_HEADER*)g_exe)->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(g_exe + 0x80);
    nt->FileHeader.NumberOfSections = 1; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader; nt->OptionalHeader.SizeOfImage = SIZE;
    auto* s = IMAGE_FIRST_SECTION(nt); s->VirtualAddress = 0x1000; s->Misc.VirtualSize = SIZE - 0x1000; s->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    auto call = [](uint32_t at, uint32_t to) { g_exe[at] = 0xE8; To(at, 1, (uintptr_t)g_exe + to); };
    Jump(g_exe + SAVEFN, (void*)&DiskSave); call(SAVE, SAVEFN);
    Code(WRITER, newer ? WC_WRITER_3 : WC_WRITER_2); call(B1, WRITER); call(B2, WRITER);
    if (newer) { Code(ROLLFN, WC_ROLL_FN); Code(REST, WC_RESTORE_FN); Code(R1, WC_ROLL_CALL); To(R1, 1, (uintptr_t)g_exe + ROLLFN); Code(R2, WC_ROLL_CALL); To(R2, 1, (uintptr_t)g_exe + ROLLFN); Code(RCALL, WC_RESTORE_CALL); To(RCALL, 1, (uintptr_t)g_exe + REST); }
    VirtualProtect(g_exe, SIZE, PAGE_EXECUTE_READ, &old);
    g_img.base = (uintptr_t)g_exe; g_img.end = g_img.base + SIZE;
    g_newer = newer; g_breakAt = -1; g_gone = ""; g_skip = false; g_saveHeld = false; g_holdOk = false; g_used = 0; g_writers = SwWriters{}; g_log.clear(); g_autoSave = nullptr;
    g_saveWrite = nullptr; g_restoreBackup = nullptr; for (int i = 0; i < 2; ++i) g_backupWrite[i] = g_rollingBackup[i] = nullptr;
    disk = bak = roll = rest = 0;
}
static uintptr_t Leads(int i) { return HcRel32Dest(g_exe + kAt[i], g_exe + kAt[i]); }
static void Poke(uint32_t at, const void* b, size_t n) { DWORD old; VirtualProtect(g_exe, SIZE, PAGE_EXECUTE_READWRITE, &old); memcpy(g_exe + at, b, n); VirtualProtect(g_exe, SIZE, old, &old); }
static void PokeTo(uint32_t at, uint8_t op, uintptr_t to) { uint8_t b[5] = {op}; const int32_t r = (int32_t)(to - ((uintptr_t)g_exe + at + 5)); memcpy(b + 1, &r, 4); Poke(at, b, 5); }
// what the game's own functions would do is not made up here (only their first bytes are): a hook that calls on one of them is given this instead
static uintptr_t Real(uintptr_t to, int i) { return i && to >= g_img.base && to < g_img.end ? (uintptr_t)(i < 3 ? (void*)&DiskBak : i < 5 ? (void*)&DiskRoll : (void*)&DiskRest) : to; }
static void OursReal() { for (int i = 0; i < 2; ++i) { g_backupWrite[i] = (BackupWriteFn)Real((uintptr_t)g_backupWrite[i], 1 + i); g_rollingBackup[i] = (BackupWriteFn)Real((uintptr_t)g_rollingBackup[i], 3 + i); } g_restoreBackup = (BackupWriteFn)Real((uintptr_t)g_restoreBackup, 5); }
// ---- the other mod
static std::atomic<bool> t_hold{false}; static std::atomic<int> t_seen{0}; static uintptr_t t_prev[6]; static uint8_t* t_page; static uint8_t t_was[6][5];
uint8_t TSave(void* a, void* b, void* c, uint32_t n, uint32_t* e) { ++t_seen; if (t_hold) { *e = 0; return 1; } return ((SaveWriteFn)t_prev[0])(a, b, c, n, e); }
template <int I> uint8_t TBack(void* a, void* b, void* c, uint32_t n) { ++t_seen; if (t_hold && I > 2) return I != 5; return ((BackupWriteFn)Real(t_prev[I], I))(a, b, c, n); }
static void* const kT[6] = {(void*)&TSave, (void*)&TBack<1>, (void*)&TBack<2>, (void*)&TBack<3>, (void*)&TBack<4>, (void*)&TBack<5>};
static void Other(bool testkit) {
    if (!t_page) t_page = HcNearPage(g_exe, 0x1000);
    for (int i = 0; i < Calls(); ++i) {
        uint8_t* const at = g_exe + kAt[i]; uint8_t* const stub = t_page + i * 16; uintptr_t p = 0;
        Jump(stub, kT[i]); memcpy(t_was[i], at, 5);
        if (testkit) { t_prev[i] = Leads(i); PokeTo(kAt[i], 0xE8, (uintptr_t)stub); }
        else CHECK(HcChainCall(at, (uintptr_t)stub, [](void* s, uintptr_t to) { *(uintptr_t*)s = to; }, &t_prev[i], &p) == HC_OK);
    }
}
static int OtherOut() {  // puts back what it found, where its own jump still stands
    int left = 0;
    for (int i = 0; i < Calls(); ++i) { uint8_t ours[5]; HcRel32(g_exe + kAt[i], (uintptr_t)(t_page + i * 16), 0xE8, ours); if (HcSwap(g_exe + kAt[i], ours, t_was[i], 5) != HC_OK) ++left; }
    return left;
}
static savehook::Call g_calls[6]; static void* g_found[6];  // what the installer found there
static int OursOut() {  // our hooks out: the same rows the installer made
    for (int i = 0; i < Calls(); ++i) g_calls[i] = {g_exe + kAt[i], 0, g_thunks + i * 16, &g_found[i], "", true};
    return savehook::Remove(g_calls, Calls());
}
static bool OnTop(int i) { return Leads(i) == (uintptr_t)(g_thunks + i * 16); }
// ---- the game saves once, everything
static int One() {
    uint32_t e = 9; const int n = disk; CHECK(((SaveWriteFn)Leads(0))(0, 0, 0, 1, &e) == 1 && !e); return disk - n;
}
static void Round(bool ours, bool other, const char* what) {  // each hold alone, both, none
    const int bad = g_bad;
    for (int h = 0; h < 4; ++h) {
        const bool a = ours && (h & 1), b = other && (h & 2); g_skip = (h & 1) != 0; t_hold = (h & 2) != 0;
        const int seen = t_seen, began = g_writers.begun; int k = 0;
        CHECK(One() == !(a || b)); CHECK(!other || t_seen > seen || a); CHECK(!ours || a || b || g_writers.begun == began + 1);
        if (!g_newer) continue;
        k = roll; for (int i = 3; i < 5; ++i) if (!(Leads(i) >= g_img.base && Leads(i) < g_img.end)) CHECK(((BackupWriteFn)Leads(i))(0, 0, 0, 0) == 1); if (ours || other) CHECK(roll - k == (a || b ? 0 : 2));
        k = rest; if (ours || other) { CHECK(((BackupWriteFn)Leads(5))(0, 0, 0, 0) == !(a || b)); CHECK(rest - k == !(a || b)); }
    }
    g_skip = t_hold = false;
    for (int i = 1; i < 3 && (ours || other); ++i) { const int k = bak; g_skip = t_hold = true; CHECK(((BackupWriteFn)Leads(i))(0, 0, 0, 0) == 1 && bak == k + 1); g_skip = t_hold = false; }  // BACKUP.BIN at a load is never held
    if (g_bad != bad) printf("  in: %s, %s game\n", what, g_newer ? "3.00" : "2.02");
}
static void Install() {
    PrepareResumeHold();
    void* const p[6] = {(void*)g_saveWrite, (void*)g_backupWrite[0], (void*)g_backupWrite[1], (void*)g_rollingBackup[0], (void*)g_rollingBackup[1], (void*)g_restoreBackup}; memcpy(g_found, p, sizeof p);
}
static void Prepare() { Install(); OursReal(); }
static uint8_t g_before[SIZE];
static void Refuses(const char* what) {  // no match may start, the game is untouched, and a save still arrives
    memcpy(g_before, g_exe, SIZE); g_steps = 0; PrepareResumeHold(); const bool ok = !g_holdOk && !g_steps && !memcmp(g_before, g_exe, SIZE) && g_log.find("did not install") != std::string::npos;
    ++g_checks; if (!ok) { ++g_bad; printf("FAIL not refused, or the game was changed: %s (%s game)\n%s", what, g_newer ? "3.00" : "2.02", g_log.c_str()); }
}
static void Orders() {
    static uint8_t clean[SIZE]; memcpy(clean, g_exe, SIZE); const bool nw = g_newer;
    Prepare(); CHECK(g_holdOk); for (int i = 0; i < Calls(); ++i) CHECK(OnTop(i)); Round(true, false, "Boss Rush alone");
    CHECK(OursOut() == 0 && !memcmp(clean, g_exe, SIZE));
    for (int tk = 0; tk < 2; ++tk) {
        Game(nw); Prepare(); Other(tk != 0); CHECK(g_holdOk); Round(true, true, "Boss Rush first");
        CHECK(OursOut() == Calls()); Round(true, true, "Boss Rush first, it could not be taken out from under the other");
        CHECK(OtherOut() == 0); for (int i = 0; i < Calls(); ++i) CHECK(OnTop(i)); Round(true, false, "the other gone again");
        CHECK(OursOut() == 0 && !memcmp(clean, g_exe, SIZE)); CHECK(One() == 1);
        Game(nw); Other(tk != 0); Prepare(); CHECK(g_holdOk && g_log.find("another mod's hook") != std::string::npos); for (int i = 0; i < Calls(); ++i) CHECK(OnTop(i)); Round(true, true, "the other first");
        CHECK(OtherOut() == Calls()); Round(true, true, "the other could not be taken out from under Boss Rush");
        CHECK(OursOut() == 0); for (int i = 0; i < Calls(); ++i) CHECK(Leads(i) == (uintptr_t)(t_page + i * 16)); Round(false, true, "Boss Rush gone again");
        CHECK(OtherOut() == 0 && !memcmp(clean, g_exe, SIZE)); CHECK(One() == 1);
    }
}
static void Wrong() {
    const bool nw = g_newer; const uint8_t nop[5] = {0x90, 0x90, 0x90, 0x90, 0x90}; uint8_t* const heap = (uint8_t*)HcNearPage(g_exe, 0x1000); DWORD old;
#define NO(what, ...) do { for (int o = 0; o < 2; ++o) { Game(nw); if (o) Other(false); __VA_ARGS__; Refuses(what); g_skip = false; } } while (0)
    for (const char* n : {"fn:SaveFileWriteAtomic", "call:SaveFileWriteAtomic", "call:BackupBinWrite", "call:BackupBinWrite2"}) NO(n, g_gone = n);
    for (int i = 0; i < Calls(); ++i) { NO("a call is none", Poke(kAt[i], nop, 5)); NO("a call leads to another function of the game", PokeTo(kAt[i], 0xE8, g_img.base + SPARE)); }
    NO("one more call of the save writer", PokeTo(SPARE, 0xE8, g_img.base + SAVEFN)); NO("a jump to the save writer", PokeTo(SPARE, 0xE9, g_img.base + SAVEFN));
    NO("one more call of the backup writer", PokeTo(SPARE, 0xE8, g_img.base + WRITER));
    for (int i = 0; i < Calls(); ++i) {
        VirtualProtect(heap, 0x1000, PAGE_READWRITE, &old); NO("a hook that is no code", PokeTo(kAt[i], 0xE8, (uintptr_t)heap));
        VirtualProtect(heap, 0x1000, PAGE_NOACCESS, &old); NO("a hook that leads nowhere", PokeTo(kAt[i], 0xE8, (uintptr_t)heap));
    }
    NO("no room for the hooks", g_used = kPage);
    NO("room for some of the hooks only", g_used = kPage - 32);
    // the game changes between the check and the last hook: the hooks before it are taken out again
    for (int i = 0; i < Calls(); ++i) for (int o = 0; o < 2; ++o) {
        Game(nw); if (o) Other(false); static uint8_t was[SIZE]; memcpy(was, g_exe, SIZE); memset(was + kAt[i], 0x90, 5); g_breakAt = i; Prepare(); g_breakAt = -1;
        CHECK(!g_holdOk && !memcmp(was, g_exe, SIZE)); if (i) CHECK(One() == 1);
    }
}
static std::atomic<bool> g_stop{false}; static std::atomic<long> g_asked{0}, g_lost{0};
static void MidSession() {  // sub rsp,38h ; mov rax,[rsp+60h] ; mov [rsp+20h],rax ; call ; add rsp,38h ; ret around the call: the game's own caller
    for (int first = 0; first < 2; ++first) {
        Game(g_newer);
        const uint8_t head[14] = {0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x44, 0x24, 0x60, 0x48, 0x89, 0x44, 0x24, 0x20}; const uint8_t tail[5] = {0x48, 0x83, 0xC4, 0x38, 0xC3};
        Poke(SAVE - 14, head, 14); Poke(SAVE + 5, tail, 5); if (first) Other(false);
        g_stop = false; g_asked = g_lost = 0; const int d0 = disk; HANDLE t[2];
        for (auto& h : t) h = CreateThread(0, 0, [](void*) -> DWORD { while (!g_stop) { uint32_t e = 9; if (((SaveWriteFn)(g_exe + SAVE - 14))(0, 0, 0, 1, &e) != 1 || e) ++g_lost; ++g_asked; } return 0; }, 0, 0, 0);
        while (g_asked < 1000) Sleep(0);
        for (int k = 0; k < 200; ++k) { g_used = 0; Install(); if (!g_holdOk) { CHECK(!"installed while the game saves"); break; } const long n = g_asked; while (g_asked < n + 20) Sleep(0); if (OursOut()) { CHECK(!"taken out while the game saves"); break; } }
        g_stop = true; WaitForMultipleObjects(2, t, TRUE, INFINITE); for (HANDLE h : t) CloseHandle(h);
        CHECK(!g_lost && disk - d0 == g_asked);
        printf("  switched on 200 times during %ld saves%s: %ld lost\n", (long)g_asked, first ? ", the other mod there first" : "", (long)(g_asked - (disk - d0)));
    }
}
}  // namespace addon
static void Break(int i) { ++g_steps; if (i == g_breakAt) { const uint8_t nop[5] = {0x90, 0x90, 0x90, 0x90, 0x90}; addon::Poke(addon::kAt[i], nop, 5); } }
int main() {
    using namespace addon;
    setvbuf(stdout, nullptr, _IONBF, 0);
    for (int newer = 0; newer < 2; ++newer) { Game(newer != 0); Orders(); Wrong(); Game(newer != 0); MidSession(); }
    printf("%s save hooks: %d checks, %d failed\n", g_bad ? "FAIL" : "PASS", g_checks, g_bad);
    return g_bad != 0;
}
'''
PROD = """SaveWriteFn BackupWriteFn AutosaveFn g_saveWrite g_backupWrite g_rollingBackup g_restoreBackup g_saveHeld g_holdOk g_writers g_autoSave
ResumeSaveWrite ResumeBackupWrite ResumeRollingBackup ResumeRestoreBackup InstallSaveHooks PrepareResumeHold"""

with tempfile.TemporaryDirectory() as tmp:
    src, exe = Path(tmp) / "t.cpp", Path(tmp) / "t.exe"
    src.write_text(CODE.replace("@PROD@", pick(PROD)), encoding="utf-8")
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-mcx16", "-O1", "-fno-sanitize=all", "-fms-extensions", "-fno-exceptions",
                    "-Xclang", "-fasync-exceptions", "-std=c++17", "-w", "-I", str(ROOT.parent), str(src), "-o", str(exe)], check=True)
    sys.exit(subprocess.run([str(exe)], timeout=300).returncode)

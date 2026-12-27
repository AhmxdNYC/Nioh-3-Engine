// rl_meta.h - Roguelike: the Embers and upgrades on disk (rl_meta_calc.h), in two files beside the DLL: Nioh3Roguelike_meta_records.tsv and its double,
// Nioh3Roguelike_metabackup_records.tsv. (Names that end in _records.tsv are the player's own: Mod Forge and the installer keep those.) Each is written whole or not at
// all. The first one missing or damaged: the double is used, and the damaged one stays as .bad. A file that is there but cannot be opened: asked again, nothing is
// written, bought or paid before it was read. "Reset to defaults" is about settings and does not know these files. Never touches the game's saves.
// Only the worker reads and writes the files; the page changes the copy in memory. Included inside the mod's namespace after rl_records.h.
#pragma once
SRWLOCK g_metaLock = SRWLOCK_INIT;
rl::Meta g_meta;                // g_metaLock
volatile LONG g_metaHere = 0;   // it was read, or there is none yet
volatile LONG g_metaNews = 0;   // it changed and is not on disk
uint32_t g_metaRunNo = 0;       // the worker's: the last run that was paid
uint64_t g_metaAt = 0;          // the worker's: the next try

void RlMetaPath(int which, wchar_t* out) { RlRecPath(out, MAX_PATH); if (wchar_t* e = wcsstr(out, L"Nioh3Roguelike_records.tsv")) wcscpy(e, which ? L"Nioh3Roguelike_metabackup_records.tsv" : L"Nioh3Roguelike_meta_records.tsv"); }
int RlMetaLine(const char* line, void* m) { return rl::MetaLine(line, (rl::MetaFile*)m) ? 1 : 0; }
int RlMetaWrite(FILE* f, void* m) { char b[1024]; rl::MetaFormat(*(const rl::Meta*)m, b, (int)sizeof b); return fputs(b, f) >= 0 ? 1 : 0; }
enum RlMetaIs : int { kMiNone = 0, kMiShut, kMiBroken, kMiWhole };
int RlMetaRead(int which, rl::MetaFile* m) {
    static char line[256]; wchar_t p[MAX_PATH]; RlMetaPath(which, p); *m = rl::MetaFile();
    if (N3TsvReadW(p, line, (int)sizeof line, RlMetaLine, m, nullptr) >= 0) return m->Whole() ? kMiWhole : kMiBroken;
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return kMiShut;
    const DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? kMiNone : kMiShut;
}
void RlMetaLoad() {
    static rl::MetaFile a, b; const int ia = RlMetaRead(0, &a), ib = ia == kMiWhole ? (int)kMiNone : RlMetaRead(1, &b);
    if (ia == kMiShut || (ia != kMiWhole && ib == kMiShut)) { static bool said; if (!said) Log(RL_OWNER ": the upgrade points file cannot be opened now: asked again"); said = true; return; }
    if (ia == kMiBroken) { wchar_t p[MAX_PATH], q[MAX_PATH + 8]; RlMetaPath(0, p); wcscpy(q, p); wcscat(q, L".bad"); CopyFileW(p, q, FALSE); }
    rl::MetaFile& from = ia == kMiWhole ? a : ib == kMiWhole ? b : ia == kMiBroken ? a : b;  // neither is whole: what can still be read
    const int64_t back = rl::MetaRenew(from); const rl::Meta& m = from.m;
    AcquireSRWLockExclusive(&g_metaLock); g_meta = m; ReleaseSRWLockExclusive(&g_metaLock);
    if (back) { Log(RL_OWNER ": the upgrades have new steps and prices: %lld upgrade points given back", (long long)back); ToastF(cYellow, 8000, "Roguelike: the upgrades changed. You have all %lld upgrade points for them back.", (long long)back); }
    if (back || (ia != kMiWhole && (ia != kMiNone || ib != kMiNone))) InterlockedExchange(&g_metaNews, 1);
    InterlockedExchange(&g_metaHere, 1);
    Log(RL_OWNER ": %lld upgrade points, %d runs%s", (long long)m.embers, m.runs, ia == kMiWhole || (ia == kMiNone && ib == kMiNone) ? "" : ib == kMiWhole ? " (from the backup file)" : " (the file is damaged: what could be read)");
}
void RlMetaCopy(rl::Meta* out) { AcquireSRWLockShared(&g_metaLock); *out = g_meta; ReleaseSRWLockShared(&g_metaLock); }
rl::MetaBonus RlMetaBonusNow() { rl::Meta m; RlMetaCopy(&m); return rl::MetaBonusOf(m, RlCfgGet().metaOn != 0, RlCfgGet().keepsake); }
template <class F> auto RlMetaChange(F f) {  // any thread
    AcquireSRWLockExclusive(&g_metaLock); const auto r = f(g_meta); ReleaseSRWLockExclusive(&g_metaLock);
    if (r) InterlockedExchange(&g_metaNews, 1);
    return r;
}
bool RlMetaBuy(int id) { return g_metaHere && RlMetaChange([id](rl::Meta& m) { return rl::MetaBuy(m, id); }); }
int64_t RlMetaRefund() { return g_metaHere ? RlMetaChange([](rl::Meta& m) { return rl::MetaRefund(m); }) : (int64_t)0; }
void RlMetaTick() {  // after RlTick. A run is paid once: when it ends, by its number (RlEnd)
    const uint64_t now = GetTickCount64();
    if (!g_metaHere) { if (now < g_metaAt) return; g_metaAt = now + 2000; RlMetaLoad(); if (!g_metaHere) return; g_metaAt = 0; }
    const RlEndInfo& e = g_rl.end;
    if (e.have && e.no != g_metaRunNo) {
        g_metaRunNo = e.no;
        uint32_t fresh = 0; const int64_t gain = RlMetaChange([&](rl::Meta& m) { return rl::MetaApplyRun(m, e.rooms, e.bosses, e.tier, e.assist != 0, &fresh); });
        if (e.assist && e.rooms > 0) ToastF(cYellow, 6000, "No upgrade points: something from Training helped in this run");
        if (gain > 0) {
            rl::Meta m; RlMetaCopy(&m);
            Log(RL_OWNER ": +%lld upgrade points, now %lld (milestones 0x%X)", (long long)gain, (long long)m.embers, fresh);
            for (int i = 0; i < rl::kMileCount; ++i) if (fresh & 1u << i) ToastF(cYellow, 6000, "Milestone: %s, +%d upgrade points", rl::MileAt(i).text, rl::MileAt(i).bonus);
            ToastF(cGreen, 5000, "+%lld upgrade points, you have %lld", (long long)gain, (long long)m.embers);
        }
    }
    if (g_metaNews && now >= g_metaAt) {
        InterlockedExchange(&g_metaNews, 0);
        static rl::Meta m; RlMetaCopy(&m); bool ok = true;
        for (int i = 0; i < 2 && ok; ++i) { wchar_t p[MAX_PATH]; RlMetaPath(i, p); ok = N3TsvSaveW(p, RlMetaWrite, &m) != 0; }
        if (!ok) { static bool said; if (!said) Log(RL_OWNER ": the upgrade points could not be saved (%lu): tried again", GetLastError()); said = true; InterlockedExchange(&g_metaNews, 1); g_metaAt = now + 5000; }
    }
}

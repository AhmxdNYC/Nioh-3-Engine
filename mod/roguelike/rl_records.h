// rl_records.h - Roguelike: the records on disk (Nioh3Roguelike_records.tsv beside the DLL) and the last run's place among them. Written once after each run, whole or
// not at all; lines nobody can read are kept in a copy (.bad). The worker writes, the page reads a copy. Included inside the mod's namespace, after rl_driver.h.
#pragma once

SRWLOCK g_recLock = SRWLOCK_INIT;
rl::Records g_rec;                // g_recLock
bool g_recBad = false;            // the worker's
struct RlRecNote { uint32_t no = 0; bool best = false, saved = false; rl::Record rec; } g_recNote;  // the worker's: what became of run no

void RlRecPath(wchar_t* out, int cap) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3Roguelike_records.tsv", g_dir); out[0] = 0; MultiByteToWideChar(CP_ACP, 0, p, -1, out, cap); }
int RlRecLine(const char* line, void* t) { rl::Record r; return rl::RecordParse(line, &r) && rl::RecordPut(*(rl::Records*)t, r) ? 1 : 0; }
void RlRecLoad() {
    static char line[512]; wchar_t p[MAX_PATH]; int bad = 0; rl::Records t;
    RlRecPath(p, MAX_PATH);
    const int n = N3TsvReadW(p, line, (int)sizeof line, RlRecLine, &t, &bad);
    if (n < 0) return;  // none yet
    g_recBad = bad > 0;
    AcquireSRWLockExclusive(&g_recLock); g_rec = t; ReleaseSRWLockExclusive(&g_recLock);
    Log(RL_OWNER ": %d records%s", t.Count(), bad ? ", some lines could not be read: the file is kept as .bad before it is written" : "");
}
int RlRecWrite(FILE* f, void* t) {
    if (fputs("# Nioh 3 Roguelike: the best run of each class (3 = My build) and difficulty\n", f) < 0) return 0;
    char b[256]; for (const rl::Record& r : ((const rl::Records*)t)->r) if (r.runs) { rl::RecordLine(r, b, (int)sizeof b); if (fputs(b, f) < 0) return 0; }
    return 1;
}
void RlRecCopy(rl::Records* out) { AcquireSRWLockShared(&g_recLock); *out = g_rec; ReleaseSRWLockShared(&g_recLock); }
void RlRecTick() {  // after RlTick
    const RlEndInfo& e = g_rl.end;
    if (!e.have || e.no == g_recNote.no) return;
    RlRecNote n; n.no = e.no;
    rl::Record r; SYSTEMTIME t; GetLocalTime(&t);
    r.cls = e.cls; r.tier = e.tier; r.assisted = e.assist != 0; r.rhythm = e.rhythm; r.rooms = e.rooms; r.bosses = e.bosses; r.ms = (int64_t)e.ms; r.code = e.code;
    snprintf(r.date, sizeof r.date, "%04u-%02u-%02u", t.wYear % 10000u, t.wMonth % 100u, t.wDay % 100u);
    static rl::Records all;
    AcquireSRWLockExclusive(&g_recLock); n.best = rl::RecordRun(g_rec, r); n.rec = g_rec.r[rl::RecordAt(r.cls, r.tier, r.assisted != 0, r.rhythm != 0)]; all = g_rec; ReleaseSRWLockExclusive(&g_recLock);
    wchar_t p[MAX_PATH]; RlRecPath(p, MAX_PATH);
    if (g_recBad) { wchar_t q[MAX_PATH + 8]; wcscpy(q, p); wcscat(q, L".bad"); g_recBad = !CopyFileW(p, q, FALSE); }
    n.saved = N3TsvSaveW(p, RlRecWrite, &all) != 0;
    g_recNote = n;
    Log(RL_OWNER ": %d rooms, %d bosses%s: %s%s", e.rooms, e.bosses, e.assist ? " (with help)" : "", n.best ? "a new best" : "no new best", n.saved ? "" : ", NOT saved");
}

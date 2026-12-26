// rules.h - the Fight options (rules_calc.h) as service functions, saved in the tool's own Nioh3Bosses_rules.ini. Included once by bosses.c.
#pragma once
#include "rules_calc.h"
static BrRules g_br;
static int g_brRead;
static SRWLOCK g_brLock = SRWLOCK_INIT;
static const N3BossRulesHost* volatile g_brHost;
static void BrPath(wchar_t out[MAX_PATH + 32]) {
    char p[MAX_PATH + 32];
    snprintf(p, sizeof p, "%s\\Nioh3Bosses_rules.ini", g_dir);
    out[0] = 0; MultiByteToWideChar(CP_ACP, 0, p, -1, out, MAX_PATH + 32);
}
static void BrRead(void) {  // under the lock, once
    wchar_t ini[MAX_PATH + 32], k[32];
    if (g_brRead) return;
    g_brRead = 1;
    BrInit(&g_br); BrPath(ini);
    if (GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) return;
    g_br.saved = 1;
    for (int r = 0; r < N3_BR_OWN; ++r) { swprintf(k, 32, L"%hs", kBrSpec[r].key); g_br.v[r] = BrFit(r, (int)GetPrivateProfileIntW(L"Rules", k, kBrSpec[r].def, ini)); }
}
static int BrWrite(int r) {  // under the lock
    wchar_t ini[MAX_PATH + 32], k[32], v[16];
    BrPath(ini); swprintf(k, 32, L"%hs", kBrSpec[r].key); swprintf(v, 16, L"%d", g_br.v[r]);
    return WritePrivateProfileStringW(L"Rules", k, v, ini);
}
static uint64_t BrRulesReady(void) {
    AcquireSRWLockShared(&g_brLock);
    const uint64_t b = BrReady(&g_br, GetTickCount64());
    ReleaseSRWLockShared(&g_brLock);
    return b;
}
static int BrRule(int r) {
    if (r < N3_BR_OWN) {
        AcquireSRWLockExclusive(&g_brLock);
        BrRead();
        const int v = BrValue(&g_br, r, GetTickCount64());
        ReleaseSRWLockExclusive(&g_brLock);
        return v;
    }
    const N3BossRulesHost* const h = g_brHost;
    return r < 64 && h && (BrRulesReady() & N3_BR_BIT(r)) ? h->get(r) : -1;
}
static int BrRuleSet(int r, int value, int dir) {
    if (r < N3_BR_OWN) {
        AcquireSRWLockExclusive(&g_brLock);
        BrRead();
        const int v = BrSet(&g_br, r, value, dir, GetTickCount64()), ok = v >= 0 && BrWrite(r);
        ReleaseSRWLockExclusive(&g_brLock);
        Log("BOSSES rule %s -> %d%s", r >= 0 ? kBrSpec[r].key : "?", v, v < 0 ? " REFUSED" : ok ? " (saved)" : " (SAVE FAILED)");
        return v;
    }
    const N3BossRulesHost* const h = g_brHost;
    return r < 64 && h && (BrRulesReady() & N3_BR_BIT(r)) ? h->set(r, value, dir) : -1;
}
static void BrRulesHost(const N3BossRulesHost* h, uint64_t bits) {
    if (bits && h && h->size >= sizeof *h && h->get && h->set) g_brHost = h; else bits = 0;
    AcquireSRWLockExclusive(&g_brLock);
    BrRead();
    g_br.bits = bits; g_br.hostAt = bits ? GetTickCount64() : 0;
    ReleaseSRWLockExclusive(&g_brLock);
}
static int BrRulesCarry(const int* v, int n) {
    AcquireSRWLockExclusive(&g_brLock);
    BrRead();
    const int took = BrCarry(&g_br, v, n);
    if (took) for (int r = 0; r < N3_BR_OWN; ++r) BrWrite(r);
    ReleaseSRWLockExclusive(&g_brLock);
    if (took) Log("BOSSES rules carried over: final blow %d, no grapple %d, loot %d, death animation %d, %d ms, %d ms", g_br.v[0], g_br.v[1], g_br.v[2], g_br.v[3], g_br.v[4], g_br.v[5]);
    return took;
}
// The way back from a pasted code (v7): one text, in a file of its own beside the rules
static void BrBeforePath(char out[MAX_PATH + 40]) { snprintf(out, MAX_PATH + 40, "%s\\Nioh3Bosses_rules_before.txt", g_dir); }
static int BrRulesBefore(char* out, int cap) {
    char p[MAX_PATH + 40], b[N3_BR_BEFORE] = ""; DWORD n = 0;
    BrBeforePath(p);
    AcquireSRWLockShared(&g_brLock);
    const HANDLE h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { if (!ReadFile(h, b, sizeof b - 1, &n, NULL)) n = 0; CloseHandle(h); }
    ReleaseSRWLockShared(&g_brLock);
    b[n] = 0; n = (DWORD)strlen(b);
    if (out && cap > 0) snprintf(out, (size_t)cap, "%s", b);
    return (int)n;
}
static int BrRulesBeforeSet(const char* text) {
    char p[MAX_PATH + 40]; DWORD w = 0; int ok = BrPlain(text);
    if (!ok) return 0;
    BrBeforePath(p);
    const DWORD n = text ? (DWORD)strlen(text) : 0;
    AcquireSRWLockExclusive(&g_brLock);
    if (!n) ok = DeleteFileA(p) || GetLastError() == ERROR_FILE_NOT_FOUND;
    else {
        const HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        ok = h != INVALID_HANDLE_VALUE && WriteFile(h, text, n, &w, NULL) && w == n;
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    ReleaseSRWLockExclusive(&g_brLock);
    Log("BOSSES rules before a pasted code: %s%s", n ? text : "none any more", ok ? "" : " (SAVE FAILED)");
    return ok;
}
static void BrRulesFix(const char* who, int on) {
    static int was;
    AcquireSRWLockExclusive(&g_brLock);
    BrRead();
    g_br.fixAt = on ? GetTickCount64() : 0;
    ReleaseSRWLockExclusive(&g_brLock);
    if (was != (on != 0)) { was = on != 0; Log("BOSSES rules %s by %.24s", on ? "fixed to their defaults" : "the player's own again, said", who ? who : "?"); }
}

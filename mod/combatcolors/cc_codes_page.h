// cc_codes_page.h - "My looks and codes" in the Combat Colors tab ("page.CombatColors", shared/page_kit.h): keep the look you have now, copy it as a code, paste one, see what it
// changes, then save it or cancel; a saved look is used, copied, renamed or deleted on its own page. A look is never lost: using another one saves the one of now first.
// What a look is and its code: cc_codes_calc.h. Without the Menu tool's codes there is no such page. The menu calls this from its own thread, so files are read and written by
// threads of their own; the game thread sees the changed ini within 250 ms (ap_fx_game.h).
#ifndef N3_CC_CODES_PAGE_H
#define N3_CC_CODES_PAGE_H
#include "../shared/page_kit.h"
#include "../common/codes_client.h"
#include "cc_codes_calc.h"
#define CCSP_WHITE 0x00DEE9EFu
#define CCSP_DIM 0x007A848Au
#define CCSP_YELLOW 0x0067B5E5u
#define CCSP_FILE (CCS_LOOKS * 1024 + 16384)
enum { CCSP_ROOT = 1, CCSP_ONE, CCSP_NEW, CCSP_NAME };
enum { CCSI_KEEP = 1, CCSI_COPYNOW, CCSI_PASTE, CCSI_USE, CCSI_COPY, CCSI_RENAME, CCSI_DELETE, CCSI_SAVE, CCSI_SAVEUSE, CCSI_CANCEL, CCSI_LETTER, CCSI_ERASE, CCSI_NAMED, CCSI_LOOK = 100, CCSI_ROW = 200 };
static const char k_ccsp_abc[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -+()";
static N3Codes g_ccs_codes; static N3Pk g_ccs_kit;                                  // the rest is guarded by the kit's lock
static CcsLook g_ccs[CCS_LOOKS + 1]; static int g_ccs_n; static volatile LONG g_ccs_read;  // 1 = the file has been read
static char g_ccs_rest[16384];                                                      // lines nobody can read (a newer version's): they stay
static CcsLook g_ccs_now, g_ccs_it; static int g_ccs_at, g_ccs_letter, g_ccs_sure; static char g_ccs_name[CCS_NAME];
static LONG g_ccs_seq, g_ccs_done; static SRWLOCK g_ccs_file = SRWLOCK_INIT;
typedef struct { LONG seq; int apply; CcsLook to, from; char ini[MAX_PATH], text[1]; } CcsJob;

static void CcsPath(char* out, size_t n) {  // beside the ini
    snprintf(out, n, "%s", g_cc_ini); char* s = strrchr(out, '.'); if (s) *s = 0;
    const size_t k = strlen(out); snprintf(out + k, n - k, "_looks.txt");
}
static int CcsPut(const char* path, const char* text) {  // the complete file or the old one
    char tmp[MAX_PATH + 8]; DWORD w = 0; const DWORD n = (DWORD)strlen(text); snprintf(tmp, sizeof tmp, "%s.tmp", path);
    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return 0;
    const int ok = WriteFile(h, text, n, &w, 0) && w == n; CloseHandle(h);
    if (ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 1;
    DeleteFileA(tmp); return 0;
}
// ---- the look of now, from and into the mod's own ini
static void CcsKeys(int i, char k[3][40]) {
    static const char* const s[3] = {"Hue", "Saturation", "Brightness"}; for (int j = 0; j < 3; ++j) snprintf(k[j], 40, "%s%s", ColorKeyStem(k_ccs[i].key), s[j]);
}
static const char* CcsGet(const char* sec, const char* key) {  // in what GetPrivateProfileSection gives
    const size_t n = strlen(key); for (; *sec; sec += strlen(sec) + 1) if (!_strnicmp(sec, key, n) && sec[n] == '=') return sec + n + 1; return NULL;
}
static void CcsRead(const char* ini, CcsLook* l) {
    char sec[8192] = ""; const char* have = "";
    CcsPlain(l);
    for (int i = 0; i < CCS_N; ++i) {
        const char* v; char k[3][40]; int16_t* const to[3] = {&l->hue[i], &l->sat[i], &l->bri[i]};
        if (strcmp(have, k_ccs[i].section)) { have = k_ccs[i].section; memset(sec, 0, 2); GetPrivateProfileSectionA(have, sec, sizeof sec, ini); }
        if ((v = CcsGet(sec, k_ccs[i].key)) != NULL) { const int x = atoi(v); l->v[i] = (int16_t)(x < -1 ? -1 : x > 999 ? 999 : x); }
        if (k_ccs[i].kind == CCS_COLOR) { CcsKeys(i, k); for (int j = 0; j < 3; ++j) if ((v = CcsGet(sec, k[j])) != NULL) { const int x = atoi(v), most = j ? 100 : 360; *to[j] = (int16_t)(x < 0 ? 0 : x > most ? most : x); } }
        else if (l->v[i] < k_ccs[i].lo || l->v[i] > k_ccs[i].hi) l->v[i] = (int16_t)(l->v[i] < k_ccs[i].lo ? k_ccs[i].lo : k_ccs[i].hi);  // as the mod reads it
        if (!CcsOk(l, i)) l->v[i] = (int16_t)k_ccs[i].def;
    }
}
static int CcsApply(const char* ini, const CcsLook* to, const CcsLook* from) {  // what differs, in one go: the mod never sees half a look
    char tmp[MAX_PATH + 8], b[16], k[3][40]; int ok = 1, n = 0; snprintf(tmp, sizeof tmp, "%s.new", ini);
    if (!CopyFileA(ini, tmp, FALSE) && GetFileAttributesA(ini) != INVALID_FILE_ATTRIBUTES) return -1;
    for (int i = 0; i < CCS_N && ok; ++i) {
        if (CcsRowSame(to, from, i)) continue;
        ++n; snprintf(b, sizeof b, "%d", to->v[i]); ok = WritePrivateProfileStringA(k_ccs[i].section, k_ccs[i].key, b, tmp) != 0;
        if (!CcsOwn(i, to->v[i])) continue;
        const int x[3] = {to->hue[i], to->sat[i], to->bri[i]}; CcsKeys(i, k);
        for (int j = 0; j < 3 && ok; ++j) { snprintf(b, sizeof b, "%d", x[j]); ok = WritePrivateProfileStringA(k_ccs[i].section, k[j], b, tmp) != 0; }
    }
    if (n) ok = ok && WritePrivateProfileStringA("All", "Preset", "0", tmp);  // "All colours": each its own again
    WritePrivateProfileStringA(NULL, NULL, NULL, tmp);
    if (n && ok && MoveFileExA(tmp, ini, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return n;
    DeleteFileA(tmp); return n || !ok ? -1 : 0;
}
static void CcsSay(uint32_t c, const char* t) { AcquireSRWLockExclusive(&g_ccs_kit.lock); n3pk_toast(&g_ccs_kit, c, "%s", t); ReleaseSRWLockExclusive(&g_ccs_kit.lock); }
static DWORD WINAPI CcsJobThread(void* p) {
    CcsJob* j = (CcsJob*)p; char path[MAX_PATH + 16]; int ok = 1;
    AcquireSRWLockExclusive(&g_ccs_file);
    if (j->text[0] && j->seq > g_ccs_done) { CcsPath(path, sizeof path); ok = CcsPut(path, j->text); if (ok) g_ccs_done = j->seq; else Log("LOOKS: the file was not written (%lu)", GetLastError()); }
    if (ok && j->apply) { const int n = CcsApply(j->ini, &j->to, &j->from); ok = n >= 0; Log("LOOKS: \"%s\" is used, %d rows changed%s", j->to.name, n < 0 ? 0 : n, ok ? "" : ": the ini was not written"); }
    ReleaseSRWLockExclusive(&g_ccs_file);
    if (!ok) CcsSay(CCSP_YELLOW, "Not saved: the mod folder is not writable.");
    free(j); return 0;
}
static int CcsCode(const CcsLook* l, char* out, int cap) { CcsLook t = *l; return g_ccs_codes.api->write(g_ccs_codes.kind, CcsWalk, &t, out, cap); }
static void CcsStore(int file, const CcsLook* use) {  // the file of looks and / or a look into the ini, on a thread of its own
    CcsJob* j = (CcsJob*)calloc(1, sizeof *j + (file ? CCSP_FILE : 0)); if (!j) return;
    if (file) {
        char* o = j->text; size_t left = CCSP_FILE; int n = snprintf(o, left, "; Combat Colors: saved looks, one code per line (written by the mod menu)\n");
        for (int i = 0; i < g_ccs_n; ++i) { o += n; left -= (size_t)n; char c[1000]; n = CcsCode(&g_ccs[i], c, sizeof c) ? snprintf(o, left, "%s\n", c) : 0; }
        o += n; left -= (size_t)n; snprintf(o, left, "%s", g_ccs_rest);
        j->seq = ++g_ccs_seq;
    }
    if (use) { j->apply = 1; j->to = *use; j->from = g_ccs_now; snprintf(j->ini, sizeof j->ini, "%s", g_cc_ini); g_ccs_now = *use; }
    HANDLE t = CreateThread(0, 0, CcsJobThread, j, 0, 0); if (t) CloseHandle(t); else CcsJobThread(j);
}
static DWORD WINAPI CcsLoadThread(void* p) {  // once, at the start
    static char text[CCSP_FILE + 1]; char path[MAX_PATH + 16], why[200]; DWORD got = 0; int n = 0; size_t rest = 0; (void)p;
    static CcsLook l[CCS_LOOKS]; static wchar_t w[1024];
    CcsPath(path, sizeof path);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h != INVALID_HANDLE_VALUE) { if (!ReadFile(h, text, CCSP_FILE, &got, 0)) got = 0; CloseHandle(h); }
    text[got] = 0;
    for (char *s = text, *e; *s; s = e) {
        e = s + strcspn(s, "\r\n"); if (*e) *e++ = 0;
        if (!*s || *s == ';') continue;
        const size_t k = strlen(s); int ok = 0;
        if (k < 1000 && n < CCS_LOOKS) { for (size_t i = 0; i <= k; ++i) w[i] = (unsigned char)s[i]; ok = g_ccs_codes.api->read(g_ccs_codes.kind, w, CcsWalk, &l[n], why, sizeof why) && !l[n].unknown; }
        if (ok) ++n; else if (rest + k + 2 < sizeof g_ccs_rest) rest += (size_t)snprintf(g_ccs_rest + rest, sizeof g_ccs_rest - rest, "%s\n", s);
    }
    AcquireSRWLockExclusive(&g_ccs_kit.lock); memcpy(g_ccs, l, sizeof l); g_ccs_n = n; ReleaseSRWLockExclusive(&g_ccs_kit.lock);
    if (n || rest) Log("LOOKS: %d saved%s", n, rest ? ", some lines cannot be read and stay" : "");
    InterlockedExchange(&g_ccs_read, 1); return 0;
}
// ---- the page
static int CcsAdd(N3Pk* k, const CcsLook* l) {  // a new saved look; 0 = there is no room
    if (g_ccs_n >= CCS_LOOKS) { n3pk_toast(k, CCSP_YELLOW, "%d saved looks max. Delete one first.", CCS_LOOKS); return 0; }
    CcsLook* t = &g_ccs[g_ccs_n]; *t = *l; t->unknown = 0; CcsName(g_ccs, g_ccs_n, -1, l->name, t->name); ++g_ccs_n; return 1;
}
static void CcsNow(void) { CcsRead(g_cc_ini, &g_ccs_now); snprintf(g_ccs_now.name, sizeof g_ccs_now.name, "My look"); }
static void CcsUse(N3Pk* k, const CcsLook* l) {  // the look of now is saved first, unless it is there already or there is nothing in it
    const CcsLook want = *l; CcsLook plain; int kept = 0, have = 0; CcsNow(); CcsPlain(&plain);
    for (int i = 0; i < g_ccs_n; ++i) have |= !CcsDiff(&g_ccs[i], &g_ccs_now);
    if (!CcsDiff(&g_ccs_now, &want)) { n3pk_toast(k, CCSP_WHITE, "This look is already active."); return; }
    if (!have && CcsDiff(&g_ccs_now, &plain)) { if (!CcsAdd(k, &g_ccs_now)) return; kept = 1; }
    CcsStore(kept, &want);
    if (kept) n3pk_toast(k, CCSP_WHITE, "Applied %s. Previous look saved as %s.", want.name, g_ccs[g_ccs_n - 1].name); else n3pk_toast(k, CCSP_WHITE, "Applied %s.", want.name);
}
static void CcsChanges(N3PkSink* o, const CcsLook* l) {  // what it changes on the look of now, or that nothing does
    char a[40], b[40], v[96]; const uint32_t ms = GetTickCount(); int n = 0;
    n3pk_section(o, "Changes from Current Look");
    for (int i = 0; i < CCS_N; ++i) {
        if (CcsRowSame(l, &g_ccs_now, i)) continue;
        const uint32_t c = CcsTint(l, i, ms); snprintf(v, sizeof v, "%s > %s", CcsValue(&g_ccs_now, i, a, sizeof a), CcsValue(l, i, b, sizeof b));
        n3pk_row_vc(o, CCSI_ROW + i, CCSP_WHITE, k_ccs[i].label, v, c ? c : CCSP_DIM); ++n;
    }
    if (!n) n3pk_note(o, CCSP_DIM, "No changes: this matches your current look.");
    if (l->unknown) n3pk_note(o, CCSP_YELLOW, "%d setting%s in this code require a newer version of Combat Colors.", l->unknown, l->unknown == 1 ? "" : "s");
}
static void CcsRows(N3Pk* k, int page, N3PkSink* o) {
    char v[40]; (void)k;
    if (page == CCSP_NAME) {
        n3pk_title(o, "Rename Look: %s_", g_ccs_name); snprintf(v, sizeof v, "< %c >", k_ccsp_abc[g_ccs_letter] == ' ' ? '_' : k_ccsp_abc[g_ccs_letter]);
        n3pk_row(o, CCSI_LETTER, CCSP_WHITE, "Add Character", v); n3pk_row(o, CCSI_ERASE, CCSP_WHITE, "Erase Last Character", ""); n3pk_row(o, CCSI_NAMED, CCSP_WHITE, "Save Name", ""); return;
    }
    if (page == CCSP_ONE) {
        n3pk_title(o, "%s", g_ccs_it.name);
        n3pk_row(o, CCSI_USE, CCSP_WHITE, "Apply This Look", ""); n3pk_row(o, CCSI_COPY, CCSP_WHITE, "Copy Share Code", ""); n3pk_row(o, CCSI_RENAME, CCSP_WHITE, "Rename", ">");
        n3pk_row(o, CCSI_DELETE, g_ccs_sure ? CCSP_YELLOW : CCSP_WHITE, g_ccs_sure ? "Confirm Delete?" : "Delete", ""); CcsChanges(o, &g_ccs_it); return;
    }
    if (page == CCSP_NEW) {
        n3pk_title(o, "Pasted Look: %s", g_ccs_it.name[0] ? g_ccs_it.name : "Unnamed");
        n3pk_row(o, CCSI_SAVE, CCSP_WHITE, "Save Look", CcsTaken(g_ccs, g_ccs_n, g_ccs_it.name, -1) ? "numbered copy" : ""); n3pk_row(o, CCSI_SAVEUSE, CCSP_WHITE, "Save and Apply", ""); n3pk_row(o, CCSI_CANCEL, CCSP_WHITE, "Cancel", "");
        CcsChanges(o, &g_ccs_it); return;
    }
    n3pk_title(o, "Saved Looks & Share Codes");
    n3pk_section(o, "Current Look");
    n3pk_row(o, CCSI_KEEP, CCSP_WHITE, "Save Current Look", ""); n3pk_row(o, CCSI_COPYNOW, CCSP_WHITE, "Copy Share Code", "");
    n3pk_section(o, "Import from Clipboard");
    n3pk_row(o, CCSI_PASTE, CCSP_WHITE, "Paste Share Code", "");
    n3pk_section(o, "Saved Looks");
    for (int i = 0; i < g_ccs_n; ++i) n3pk_row(o, CCSI_LOOK + i, CCSP_WHITE, g_ccs[i].name, ">");
    if (!g_ccs_n) n3pk_note(o, CCSP_DIM, g_ccs_read ? "No saved looks yet." : "Loading saved looks...");
}
static void CcsAct(N3Pk* k, int page, int id, uint32_t a) {
    const int side = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0, abc = (int)sizeof k_ccsp_abc - 1; const size_t n = strlen(g_ccs_name); char say[200] = "";
    (void)page; if (id != CCSI_DELETE) g_ccs_sure = 0;
    if (id == CCSI_LETTER) { if (side) g_ccs_letter = (g_ccs_letter + side + abc) % abc; else if (n < CCS_NAME - 1) { g_ccs_name[n] = k_ccsp_abc[g_ccs_letter]; g_ccs_name[n + 1] = 0; } else n3pk_toast(k, CCSP_YELLOW, "Name reached the 24-character limit."); return; }
    if (side) return;
    if (!g_ccs_read) { n3pk_toast(k, CCSP_YELLOW, "Still loading saved looks, try again in a moment."); return; }
    if (id >= CCSI_LOOK && id < CCSI_LOOK + g_ccs_n) { g_ccs_at = id - CCSI_LOOK; g_ccs_it = g_ccs[g_ccs_at]; CcsNow(); n3pk_push(k, CCSP_ONE); return; }
    switch (id) {
    case CCSI_KEEP: CcsNow(); if (CcsAdd(k, &g_ccs_now)) { CcsStore(1, NULL); n3pk_toast(k, CCSP_WHITE, "Saved as %s.", g_ccs[g_ccs_n - 1].name); } return;
    case CCSI_COPYNOW: case CCSI_COPY: {
        CcsLook l; if (id == CCSI_COPYNOW) { CcsNow(); l = g_ccs_now; } else l = g_ccs_it;
        const int c = g_ccs_codes.api->copy(g_ccs_codes.kind, CcsWalk, &l, say, sizeof say); n3pk_toast(k, c ? CCSP_WHITE : CCSP_YELLOW, "%s", say); Log("LOOKS: copy code: %s", say); return; }
    case CCSI_PASTE:
        if (!g_ccs_codes.api->paste(g_ccs_codes.kind, CcsWalk, &g_ccs_it, say, sizeof say)) { n3pk_toast(k, CCSP_YELLOW, "%s", say); return; }
        CcsNow(); n3pk_push(k, CCSP_NEW); return;
    case CCSI_SAVE: if (!CcsAdd(k, &g_ccs_it)) return; CcsStore(1, NULL); n3pk_pop(k); n3pk_toast(k, CCSP_WHITE, "Saved as %s.", g_ccs[g_ccs_n - 1].name); return;
    case CCSI_SAVEUSE:
        if (g_ccs_n + 2 > CCS_LOOKS) { n3pk_toast(k, CCSP_YELLOW, "%d saved looks max. Delete one first.", CCS_LOOKS); return; }
        if (!CcsAdd(k, &g_ccs_it)) return;
        CcsStore(1, NULL); n3pk_pop(k); CcsUse(k, &g_ccs[g_ccs_n - 1]); return;
    case CCSI_CANCEL: n3pk_pop(k); return;
    case CCSI_USE: CcsUse(k, &g_ccs_it); return;
    case CCSI_RENAME: snprintf(g_ccs_name, sizeof g_ccs_name, "%s", g_ccs_it.name); g_ccs_letter = 0; n3pk_push(k, CCSP_NAME); return;
    case CCSI_DELETE:
        if (!g_ccs_sure) { g_ccs_sure = 1; return; }
        g_ccs_sure = 0; if (g_ccs_at >= g_ccs_n) return;
        memmove(&g_ccs[g_ccs_at], &g_ccs[g_ccs_at + 1], sizeof g_ccs[0] * (size_t)(g_ccs_n - g_ccs_at - 1)); --g_ccs_n; CcsStore(1, NULL);
        n3pk_pop(k); n3pk_toast(k, CCSP_YELLOW, "Deleted: %s", g_ccs_it.name); return;
    case CCSI_ERASE: if (n) g_ccs_name[n - 1] = 0; return;
    case CCSI_NAMED:
        if (!n || g_ccs_name[0] == ' ') { n3pk_toast(k, CCSP_YELLOW, "Name must start with a letter or number."); return; }
        if (g_ccs_at < g_ccs_n) { CcsName(g_ccs, g_ccs_n, g_ccs_at, g_ccs_name, g_ccs_it.name); memcpy(g_ccs[g_ccs_at].name, g_ccs_it.name, CCS_NAME); CcsStore(1, NULL); }
        n3pk_pop(k); n3pk_toast(k, CCSP_WHITE, "Renamed to: %s", g_ccs_it.name); return;
    default: return;
    }
}
static const char* CcsHelp(N3Pk* k, int page, int id) {
    (void)k; (void)page;
    switch (id) {
    case CCSI_KEEP: return "Saves all your current colors, sizes, durations, outlines, and rim light settings as a named preset.";
    case CCSI_COPYNOW: case CCSI_COPY: return "Copies this look to your clipboard as a short share code you can send to others.";
    case CCSI_PASTE: return "Reads a Combat Colors share code from your clipboard and previews its changes before applying.";
    case CCSI_USE: return "Applies this look immediately. Your current unsaved look is backed up automatically first.";
    case CCSI_SAVE: return "Adds this pasted look to your saved list without changing your active effects yet.";
    case CCSI_SAVEUSE: return "Adds this pasted look to your saved list and applies it immediately (backs up your current look first).";
    case CCSI_CANCEL: return "Return to the previous page without saving.";
    case CCSI_RENAME: return "Change this saved look's name. Future share codes copied from it will use the new name.";
    case CCSI_DELETE: return "Permanently removes this saved look after confirmation. Your currently active colors stay unchanged.";
    case CCSI_LETTER: return "Choose a character and select to append it to the name.";
    case CCSI_ERASE: return "Removes the last character from the name (up to 24 characters max).";
    case CCSI_NAMED: return "Saves the updated name (up to 24 characters max).";
    }
    return id >= CCSI_ROW ? "Preview of setting changes: Current Value > New Value." : id >= CCSI_LOOK ? "Open this saved look to preview changes, apply it, copy its share code, rename, or delete it." : "";
}
static const N3PkDef kCcsDef = {CcsRows, CcsAct, CcsHelp, CCSP_ROOT};
N3PK_PROVIDER(CcsPage, g_ccs_kit, "CombatColors", "Saved Looks & Share Codes")
static void CcsStart(const Nioh3CoreApi* core) {  // Nioh3Mod_Init, once
    n3pk_init(&g_ccs_kit, &kCcsDef);
    if (!N3CodesStart(&g_ccs_codes, core, &kCcsKind)) { Log(N3_CODES_NONE); return; }
    HANDLE t = CreateThread(0, 0, CcsLoadThread, 0, 0, 0); if (t) CloseHandle(t);
    if (!core->svc_publish("page.CombatColors", N3PAGES_VERSION, &CcsPage_provider, (uint32_t)sizeof CcsPage_provider, "CombatColors")) Log("LOOKS: the page could not be offered to the mod menu");
}
#endif

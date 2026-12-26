// ct_files_test.cpp - the trials folder, in a folder of its own under %TEMP%: files dropped in, bad ones, saving, renaming, deleting, and the page's list and orders.
// Built and run by ../build.bat.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include "../../n3engine/src/core_api.h"
// the clipboard of this test, not the one of whoever builds it
#include "../../common/tests/codes_fake.h"
#include "../ct_pages.h"
static int CtCodeOf(const CtTrial& t, char* out, int cap) { static CtCode w; w.t = t; return codesvc::Write(g_ctpCodes.kind, CtCodeWalk, &w, out, cap); }
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static char g_dir[MAX_PATH];
static std::string P(const std::string& f) { return std::string(g_dir) + "\\" + f; }
static void Put(const std::string& f, const std::string& s) { FILE* h = fopen(P(f).c_str(), "wb"); CHECK(h); if (h) { fwrite(s.data(), 1, s.size(), h); fclose(h); } }
static std::string Get(const std::string& f) { FILE* h = fopen(P(f).c_str(), "rb"); if (!h) return ""; static char b[40000]; const size_t n = fread(b, 1, sizeof b, h); fclose(h); return std::string(b, n); }
static std::string Trial(const char* title, const char* weapon) { return std::string("format = 1\ntitle = ") + title + "\nweapon = " + weapon + "\n\n[step]\nname = Mid Quick 1\ninput = 0\nwait = 0\ndelay = 30\nmove = 0x61CC\n"; }
static CtList g_l;
static const CtItem* Find(const char* file) { for (int i = 0; i < g_l.n; ++i) if (!strcmp(g_l.it[i].file, file)) return &g_l.it[i]; return nullptr; }

static void Files() {
    char why[200], f[CT_FILE_NAME];
    CtReadList(g_dir, &g_l); CHECK(!g_l.n && !g_l.stamp);                                   // no folder yet
    static CtTrial t; CtErr e = {};
    const std::string s = Trial("x", "Sword"); CHECK(CtParse(s.data(), s.size(), &t, &e));
    CHECK(CtSave(g_dir, &t, f, why, sizeof why) && !strcmp(f, "Sword 1.txt") && !strcmp(t.title, "Sword trial 1") && CtSave(g_dir, &t, f, why, sizeof why) && !strcmp(f, "Sword 2.txt"));
    ULONGLONG st = CtStamp(g_dir); CHECK(st && st == CtStamp(g_dir));
    Put("from a friend.txt", Trial("Fast one", "Odachi")); CHECK(CtStamp(g_dir) != st);       // dropped in while the game runs
    Put("bad.txt", "hello"); Put("empty.txt", ""); Put("big.txt", std::string(CT_FILE_MAX + 1, ' ')); Put("notes.md", "no"); Put("prog.txt", std::string("MZ\0\1", 4));
    CreateDirectoryA(P("dir.txt").c_str(), nullptr);
    Put("caf\xE9.txt", Trial("a", "Sword"));
    const bool link = CreateHardLinkA(P("hard.txt").c_str(), P("Sword 1.txt").c_str(), nullptr) != 0;  // the same file under two names is just a file
    CtReadList(g_dir, &g_l);
    CHECK(g_l.n == 8 + link);
    CHECK(Find("from a friend.txt") && Find("from a friend.txt")->weapon == CtWeapon("Odachi") && Find("from a friend.txt")->steps == 1);
    for (const char* b : {"bad.txt", "empty.txt", "big.txt", "prog.txt", "caf?.txt"}) { const CtItem* i = Find(b); CHECK(i && i->weapon < 0 && i->bad.why[0]); }
    CHECK(!Find("notes.md") && !Find("dir.txt") && g_l.it[g_l.n - 1].weapon < 0 && g_l.it[0].weapon >= 0);
    for (const char* b : {"..\\x.txt", "a/b.txt", "C:x.txt", "x.ini", ".txt", "", "a:b.txt", "..txt", "x.txt\n", "con?.txt"}) { CHECK(!CtFileOk(b) && !CtLoad(g_dir, b, &t, &e) && !CtDelete(g_dir, b)); }
    // a new name
    snprintf(f, sizeof f, "from a friend.txt"); CHECK(CtRename(g_dir, f, "Moon combo ", why, sizeof why) && !strcmp(f, "Moon combo.txt") && Get("from a friend.txt").empty() && Get(f).find("title = Moon combo\n") != std::string::npos);
    snprintf(f, sizeof f, "Sword 2.txt"); CHECK(CtRename(g_dir, f, "Moon combo", why, sizeof why) && !strcmp(f, "Moon combo (2).txt") && !Get("Moon combo.txt").empty());  // never over another one
    CHECK(CtRename(g_dir, f, "What? 1/2", why, sizeof why) && !strcmp(f, "Moon combo (2).txt") && Get(f).find("title = What? 1/2\n") != std::string::npos);  // a title no file can have
    const std::string was = Get(f); CHECK(!CtRename(g_dir, f, "  ", why, sizeof why) && !CtRename(g_dir, f, "a\nweapon = Odachi", why, sizeof why) && Get(f) == was && Get("new.tmp").empty());
    snprintf(f, sizeof f, "moon combo.txt"); CHECK(CtRename(g_dir, f, "MOON COMBO", why, sizeof why) && Get("Moon combo.txt").find("title = MOON COMBO") != std::string::npos);
    snprintf(f, sizeof f, "bad.txt"); CHECK(!CtRename(g_dir, f, "x", why, sizeof why) && Get("bad.txt") == "hello");
    {  // held by another program for a moment, as a virus scanner does
        static HANDLE h; h = CreateFileA(P("Moon combo.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); CHECK(h != INVALID_HANDLE_VALUE);
        HANDLE t2 = CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(120); CloseHandle(h); return 0; }, nullptr, 0, nullptr);
        CHECK(CtDelete(g_dir, "Moon combo.txt") && Get("Moon combo.txt").empty()); WaitForSingleObject(t2, 2000); CloseHandle(t2);
        Put("Moon combo.txt", "again");
    }
    CHECK(CtDelete(g_dir, "Moon combo.txt") && Get("Moon combo.txt").empty() && !CtDelete(g_dir, "Moon combo.txt"));
}

// ---- the page

static N3PkLine g_lines[2000]; static N3PkSink g_s = {g_lines, 0, 2000};
static int SvPub(const char* n, uint32_t, const void* t, uint32_t, const char* mod) { CHECK(!strcmp(n, "page.ComboTrials") && t && !strcmp(mod, "ComboTrials")); return 1; }
static CtOrder Ordered() { CtOrder o; CtPagesOrder(&o); return o; }
static void Rows(int page) { g_s.n = 0; CtpRows(&g_ctpKit, page, &g_s); CHECK(g_s.n > 2 && g_s.n < g_s.cap); }
static void Page() {
    Nioh3CoreApi api = {}; api.version = NIOH3_CORE_API_VERSION; api.size = sizeof api; api.svc_publish = SvPub;
    CHECK(CtPagesPublish(&api));
    CtReadList(g_dir, &g_l); CtPagesList(&g_l);
    N3Pk* k = &g_ctpKit;
    // just opened: no weapon and no trial until the one in hand is read, also when he held one the last time
    const auto said = [](const char* t) { for (int i = 0; i < g_s.n; ++i) if (strstr(g_s.line[i].text, t)) return true; return false; };
    g_ctp.weapon = CtWeapon("Spear");
    CHECK(!CtPagesSeen()); Rows(CTPG_ROOT); CHECK(CtPagesSeen() && g_ctp.weapon == -1 && !said("Spear") && !said("Sword") && !said("No trial") && !said("other weapons") && !said("Choose"));
    g_ctpSince -= 3000; Rows(CTPG_ROOT); CHECK(said("Choose a weapon above.") && !said("Spear"));
    g_ctp.weapon = CtWeapon("Sword");
    Rows(CTPG_ROOT); CHECK(CtPagesSeen() && g_ctpShow == CtWeapon("Sword"));
    int at = -1; for (int i = 0; i < g_l.n; ++i) if (!strcmp(g_l.it[i].file, "Sword 1.txt")) at = i;
    CHECK(at >= 0);
    CtpAct(k, CTPG_ROOT, CTID_WEAPON, N3PG_RIGHT); CHECK(g_ctpShow == CtWeapon("Sword") + 1); Rows(CTPG_ROOT); CHECK(g_ctpShow == CtWeapon("Sword") + 1);
    CtpAct(k, CTPG_ROOT, CTID_WEAPON, N3PG_ACCEPT); Rows(CTPG_ROOT); CHECK(g_ctpShow == CtWeapon("Sword"));  // back to the one in hand
    CHECK(Ordered().what == CTO_NONE);
    CtpAct(k, CTPG_ROOT, CTID_ITEM + at, N3PG_ACCEPT); CtOrder o = Ordered(); CHECK(o.what == CTO_PLAY && !strcmp(o.file, "Sword 1.txt") && Ordered().what == CTO_NONE);
    CtpAct(k, CTPG_ROOT, CTID_RECORD, N3PG_ACCEPT); CHECK(Ordered().what == CTO_RECORD);
    g_ctp.no = "No recording and no playing: made up."; Rows(CTPG_ROOT); CHECK(strstr(g_lines[2].text, "made up") && g_lines[2].id < 0);
    CtpAct(k, CTPG_ROOT, CTID_RECORD, N3PG_ACCEPT); CtpAct(k, CTPG_ROOT, CTID_ITEM + at, N3PG_ACCEPT); g_ctpOne = g_l.it[at]; CtpAct(k, CTPG_ONE, CTID_PLAY, N3PG_ACCEPT);
    CHECK(Ordered().what == CTO_NONE && strstr(k->toast, "made up")); g_ctp.no = nullptr;
    CtpAct(k, CTPG_ROOT, CTID_ITEM + 900, N3PG_ACCEPT); CtpAct(k, CTPG_ROOT, CTID_BAD, N3PG_ACCEPT); CHECK(Ordered().what == CTO_NONE);
    for (int i = 0; i < g_l.n; ++i) if (g_l.it[i].weapon < 0) CtpAct(k, CTPG_ROOT, CTID_ITEM + i, N3PG_ACCEPT);
    CHECK(Ordered().what == CTO_NONE);                                                       // a bad file cannot be played
    CtpAct(k, CTPG_ROOT, CTID_ITEM + at, N3PG_RIGHT); CHECK(!strcmp(g_ctpOne.file, "Sword 1.txt")); Rows(CTPG_ONE);
    CtpAct(k, CTPG_ONE, CTID_DELETE, N3PG_ACCEPT); CHECK(Ordered().what == CTO_NONE && g_ctpSure);  // asks first
    CtpAct(k, CTPG_ONE, CTID_RENAME, N3PG_ACCEPT); CHECK(!g_ctpSure && !strcmp(g_ctpName, g_ctpOne.title));
    for (int i = 0; i < 60; ++i) CtpAct(k, CTPG_NAME, CTID_ERASE, N3PG_ACCEPT);
    CtpAct(k, CTPG_NAME, CTID_SAVE, N3PG_ACCEPT); CHECK(Ordered().what == CTO_NONE);          // no name
    CtpAct(k, CTPG_NAME, CTID_LETTER, N3PG_RIGHT); CtpAct(k, CTPG_NAME, CTID_LETTER, N3PG_ACCEPT); CtpAct(k, CTPG_NAME, CTID_LETTER, N3PG_LEFT); CtpAct(k, CTPG_NAME, CTID_LETTER, N3PG_ACCEPT); Rows(CTPG_NAME);
    CtpAct(k, CTPG_NAME, CTID_SAVE, N3PG_ACCEPT); o = Ordered(); CHECK(o.what == CTO_RENAME && !strcmp(o.title, "ba") && !strcmp(o.file, "Sword 1.txt"));
    for (int i = 0; i < 200; ++i) CtpAct(k, CTPG_NAME, CTID_LETTER, N3PG_ACCEPT);
    CHECK(strlen(g_ctpName) == CT_TITLE - 1);
    CtpAct(k, CTPG_ONE, CTID_DELETE, N3PG_ACCEPT); CtpAct(k, CTPG_ONE, CTID_DELETE, N3PG_ACCEPT); CHECK(Ordered().what == CTO_DELETE);
    // a code: copied, pasted, looked at, saved
    CtpAct(k, CTPG_ONE, CTID_COPY, N3PG_RIGHT); CHECK(Ordered().what == CTO_NONE); CtpAct(k, CTPG_ONE, CTID_COPY, N3PG_ACCEPT); o = Ordered(); CHECK(o.what == CTO_COPY && !strcmp(o.file, "Sword 1.txt"));
    static CtTrial t; static char code[N3CODE_TEXT]; g_ctpCodes = {&codesvc::kCodes, codesvc::Add(&kCtCode)}; CtErr e = {}; CHECK(CtLoad(g_dir, "Sword 1.txt", &t, &e) && CtCodeOf(t, code, sizeof code) > 0);
    auto has = [](const char* s) { for (int i = 0; i < g_s.n; ++i) if (strstr(g_lines[i].text, s)) return 1; return 0; };
    k->depth = 1; k->page[0] = CTPG_ROOT; fakeclip::Set(L""); CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_ACCEPT); CHECK(k->depth == 1 && strstr(k->toast, "no code for Combo Trials"));
    fakeclip::Set(L"N3CT1-abc"); CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_ACCEPT); CHECK(k->depth == 1 && strstr(k->toast, "cut off"));
    fakeclip::Set(L"N3CT7-abc"); CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_ACCEPT); CHECK(k->depth == 1 && strstr(k->toast, "newer"));
    { std::wstring s = L"```"; for (const char* c = code; *c; ++c) s += (wchar_t)*c; fakeclip::Set((s + L"```").c_str()); }
    CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_LEFT); CHECK(k->depth == 1); CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_ACCEPT); CHECK(k->depth == 2 && k->page[1] == CTPG_PASTE && !strcmp(g_ctpNew.title, t.title));
    CHECK(Ordered().what == CTO_NONE); Rows(CTPG_PASTE); CHECK(has("Weapon: Sword") && has("Style: Samurai") && has("Steps: 1") && has("Both stay") && !has("By: ") && !has("Take: "));
    strcpy(g_ctpNew.by, "Hana"); g_ctpNew.s[0].skill = 1; g_ctp.weapon = CtWeapon("Axe"); Rows(CTPG_PASTE); CHECK(has("By: Hana") && has("Take: Sword (you hold: Axe)") && has("Mid Quick 1"));
    CtpAct(k, CTPG_PASTE, CTID_CANCEL, N3PG_ACCEPT); CHECK(Ordered().what == CTO_NONE && k->depth == 1);
    CtpAct(k, CTPG_ROOT, CTID_PASTE, N3PG_ACCEPT); CtpAct(k, CTPG_PASTE, CTID_KEEP, N3PG_ACCEPT); CHECK(Ordered().what == CTO_PASTE && !strcmp(g_ctp.give.title, t.title) && k->depth == 1);
    CtPagesSay(CTPG_WHITE, "Saved: x", CtWeapon("Axe")); CHECK(!strcmp(k->toast, "Saved: x") && g_ctpShow == CtWeapon("Axe") && !g_ctpAuto);
    for (int id : {CTID_COPY, CTID_PASTE, CTID_KEEP, CTID_CANCEL}) CHECK(CtpHelp(k, CTPG_ROOT, id) && strlen(CtpHelp(k, CTPG_ROOT, id)) <= 190);
    g_ctp.busy = 2; Rows(CTPG_ROOT); CtpAct(k, CTPG_ROOT, CTID_STOP, N3PG_ACCEPT); CHECK(Ordered().what == CTO_STOP);
}
static void Clean() {
    WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(P("*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) { do if (d.cFileName[0] != '.') { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryA(P(d.cFileName).c_str()); else DeleteFileA(P(d.cFileName).c_str()); } while (FindNextFileA(h, &d)); FindClose(h); }
    RemoveDirectoryA(g_dir);
}
int main() {
    char tmp[MAX_PATH]; GetTempPathA(sizeof tmp, tmp); snprintf(g_dir, sizeof g_dir, "%sct_files_test_%lu", tmp, GetCurrentProcessId());
    Files(); Page(); Clean();
    printf("ct_files_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}

// menu_look_outfits.h - menu_look_test.cpp with the built Nioh3Outfits.dll (run_menu_look_test.py --outfits) in place of the stand-in
// fake_outfits.c: the mod's own two pages in the new look, made from a small outfit list. No game: the DLL finds no GameState tool, so
// a pick only answers why it cannot happen, and nothing is ever written to game memory.
#pragma once
#include "../../common/tests/reset_fake.h"  // the pages show "Reset this page" only with the Menu tool's service
namespace realoutfits {
static std::wstring Dll() { wchar_t p[MAX_PATH] = L""; return GetEnvironmentVariableW(L"N3_LOOK_OUTFITS", p, MAX_PATH) ? p : L""; }
static bool On() { return !Dll().empty(); }

// its files sit beside the running exe (common/engine_paths.h)
// What the loader says at a game start about the outfits' files (n3engine/src/overlay.h, WriteStatus): the tab offers no outfit that the
// game does not show.
static void Shown(const std::wstring& dir, const char* text) {
    for (const wchar_t* f : {L"Mods", L"Mods\\Outfits", L"Mods\\Outfits\\overlay"}) CreateDirectoryW((dir + f).c_str(), nullptr);
    CHECK(Write(dir + L"Mods\\Outfits\\overlay\\overlay-status.txt", text));
}
static const char* const kInGame = "active\tpackage\t5\tdinput8.dll 10.1.4\nactive\tmasks\t3\tdinput8.dll 10.1.4\n";
static void Files(const std::wstring& dir) {
    CHECK(CoreApi()->svc_publish(N3_RESET_SVC, N3_RESET_VERSION, fakereset::Api(), (uint32_t)sizeof(N3ResetApi), "Menu") == 1);  // tools load before the mods
    Shown(dir, kInGame);
    for (const wchar_t* f : {L"Nioh3Outfits.state", L"shrine-skins\\alice\\skin.json"}) DeleteFileW((dir + f).c_str());
    for (const wchar_t* f : {L"shrine-skins", L"shrine-skins\\alice"}) CreateDirectoryW((dir + f).c_str(), nullptr);
    CHECK(Write(dir + L"shrine-outfits.tsv",
        "outfit\talice\tAlice\tF\tReplaces: Thief's Cuirass (F)\t\t0df9:11111111,2b2f:22222222\tlooks-checked\t\n"
        "outfit\tyorha\tYoRHa\tFM\tReplaces: Thief's Greaves\t\t2b2f:33333333,09a9:44444444\tlooks-checked\t\n"
        "outfit\told\tOld\tF\tr\t1:0df9\n"));
    CHECK(Write(dir + L"shrine-skins\\alice\\skin.json", "{\"slug\":\"alice\",\"bodyHide\":0,\"bodyShow\":0}"));
    CHECK(Write(dir + L"shrine-outfit-body.tsv",
        "v\t1\nregion\tneck\tNeck\tTorso\t00000010\nregion\tchest\tChest & upper back\tTorso\t00000020\nregion\thands\tHands\tArms\t00000005\n"
        "region\tknees\tKnees\tLegs\t04400000\nregion\tbit7\tOther (bit 7)\tAdvanced\t00000080\n"
        "skin\talice\tAlice\t00000000\t00000000\t7fffffff\t00000000\nop\talice\t0\taaaa0001\t7fffffff\t00000000\nrow\t0\taaaa0001\t00003ff0\t7fffffff\n"));
}

static const lookview::Row* Row(const char* label, int kind = -1) {
    for (const auto& r : look::g_posted.rows) if (r.label.rfind(label, 0) == 0 && (kind < 0 || r.kind == kind)) return &r;
    return nullptr;
}
static bool Fresh() {  // the mod's worker may hold the page for a moment: the menu asks again next frame
    for (int i = 0; i < 400 && (i < 30 || hostclick::Walking()); ++i) { DrainMouseHostSteps(); OnPresentImpl(); Sleep(3); }
    return Settle();
}
static bool ClickRow(const char* label) {  // one click: the cursor walks to the row and presses it
    const lookview::Row* r = Row(label);
    return r && Click(N3MU_HIT_ROW, r->id) && Fresh();
}
static void Print(const char* what) {
    printf("%s\n", what);
    for (const auto& r : look::g_posted.rows)
        printf("  %d%s %s | %s | %s\n", r.kind, r.flags & N3MU_F_CHILD ? " in" : "", r.label.c_str(), r.note.c_str(), r.value.c_str());
}

// On in Mod Forge, but not in the game: both pages say so and offer nothing to wear, and come back when the game shows them.
static void NotInGame(const std::wstring& dir) {
    static const char* const kSays = "Not shown in the game, open Mod Forge once";
    static const struct { const char *text, *why; } kCases[] = {
        {"off\tpackage\tstale\tpackage\\root.rdb changed. Open Mod Forge once\nactive\tmasks\t3\tx\n", "a game update"},
        {"off\tpackage\tloader\tno ASI loader with virtual files\n", "mod loader"}, {"empty\n", "not built"}};
    for (const auto& c : kCases) {
        Shown(dir, c.text);
        CHECK(OpenTabDest(kOutfitsTabRow, "test") && Fresh());
        CHECK(Row(kSays) && !Row("Full sets") && !Row("Alice") && look::g_posted.helpText.find(c.why) != std::string::npos);
        CHECK(OpenTabDest(kOutfitBodyTabRow, "test") && Fresh());
        CHECK(Row(kSays) && !Row("Outfit") && !Row("Neck"));
    }
    Print("Outfit Body, not in the game:");
    Shown(dir, kInGame);
    CHECK(OpenTabDest(kOutfitsTabRow, "test") && Fresh() && !Row(kSays) && Row("Full sets (2)", N3MU_ROW_GROUP));
    CHECK(OpenTabDest(kOutfitBodyTabRow, "test") && Fresh() && !Row(kSays) && Row("Neck"));
}

// menu open, the paint thread running; dir = the exe's folder
static void Run(const std::wstring& dir) {
    CHECK(OpenTabDest(kOutfitsTabRow, "test") && g_rematchPage && Fresh());
    CHECK(!HostWindowed());  // the whole list at once (pages v4 copy_lines)
    Print("Outfits:");
    const lookview::Row* head = Row("Head (1)", N3MU_ROW_GROUP);
    const lookview::Row* alice = Row("Alice - Head");
    CHECK(Row("Full sets (2)", N3MU_ROW_GROUP) && head && !head->on && !alice && !Row("Alice (2 pieces)"));  // every section starts closed
    const size_t shut = look::g_posted.rows.size();
    CHECK(ClickRow("Head (1)"));
    head = Row("Head (1)", N3MU_ROW_GROUP), alice = Row("Alice - Head");
    CHECK(head && head->on && alice && (alice->flags & N3MU_F_CHILD) && alice->kind == N3MU_ROW_SWITCH && !alice->on && look::g_posted.rows.size() == shut + 1);
    CHECK(ClickRow("Head (1)") && look::g_posted.rows.size() == shut && !Row("Alice - Head"));  // folded by the mod itself
    CHECK(OpenTabDest(kOutfitBodyTabRow, "test") && Fresh() && OpenTabDest(kOutfitsTabRow, "test") && Fresh() && ClickRow("Head (1)") && ClickRow("Full sets (2)"));
    CHECK(OpenTabDest(kOutfitBodyTabRow, "test") && Fresh() && OpenTabDest(kOutfitsTabRow, "test") && Fresh() && Row("Alice - Head"));  // what the player opened stays open
    Print("Outfits, two sections open:");
    CHECK(ClickRow("Alice - Head") && look::g_posted.toast.find("GameState tool") != std::string::npos);
    CHECK(OpenTabDest(kOutfitBodyTabRow, "test") && Fresh());
    Print("Outfit Body:");
    const lookview::Row* who = Row("Outfit");
    const lookview::Row* adv = Row("Advanced", N3MU_ROW_GROUP);
    CHECK(who && who->kind == N3MU_ROW_CHOICE && who->value == "Alice" && Row("Torso", N3MU_ROW_HEADER) && Row("Neck") && Row("Neck")->kind == N3MU_ROW_SWITCH);
    CHECK(adv && !adv->on && ClickRow("Advanced"));
    adv = Row("Advanced", N3MU_ROW_GROUP);
    const lookview::Row *bit = Row("Other (bit 7)"), *reset = Row("Reset this page");
    CHECK(adv && adv->on && bit && (bit->flags & N3MU_F_CHILD) && reset && !(reset->flags & N3MU_F_CHILD));
    NotInGame(dir);
    // the mod's worker works right after every press: a tab press in that moment is not lost
    int lost = 0, dead = 0;
    for (int i = 0; i < 200; ++i) {
        const int to = i & 1 ? kOutfitBodyTabRow : kOutfitsTabRow;
        if (!OpenTabDest(to, "test")) { ++lost; OpenTabDest(to, "test"); }
        for (int k = 0; k < 100 && !(g_rematchView.flags & rmb::Open); ++k) { OnPresentImpl(); Sleep(1); }
        dead += !(g_rematchPage && g_hostTab == to && (g_rematchView.flags & rmb::Open));
        Sleep((DWORD)(i % 4));
    }
    if (lost || dead) { printf("FAIL of 200 tab presses %d were lost, %d pages stayed shut\n", lost, dead); ++g_bad; }
    CloseRematchHostPage();
}
}  // namespace realoutfits

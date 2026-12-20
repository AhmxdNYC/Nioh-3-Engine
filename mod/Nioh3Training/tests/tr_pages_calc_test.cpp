// tr_pages_calc_test.cpp - Training's own menu tabs, pure rules (training/menu/tr_pages_calc.h): list order and filter stops, the
// summon list order, the favorites file and its one-time copy from Boss Rematch's file, the title line.
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 tests/tr_pages_calc_test.cpp -o build/tr_pages_calc_test.exe
#include <cstdio>
#include "../../training/menu/tr_pages_calc.h"

static int g_fail = 0;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static n3cat::Row MakeRow(const char* id, const char* name, const char* region, n3cat::Route route, uint16_t mission, uint32_t start) {
    n3cat::Row r;
    snprintf(r.id, sizeof r.id, "%s", id);
    snprintf(r.name, sizeof r.name, "%s", name);
    snprintf(r.region, sizeof r.region, "%s", region);
    r.route = route; r.missionId = mission; r.fightStart = start;
    return r;
}

int main() {
    std::vector<n3cat::Row> rows;
    rows.push_back(MakeRow("R01", "yamagata Masakage", "Sengoku", n3cat::kR, 0x100, 7));
    rows.push_back(MakeRow("R02", "Ashiya Doman", "Heian", n3cat::kR, 0x101, 0));      // no start point: no arena row
    rows.push_back(MakeRow("E01", "Picture Scroll", "Sengoku", n3cat::kE, 0, 0));       // a scroll fight: neither list
    rows.push_back(MakeRow("X01", "Tesso", "Edo", n3cat::kX, 0x102, 9));                // open world: Choose a boss only
    rows.push_back(MakeRow("R03", "Benkei", "Heian", n3cat::kR, 0x103, 5));
    rows.push_back(MakeRow("W01", "Scroll arena", "Waves", n3cat::kE, 0, 3));         // a Picture Scroll arena: neither list (no scroll trip)
    n3cat::ListCycle c;
    n3cat::BuildListCycle(rows, c, false, false);
    EXPECT(c.Kind(0) == 0 && c.Kind(1) == 1);
    auto noFav = [](size_t) { return false; };

    // Choose a boss: mission id and not a scroll fight; A-Z by name, case-insensitive
    std::vector<int> b = trp::ListItems(rows, c, 0, 0x80000, trp::TrainHereRow, noFav);
    EXPECT(b.size() == 4);
    EXPECT(b[0] == 0x80000 + 1 && b[1] == 0x80000 + 4 && b[2] == 0x80000 + 3 && b[3] == 0x80000 + 0);  // Ashiya, Benkei, Tesso, yamagata
    // Choose an arena: start point, not X / E
    std::vector<int> a = trp::ListItems(rows, c, 0, 0x40000, trp::TrainingArenaRow, noFav);
    EXPECT(a.size() == 2 && a[0] == 0x40000 + 4 && a[1] == 0x40000 + 0);
    // favorites first, A-Z inside each part; the Favorites stop lists only them
    auto favYama = [](size_t i) { return i == 0; };
    a = trp::ListItems(rows, c, 0, 0x40000, trp::TrainingArenaRow, favYama);
    EXPECT(a.size() == 2 && a[0] == 0x40000 + 0 && a[1] == 0x40000 + 4);
    int favStop = -1;
    for (int s = 0; s < c.Stops(); ++s) if (c.Kind(s) == 4) favStop = s;
    EXPECT(favStop > 0);
    a = trp::ListItems(rows, c, favStop, 0x40000, trp::TrainingArenaRow, favYama);
    EXPECT(a.size() == 1 && a[0] == 0x40000);
    // an era stop: only that era's rows
    int heian = -1;
    for (int s = 0; s < c.Stops(); ++s) if (c.Kind(s) == 2 && !strcmp(c.Label(s), "Heian")) heian = s;
    EXPECT(heian > 0);
    b = trp::ListItems(rows, c, heian, 0x80000, trp::TrainHereRow, noFav);
    EXPECT(b.size() == 2 && b[0] == 0x80000 + 1 && b[1] == 0x80000 + 4);
    // Multi: only a row whose generated roster has more than one member (none of these test ids has one)
    b = trp::ListItems(rows, c, 1, 0x80000, trp::TrainHereRow, noFav);
    EXPECT(b.empty());
    EXPECT(n3cat::RosterMembers("no-such-id") == 0);
    // the Picture Scroll arena row (Waves) is in neither Training list: the Trips tool has no scroll trip (rules 3 / 13)
    EXPECT(!trp::TrainHereRow(rows[5]) && !trp::TrainingArenaRow(rows[5]));

    // Add a boss: one case-insensitive A-Z list over catalogue rows and roster-only names, catalogue first on equal names
    std::vector<std::pair<std::string, int>> sm = {{"Yamagata", 1}, {"kajiwara Kagetoki", 2}, {"Benkei", 3}, {"benkei", 4}};
    trp::SummonOrder(sm);
    EXPECT(sm[0].second == 3 && sm[1].second == 4 && sm[2].second == 2 && sm[3].second == 1);

    // favorites: Training's own 'T' lines only; damaged lines dropped
    std::set<std::string> f;
    trp::FavParse("T R01\r\nB R02\r\nT bad id!\r\nT R03\n", f);
    EXPECT(f.size() == 2 && f.count("T R01") && f.count("T R03"));
    EXPECT(trp::FavText(f) == "T R01\r\nT R03\r\n");
    EXPECT(trp::FavKey('T', "R05") == "T R05");
    EXPECT(!trp::FavIdOk("") && !trp::FavIdOk("a b") && trp::FavIdOk("R_01-x"));
    // one-time copy from Boss Rematch's file: only when Training has none, only the 'T' lines
    EXPECT(trp::FavMigrate(false, "B R01\r\nT R03\r\nT R01\r\n") == "T R01\r\nT R03\r\n");
    EXPECT(trp::FavMigrate(true, "T R03\r\n").empty());   // Training's file exists: never overwritten
    EXPECT(trp::FavMigrate(false, "B R01\r\n").empty());  // no Training favorites in it: nothing written
    EXPECT(trp::FavMigrate(false, "").empty());

    // the title line players know: "<page> (<version>) - <status>"
    char t[112];
    trp::TitleLine(t, sizeof t, "Training", "1.5.6", "ready");
    EXPECT(!strcmp(t, "Training (1.5.6) - ready"));
    trp::TitleLine(t, sizeof t, "Player settings", "1.5.6", nullptr);
    EXPECT(!strcmp(t, "Player settings (1.5.6) - ready"));

    if (g_fail) { printf("tr_pages_calc_test: %d failure(s)\n", g_fail); return 1; }
    printf("tr_pages_calc_test: ok\n");
    return 0;
}

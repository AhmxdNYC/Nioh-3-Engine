// rows_golden_test.cpp - both pages show exactly what was recorded: the states of rows_scenarios.h are played on the page code and every
// row, value, color, help text, press and status line is compared with fixtures/rows_recorded.txt. No game.
//   rows_golden_test <fixtures folder> [record]   (record: write the file anew after a wanted change, then read its diff)
#define _CRT_SECURE_NO_WARNINGS
#include <cstdlib>
#include <string>
#include "../../common/tests/reset_fake.h"
#include "../outfits_help.h"
#include "rows_scenarios.h"

struct New {
    ofpage::Rows rows;
    int page = 0, sel = -1;
    void Fill() { ofpage::Build(page, sel, rows); }
    void Page(int w) { page = w; sel = -1; Select(0); }
    int Rows() { Fill(); return rows.n; }
    bool Select(int i) {
        Fill();
        for (int k = 0; k < rows.n; ++k)
            if (rows.r[k].id >= 0 && i-- == 0) { sel = rows.r[k].id; return true; }
        return false;
    }
    std::string Line(int i) {
        const ofpage::Row& r = rows.r[i];
        const bool s = r.id >= 0 && r.id == sel;
        char lc[8] = "-", b[600];
        if (!s) snprintf(lc, sizeof lc, "%06X", r.lc);
        snprintf(b, sizeof b, "%d|%s|%s|%s|%s|%06X", s, r.label, r.state, r.value, lc, r.vc);
        return b;
    }
    void Act(int d) { ofpage::Act(sel, d); }
    void Help(char (&w)[320], char (&e)[320]) {
        ofpage::Help h;
        ofpage::Explain(sel, outfits::g_status, outfitbody::g_status, h);
        snprintf(w, sizeof w, "%s", h.what);
        snprintf(e, sizeof e, "%s", h.effect);
    }
};

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    FILE* f = nullptr;
    if (tmpfile_s(&f) || !f) return 2;
    static const N3ResetOwner owner = {sizeof owner, 0, "Outfits", "Outfits", nullptr, ofpage::OutfitsDiffer, ofpage::OutfitsReset, nullptr};
    ofpage::g_reset = {fakereset::Api(), fakereset::Api()->add(&owner), &owner};
    static New n;
    scen::Run(n, f, argv[1]);
    std::string now;
    char b[4096];
    rewind(f);
    for (size_t k; (k = fread(b, 1, sizeof b, f)) > 0;) now.append(b, k);
    fclose(f);
    const std::string file = std::string(argv[1]) + "/rows_recorded.txt";
    if (argc > 2 && !strcmp(argv[2], "record")) {
        if (fopen_s(&f, file.c_str(), "wb") || !f) return 2;
        fwrite(now.data(), 1, now.size(), f);
        fclose(f);
        printf("rows_golden_test: recorded\n");
        return 0;
    }
    const std::string was = scen::ReadAll(file.c_str());
    int bad = was.size() < 1000, line = 0;
    std::string state;
    for (size_t i = 0, j = 0; i < was.size() || j < now.size();) {
        const size_t a = was.find('\n', i), c = now.find('\n', j);
        std::string x = i < was.size() ? was.substr(i, a - i) : "(end)", y = j < now.size() ? now.substr(j, c - j) : "(end)";
        if (!x.empty() && x.back() == '\r') x.pop_back();
        if (!y.compare(0, 3, "== ")) state = y;
        ++line;
        if (x != y && ++bad <= 10) printf("FAIL line %d (%s)\n  recorded: %s\n  now:      %s\n", line, state.c_str(), x.c_str(), y.c_str());
        i = a == std::string::npos ? was.size() : a + 1;
        j = c == std::string::npos ? now.size() : c + 1;
    }
    printf("rows_golden_test: %s (%d lines compared)\n", bad ? "FAIL" : "ok", line);
    return bad ? 1 : 0;
}

// autocfg_test.cpp - offline proof for shared/n3autocfg.h (TASK #197722): ini/yaml -> menu rows, byte-exact writes.
// Build: cl /nologo /EHsc /std:c++17 /W4 /Od /UNDEBUG autocfg_test.cpp
// Run:   autocfg_test.exe [file.ini|file.yaml ...]   extra files: parse, list rows, then flip/step every editable row
//        on a copy in memory and check that only that value's bytes changed (real third-party files, read only).
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../n3autocfg.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

static const n3ac::Item* Find(const std::vector<n3ac::Item>& v, const char* key) {
    for (auto& it : v) if (it.kind != n3ac::kHeader && it.key == key) return &it;
    return nullptr;
}
// every byte outside [pos, pos+oldLen) equal, before and after
static bool OnlySpanChanged(const std::string& a, const std::string& b, size_t pos, size_t oldLen, const std::string& nv) {
    if (b.size() != a.size() - oldLen + nv.size()) return false;
    return a.compare(0, pos, b, 0, pos) == 0 && b.compare(pos, nv.size(), nv) == 0 &&
           a.compare(pos + oldLen, std::string::npos, b, pos + nv.size(), std::string::npos) == 0;
}

static void Synthetic() {
    const std::string ini =
        "\xEF\xBB\xBF; header comment\r\n"
        "; =====\r\n"
        "\r\n"
        "[General]\r\n"
        "; Master enable switch (1 = enabled, 0 = disabled)\r\n"
        "Enabled=1\r\n"
        "LogFirstN=0\r\n"
        "; Gamepad aim mode:\r\n"
        ";   DoubleTap = double tap LT\r\n"
        ";   Toggle_LTRT = legacy toggle\r\n"
        "AimMode=DoubleTap\r\n"
        "AimWindowMs = 280   ; inline note\r\n"
        "Scale=0.50\r\n"
        "Steer=180.0\r\n"
        "Key=LAlt\r\n"
        "SeId=0x0B356E6B\r\n"
        "UseLegacy=0\r\n"
        "[Other]\r\n"
        "Enabled=true\r\n";
    auto v = n3ac::Parse(ini, "X.ini");
    CHECK(v.size() == 12, "ini: 2 headers + 10 rows");
    CHECK(v[0].kind == n3ac::kHeader && v[0].group == "General", "ini: section is a header");
    const n3ac::Item* en = Find(v, "Enabled");
    CHECK(en && en->kind == n3ac::kBool && en->help.find("Master enable") == 0, "ini: Enabled=1 toggle with its comment as help");
    CHECK(Find(v, "LogFirstN")->kind == n3ac::kInt, "ini: LogFirstN=0 is a number, not a toggle");
    CHECK(Find(v, "UseLegacy")->kind == n3ac::kBool, "ini: UseLegacy=0 toggle (Use prefix)");
    const n3ac::Item* aim = Find(v, "AimMode");
    CHECK(aim && aim->kind == n3ac::kEnum && aim->options.size() == 2, "ini: AimMode enum from its comment words");
    CHECK(n3ac::Next(*aim, 1) == "Toggle_LTRT" && n3ac::Next(*aim, -1) == "Toggle_LTRT", "ini: enum cycles both ways");
    const n3ac::Item* win = Find(v, "AimWindowMs");
    {
        auto noted = n3ac::ParseIni("[A]\n; How fast.\n; Type: number\nSpeed=1\n; Type: of the day\nOther=2\n");
        auto* sp = Find(noted, "Speed");
        auto* ot = Find(noted, "Other");
        CHECK(sp && sp->help == "How fast." && sp->value == "1", "ini: the Type line for Mod Forge is no help text");
        CHECK(ot && ot->help == "Type: of the day", "ini: any other comment starting with Type stays help");
    }
    CHECK(win && win->value == "280" && win->help == "inline note", "ini: inline ; comment is help, not value");
    CHECK(n3ac::Next(*win, 1) == "290" && n3ac::Next(*win, -1) == "270", "ini: int step 10 at 280");
    CHECK(n3ac::Next(*Find(v, "Scale"), 1) == "0.51", "ini: float keeps its decimals");
    CHECK(n3ac::Next(*Find(v, "Steer"), -1) == "170.0", "ini: float step 10 at 180");
    CHECK(Find(v, "Key")->kind == n3ac::kText && !n3ac::Editable(*Find(v, "Key")), "ini: plain text is read only");
    CHECK(Find(v, "SeId")->kind == n3ac::kText, "ini: hex stays text (not damaged by a step)");
    CHECK(n3ac::Next(*en, 0) == "0" && n3ac::Next(*en, 1) == "", "ini: A flips a toggle, Right on an ON toggle does nothing");
    // the second Enabled (in [Other]) is a separate row; true/false style kept
    const n3ac::Item* en2 = nullptr;
    for (auto& it : v) if (it.group == "Other" && it.key == "Enabled") en2 = &it;
    CHECK(en2 && n3ac::Next(*en2, 0) == "false", "ini: true/false style kept");
    std::string t = ini;
    CHECK(n3ac::SetValue(t, "X.ini", *en2, "false"), "ini: write [Other] Enabled");
    CHECK(OnlySpanChanged(ini, t, en2->vpos, en2->vlen, "false"), "ini: only that value's bytes changed");
    CHECK(n3ac::Parse(t, "X.ini")[1].value == "1", "ini: [General] Enabled untouched");
    std::string t2 = ini;
    CHECK(n3ac::SetValue(t2, "X.ini", *win, "290") && OnlySpanChanged(ini, t2, win->vpos, win->vlen, "290"), "ini: inline comment kept on write");
    CHECK(t2.find("AimWindowMs = 290   ; inline note\r\n") != std::string::npos, "ini: spacing + comment kept");
    CHECK(!n3ac::SetValue(t2, "X.ini", *win, "1\r\nEvil=1"), "ini: a value with a line break is refused");

    const std::string yml =
        "# options\n"
        "general:\n"
        "  writes: live            # live = apply to the game; dry = only log\n"
        "  menu_key: F5            # opens the window\n"
        "  spirit_samurai: 219     # second spirit\n"
        "  spirit_hold: no         # yes = only while held\n"
        "  nioh2_folder: \"\"        # folder\n"
        "items:\n"
        "  additional_flick: on    # CT 53 Additional flick inputs\n"
        "  living_weapon:\n"
        "    enabled: on    # CT 342 Living Weapon\n"
        "    odachi_alt: off   # CT 346 Odachi\n"
        "  list:\n"
        "    - a\n"
        "  after_list: off\n";
    auto y = n3ac::Parse(yml, "SkillMod.yaml");
    const n3ac::Item* wr = Find(y, "writes");
    CHECK(wr && wr->kind == n3ac::kEnum && wr->group == "general" && n3ac::Next(*wr, 1) == "dry", "yaml: writes live/dry enum");
    CHECK(Find(y, "menu_key")->kind == n3ac::kText, "yaml: F5 read only text");
    CHECK(Find(y, "spirit_samurai")->kind == n3ac::kInt, "yaml: int");
    CHECK(Find(y, "spirit_hold")->kind == n3ac::kBool && n3ac::Next(*Find(y, "spirit_hold"), 0) == "yes", "yaml: yes/no toggle");
    CHECK(Find(y, "nioh2_folder")->kind == n3ac::kText, "yaml: quoted string text");
    const n3ac::Item* lwen = Find(y, "enabled");
    CHECK(lwen && lwen->group == "items > living_weapon" && lwen->label == "Living Weapon (all)", "yaml: nested enabled labelled by its parent");
    CHECK(Find(y, "additional_flick")->label == "Additional flick inputs", "yaml: slug key named by its comment");
    CHECK(Find(y, "odachi_alt")->group == "items > living_weapon", "yaml: nested group path");
    CHECK(Find(y, "after_list") && Find(y, "after_list")->group == "items", "yaml: list skipped, next key back in items");
    std::string ty = yml;
    const n3ac::Item* oa = Find(y, "odachi_alt");
    CHECK(n3ac::SetValue(ty, "SkillMod.yaml", *oa, "on") && OnlySpanChanged(yml, ty, oa->vpos, oa->vlen, "on"), "yaml: byte-exact write");
    CHECK(ty.find("    odachi_alt: on   # CT 346 Odachi\n") != std::string::npos, "yaml: comment + spacing kept");
    CHECK(n3ac::detail::Humanize("EnableSuperArmor") == "Enable Super Armor" && n3ac::detail::Humanize("HUDScale") == "HUD Scale", "labels");
}

static void RealFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::printf("FAIL: cannot read %s\n", path); ++g_fail; return; }
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    const auto v = n3ac::Parse(text, path);
    int heads = 0, edit = 0, ro = 0;
    for (auto& it : v) (it.kind == n3ac::kHeader ? heads : n3ac::Editable(it) ? edit : ro)++;
    std::printf("== %s: %zu bytes, %d groups, %d editable rows, %d read-only rows\n", path, text.size(), heads, edit, ro);
    static const char* kn[] = {"head", "bool", "int", "float", "enum", "text"};
    for (auto& it : v)
        std::printf("   %-5s %-28s %-44s %s\n", kn[it.kind], it.group.substr(0, 28).c_str(), it.label.c_str(), n3ac::Shown(it).c_str());
    int ok = 0;
    for (auto& it : v) {
        if (!n3ac::Editable(it)) continue;
        const std::string nv = n3ac::Next(it, it.kind == n3ac::kBool ? 0 : 1);
        if (nv.empty()) continue;
        std::string t = text;
        const bool w = n3ac::SetValue(t, path, it, nv);
        const bool only = w && OnlySpanChanged(text, t, it.vpos, it.vlen, nv);
        bool reread = false;
        for (auto& r : n3ac::Parse(t, path)) reread = reread || (r.group == it.group && r.key == it.key && r.nth == it.nth && r.value == nv);
        if (only && reread) ++ok;
        else std::printf("FAIL: %s [%s] %s -> %s\n", path, it.group.c_str(), it.key.c_str(), nv.c_str());
        CHECK(only && reread, "real file: one value changed, read back");
    }
    std::printf("   %d/%d editable rows written byte-exact and read back\n", ok, edit);
}

int main(int argc, char** argv) {
    Synthetic();
    for (int i = 1; i < argc; ++i) RealFile(argv[i]);
    std::printf("autocfg_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

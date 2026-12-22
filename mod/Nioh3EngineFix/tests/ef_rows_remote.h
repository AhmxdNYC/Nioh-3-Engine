// ef_rows_remote.h - "menu set <row> <value>" (virtual pad pipe) on every row that moved to Engine Fix's section, as text: the reply,
// what the ini holds after a save, what is refused. ef_rows_remote_test.cpp runs it on the real menu with the section and compares with
// tests/golden/ef_rows_remote_<page>.txt, written by the same run over the menu before that page's rows moved.
// D: int Run(const RemoteCmd&, std::string& reply)   void Save()   void Gone()  (nothing of the page found in the game)
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// The line as the pipe's owner (TestKit) reads it, refusals word for word: what reaches the menu is a name and a number.
struct RemoteCmd {
    bool set = false;
    char key[48] = {};
    int value = 0;
    const char* refused = nullptr;
};
inline RemoteCmd ParseRemote(const char* line) {
    RemoteCmd c;
    char verb[8] = {}, v[16] = {}, more[2] = {};
    const int n = sscanf_s(line, "menu %7s %47s %15s %1s", verb, (unsigned)sizeof verb, c.key, (unsigned)sizeof c.key, v, (unsigned)sizeof v, more, (unsigned)sizeof more);
    c.set = !strcmp(verb, "set");
    if (n != (c.set ? 3 : 2)) { c.refused = "usage: menu get <KEY> | menu set <KEY> <value|on|off>"; return c; }
    if (!c.set) return c;
    char* e = nullptr;
    c.value = !strcmp(v, "on") ? 1 : !strcmp(v, "off") ? 0 : (int)strtol(v, &e, 10);
    if (e && (e == v || *e)) c.refused = "menu set value must be an integer or on/off";
    return c;
}

struct RemoteRow {
    const char* name;       // what the player of the pipe types
    const char* ini[6][2];  // {section, key} it is saved under
    int id = -1;            // the menu's place, for presses and the reset (RowsPage)
};
static const RemoteRow kRemoteGame[] = {
    {"VRR", {{"Patches", "VRR"}}},
    {"HitStopFix", {{"VRR", "HitStopFix"}}},
    {"maxlatency", {{"Latency", "MaxFrameLatency"}}},
    {"FrameWarp", {{"Latency", "FrameWarp"}}},
    {"WorkerCap", {{"Patches", "WorkerCap"}}},
    {"P12", {{"Patches", "P12"}}},
};

// One family of switches: the first of them (W6) gets every value and press, the others a few.
inline bool Brief(const RemoteRow& r) { return r.id > menu::kXW6 && r.id <= menu::kXPCM; }

// the CPU page and the experimental switches; include after menu.cpp ("using namespace menu")
static const RemoteRow kRemoteCpu[] = {
    {"W3", {{"Patches", "W3"}}, kW3},
    {"W3mode", {{"Patches", "W3WineSleep"}}, kW3Mode},
    {"R1", {{"Tuning", "R1_TimeoutMs"}, {"Patches", "R1"}}, kR1},
    {"L1", {{"Patches", "L1"}}, kL1},
    {"WK", {{"Patches", "WK"}}, kWk},
    {"W6", {{"Patches", "W6"}}, kXW6},
    {"B", {{"Patches", "B"}}, kXB},
    {"PP", {{"Patches", "PP"}}, kXPP},
    {"FPC", {{"Patches", "FPC"}}, kXFPC},
    {"AABB", {{"Patches", "AABB"}}, kXAABB},
    {"M1", {{"Patches", "M1"}}, kXM1},
    {"X1", {{"Patches", "X1"}}, kXX1},
    {"E1", {{"Patches", "E1"}}, kXE1},
    {"M2", {{"Patches", "M2"}}, kXM2},
    {"J1", {{"Patches", "J1"}}, kXJ1},
    {"S1", {{"Patches", "S1"}}, kXS1},
    {"IK", {{"Patches", "IK"}}, kXIK},
    {"TS", {{"Patches", "TS"}}, kXTS},
    {"WakeStats", {{"Patches", "WakeStats"}}, kXWS},
    {"ED", {{"Patches", "ED"}}, kXED},
    {"GF", {{"Patches", "GF"}}, kXGF},
    {"WL", {{"Patches", "WL"}}, kXWL},
    {"WG", {{"Patches", "WG"}}, kXWG},
    {"TG", {{"Patches", "TG"}}, kXTG},
    {"DS", {{"Patches", "DS"}}, kXDS},
    {"LK", {{"Patches", "LK"}}, kXLK},
    {"CP", {{"Patches", "CP"}}, kXCP},
    {"SPF", {{"Patches", "SPF"}}, kXSPF},
    {"MQ", {{"Patches", "MQ"}}, kXMQ},
    {"PT1", {{"Patches", "PT1"}}, kXPT1},
    {"DL", {{"Patches", "DL"}}, kXDL},
    {"DQ", {{"Patches", "DQ"}}, kXDQ},
    {"P1E7", {{"Patches", "P1E7"}}, kXP1E7},
    {"MA", {{"Patches", "MA"}}, kXMA},
    {"BPO", {{"Patches", "BPO"}}, kXBPO},
    {"W1B", {{"Patches", "W1B"}}, kXW1B},
    {"RPA", {{"Patches", "RPA"}}, kXRPA},
    {"AS", {{"Patches", "AS"}}, kXAS},
    {"PJH", {{"Patches", "PJH"}}, kXPJH},
    {"VSMA", {{"Patches", "VSMA"}}, kXVSMA},
    {"LPVR", {{"Patches", "LPVR"}}, kXLPVR},
    {"SKYR", {{"Patches", "SKYR"}}, kXSKYR},
    {"FOGT", {{"Patches", "FOGT"}}, kXFOGT},
    {"CLDR", {{"Patches", "CLDR"}}, kXCLDR},
    {"PCM", {{"Patches", "PCM"}}, kXPCM},
    {"(L1 on Proton)", {{"Patches", "L1OnWine"}}, kL1Wine},  // the pipe has no name for it: "L1" is the live one
};
// the Frame Gen page
static const RemoteRow kRemoteFg[] = {
    {"F1", {{"Patches", "FG"}}, kF1},
    {"FgQueue", {{"Patches", "FgQueue"}}, kFgQueue},
    {"(F1 on Proton)", {{"Patches", "FGOnWine"}}, kFgWine},  // the pipe has no name for it: "F1" is the live one
    {"FG", {}, kFg},    // shown only
    {"FWP", {}, kFwp},  // never shown
};
// What the game had at the start, the same for the menu before and after: live = every patch is in with its switch, else only what
// the ini says for the next start. Fills the ini too.
struct CpuGame {
    long w3 = 1, w3Sleep = 1, l1 = 1;
    long fg = 1;
    uint32_t r1 = 2, wk = 1, exp[efrows::kNumExp] = {};
    void Start(efrows::RowHost& h, const std::wstring& ini, bool live) {
        std::string text = "[Patches]\r\nW3=1\r\nW3WineSleep=1\r\nL1=1\r\nWK=1\r\nR1=-1\r\nL1OnWine=-1\r\nFG=1\r\nFGOnWine=-1\r\nFgQueue=2\r\n";
        h.wine = h.knownBuild = true;
        h.l1OnWine = h.fgOnWine = 1;
        h.fgQueue = 2;
        h.base = reinterpret_cast<decltype(h.base)>(GetModuleHandleW(nullptr));  // the readouts need the game; nothing here reads it
        if (live) { h.w3Enable = &w3; h.w3UseSleep = &w3Sleep; h.l1Enable = &l1; h.r1Timeout = &r1; h.wkEnable = &wk; h.fgEnable = &fg; }
        for (int e = 0; e < efrows::kNumExp; ++e) {
            const bool automatic = e == efrows::kExpW6 || e == efrows::kExpGF || e == efrows::kExpMQ;
            const int v = automatic ? 1 : e % 3;
            h.exp[e].ini = v;
            h.exp[e].applied = live || e % 2;
            exp[e] = v == 1;
            h.exp[e].enable = live ? &exp[e] : nullptr;
            char line[48];
            WideCharToMultiByte(CP_UTF8, 0, kExpIniKey[e], -1, line, 16, nullptr, nullptr);
            text += std::string(line) + "=" + (automatic ? "-1" : std::to_string(v)) + "\r\n";
        }
        text += "[Tuning]\r\nR1_TimeoutMs=2\r\n";
        FILE* f = _wfopen(ini.c_str(), L"wb");
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
    }
};
// the file the Game run starts with
static const char kRemoteIni[] =
    "[Patches]\r\nVRR=1\r\nWorkerCap=0\r\nP12=0\r\n[VRR]\r\nHitStopFix=1\r\n[Latency]\r\nMaxFrameLatency=-1\r\nFrameWarp=0\r\n";

inline std::string RemoteIni(const std::wstring& ini, const char* s, const char* k) {
    char b[64];
    std::string file;
    for (wchar_t c : ini) file += (char)c;  // the test's own ASCII path
    GetPrivateProfileStringA(s, k, "(none)", b, sizeof b, file.c_str());
    return b;
}
template <class D>
std::string RemotePage(D& d, const std::wstring& ini, const RemoteRow* rows, size_t n) {
    std::string out;
    auto run = [&](const std::string& line) {
        const RemoteCmd c = ParseRemote(line.c_str());
        out += line + ": ";
        if (c.refused) { out += std::string("refused, ") + c.refused + "\n"; return; }
        std::string reply;
        const int rc = d.Run(c, reply);
        out += std::string(rc ? "refused, " : "ok, ") + reply;
    };
    for (size_t i = 0; i < n; ++i) {
        const std::string name = rows[i].name;
        run("menu get " + name);
        out += "\n";
        for (const char* v : {"on", "off", "0", "1", "2", "3", "5", "6", "12", "16", "31", "40", "99", "-1", "-7", "1", "0"}) {
            if (Brief(rows[i]) && strchr("356149", v[0]) && strcmp(v, "1")) continue;
            run("menu set " + name + " " + v);
            d.Save();
            for (const auto& k : rows[i].ini)
                if (k[0]) out += std::string(" | [") + k[0] + "] " + k[1] + " = " + RemoteIni(ini, k[0], k[1]);
            out += "\n";
        }
        for (const char* v : {"abc", "1x", ""}) run("menu set " + name + " " + v);
    }
    run("menu set NoSuchRow 1");
    out += "\n";
    d.Gone();
    for (size_t i = 0; i < n; ++i) {
        run("menu set " + std::string(rows[i].name) + " 1");
        out += "\n";
    }
    return out;
}
// What the frame-generation readouts show for the game's setting (g), upscaler (u) and state (s).
template <class D>
std::string FgReadouts(D& d) {
    std::string out;
    for (int g = -1; g < 3; ++g)
        for (int s = 0; s < 6; ++s) {
            fgstate::g_status.setting = g;
            fgstate::g_status.upscaler = 1 - g;
            fgstate::g_status.state = s;
            fgstate::g_status.active = s == 1;
            fgstate::g_status.realFps = 60;
            fgstate::g_status.presentFps = 120;
            d.Refresh();
            for (int id : {kFgState, kFg, kUpscaler}) {
                char v[64], line[120];
                uint32_t c = 0;
                Value(id, v, sizeof v, c);
                snprintf(line, sizeof line, "%s%s %06X", id == kFgState ? "" : " | ", v, (unsigned)(c & 0xFFFFFF));
                out += line;
            }
            out += "\n";
        }
    return out;
}
// Presses and the reset of the same rows: value, color and what a save leaves in the ini.
template <class D>
std::string RowsPage(D& d, const std::wstring& ini, const RemoteRow* rows, size_t n) {
    std::string out;
    for (size_t i = 0; i < n; ++i) {
        const int id = rows[i].id;
        auto show = [&](const char* what) {
            char v[64], line[160];
            uint32_t c = 0;
            Value(id, v, sizeof v, c);
            d.Save();
            snprintf(line, sizeof line, "%s %s: %s %06X", rows[i].name, what, v, (unsigned)(c & 0xFFFFFF));
            out += line;
            for (const auto& k : rows[i].ini)
                if (k[0]) out += std::string(" | ") + k[1] + " = " + RemoteIni(ini, k[0], k[1]);
            out += "\n";
        };
        show("start");
        char last = 0;
        for (const char* p : {"A", "A", "Right", "Right", "Left", "Left", "Left"}) {
            if (Brief(rows[i]) && p[0] == last) continue;  // one of each
            last = p[0];
            menu::Change(id, *p == 'A' ? 0 : *p == 'R' ? 1 : -1);
            show(p);
        }
        ResetConfigDefault(DefaultCatalogIndex(id));
        show("reset");
        menu::Change(id, 0);
        show("A");
    }
    return out;
}

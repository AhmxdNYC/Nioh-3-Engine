// rl_moves_test.cpp - the moves on the screen in a fight: what stands there for each weapon, stance and style (rl_moves_calc.h), and the picture (rl_moves_draw.h).
// With a folder name it writes the pictures there: 32 bit .bmp, premultiplied, the empty places transparent.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "../rl_moves_draw.h"
#include "../rl_learn_show_calc.h"
#include "../../common/move_names/an_names_gen.h"
using namespace rl;

static int g_bad, g_all;
static void Is(bool ok, const char* what) { ++g_all; if (!ok) { ++g_bad; printf("FAIL %s\n", what); } }
static MvBind Pad(uint16_t key, int shift = -1) { MvBind b; memset(&b, 0, sizeof b); b.have = 1; b.two = shift >= 0; b.key.code = key; if (shift >= 0) b.shift.code = (uint16_t)shift; return b; }
static MvBind Key(uint16_t code, const char* word = "", int shift = -1) { MvBind b = Pad(code, shift); MvKeyOf(&b.key, code, word); return b; }
static MvKeys PadKeys(int style) {  // the game's own controller settings
    MvKeys k; memset(&k, 0, sizeof k); k.style = style;
    k.of[kMvStrong] = Pad(CTB_Y); k.of[kMvQuick] = Pad(CTB_X); k.of[kMvDodge] = Pad(CTB_A); k.of[kMvGuard] = Pad(CTB_LB); k.of[kMvArt1] = Pad(CTB_X, CTB_LB); k.of[kMvArt2] = Pad(CTB_Y, CTB_LB); k.of[kMvStance] = Pad(CTB_RB);
    k.of[kMvItem] = Pad(CTB_UP); k.of[kMvItem + 1] = Pad(CTB_LEFT); k.of[kMvItem + 2] = Pad(CTB_RIGHT); k.of[kMvItem + 3] = Pad(CTB_DOWN);
    k.of[kMvSpirit1] = Pad(CTB_Y, CTB_RT); k.of[kMvSpirit2] = Pad(CTB_X, CTB_RT); k.of[kMvBurst] = Pad(CTB_B, CTB_RT);
    k.of[kMvSheathe] = Pad(CTB_RB, CTB_RT); k.of[kMvHigh] = Pad(CTB_Y, CTB_RB); k.of[kMvMid] = Pad(CTB_X, CTB_RB); k.of[kMvLow] = Pad(CTB_A, CTB_RB);
    k.of[kMvNin] = Pad(CTB_Y, CTB_RB); k.of[kMvNin + 1] = Pad(CTB_X, CTB_RB); k.of[kMvNin + 2] = Pad(CTB_A, CTB_RB);
    return k;
}
static MvKeys KbKeys() {
    MvKeys k = PadKeys(0);
    k.of[kMvStrong] = Key(CT_KEY | 2); k.of[kMvQuick] = Key(CT_KEY | 1); k.of[kMvDodge] = Key(CT_KEY | 0x20); k.of[kMvGuard] = Key(CT_KEY | 0xA0); k.of[kMvArt1] = Key(CT_KEY | 1, "", CT_KEY | 0xA0); k.of[kMvArt2] = Key(CT_KEY | 'E'); k.of[kMvStance] = Key(CT_KEY | 'R');
    k.of[kMvItem] = Key(CT_KEY | '1'); k.of[kMvItem + 1] = Key(CT_KEY | '2'); k.of[kMvItem + 2] = Key(CT_NONE, "F1"); k.of[kMvItem + 3] = Key(CT_KEY | '4');
    k.of[kMvSpirit1] = Key(CT_KEY | 'Z'); k.of[kMvSpirit2] = Key(CT_KEY | 'X');
    return k;
}
static MvNow Now0(int weapon, int stance, const MvKeys& k) { MvNow n; memset(&n, 0, sizeof n); n.weapon = weapon; n.stance = stance; n.style = stance == 8; n.keys = k; for (MvUse& u : n.item) u.uses = -1; for (MvUse& u : n.nin) u.uses = -1; return n; }
static void Art(MvNow& n, const char* name, int command, int page) { MvArt& a = n.art[n.arts++]; snprintf(a.name, sizeof a.name, "%s", name); a.command = (uint16_t)command; a.page = (uint8_t)page; }
static void Use(MvUse& u, const char* name, int uses) { snprintf(u.name, sizeof u.name, "%s", name); u.uses = uses; }
static MvPic Pic(const MvNow& n) { MvPic p; MvCompose(n, &p); return p; }
static std::string Text(const MvPic& p) {  // one line per row, as one would read it
    std::string s = std::string(p.weapon) + "|" + p.stance + "\n";
    for (int i = 0; i < p.n; ++i) {
        const MvLine& l = p.line[i]; char b[24];
        s += l.rule ? "--" : ""; s += l.dim ? "(" : "";
        for (int t = 0; t < l.n; ++t) { const MvTok& k = l.tok[t]; if (k.kind == kMvtWith) s += "+"; else if (k.kind == kMvtThen) s += ">"; else if (k.key.code == CT_NONE) s += std::string("[") + k.key.word + "]"; else { CtButtonName(k.key.code, b, sizeof b); s += b; } }
        s += std::string(" ") + l.name; if (l.note[0]) s += std::string(" ") + l.note;
        s += l.dim ? ")\n" : "\n";
    }
    return s;
}
static void Same(const MvNow& n, const char* want, const char* what) { const std::string s = Text(Pic(n)); Is(s == want, what); if (s != want) printf("--- got\n%s--- want\n%s", s.c_str(), want); }
static MvNow Sword(int stance, const MvKeys& k) {
    MvNow n = Now0(1, stance, k);
    Art(n, "Sword Ki", 3, 1); Art(n, "Windstorm", 5, 1 | 4); Art(n, "Sign of the Cross", 36, 4);
    Use(n.item[0], "Elixir", 5); Use(n.item[1], "Enki Core", 1); n.spirit = 1;
    return n;
}
static MvNow Ninja(const MvKeys& k) {
    MvNow n = Now0(15, 8, k);
    Art(n, "Bedrock Breaker", 6, 8); Art(n, "Slashing Butterfly", 5, 8); Art(n, "Erosion Wave", 40, 8);
    Use(n.nin[0], "Shuriken", 6); Use(n.nin[1], "Caltrops", 0); Use(n.item[0], "Elixir", 3); Use(n.item[1], "Fire Talisman", 3); n.spirit = 1;
    return n;
}
static void Bmp(const char* dir, const std::string& name, const std::vector<uint32_t>& px, int w, int h) {
    FILE* f = nullptr; if (!dir || fopen_s(&f, (std::string(dir) + "/" + name + ".bmp").c_str(), "wb") || !f) return;
    BITMAPFILEHEADER a = {}; BITMAPINFOHEADER b = {}; a.bfType = 0x4D42; a.bfOffBits = sizeof a + sizeof b; a.bfSize = a.bfOffBits + (DWORD)(w * h * 4); b.biSize = sizeof b; b.biWidth = w; b.biHeight = -h; b.biPlanes = 1; b.biBitCount = 32;
    fwrite(&a, sizeof a, 1, f); fwrite(&b, sizeof b, 1, f); fwrite(px.data(), 4, (size_t)w * h, f); fclose(f);
}
static void Look(const char* dir, const char* name, const MvNow& n, int look, int H) {
    const MvPic p = Pic(n); int w = 0, h = 0;
    Is(MvSize(p, look, H, &w, &h), name);
    if (!w || !h) return;
    std::vector<uint32_t> px((size_t)w * h);
    Is(MvDraw(px.data(), w, h, p, look, H), name);
    long ink = 0, edge = 0; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (px[(size_t)y * w + x] >> 24) { ++ink; edge += x == w - 1; }
    Is(ink > 500, name); if (look == kMvLookPlain) Is(!edge, "nothing is cut off at the right");
    Bmp(dir, std::string(name) + "_" + std::to_string(look) + "_" + std::to_string(H), px, w, h);
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : nullptr;
    const MvKeys x = PadKeys(0);
    // ---- the stances: only what works in this one
    Same(Sword(0, x), "Sword|High Stance\n[hold]Y Sword Ki\nX>Y Windstorm\n--Up Elixir 5\nLeft Enki Core 1\nRT+Y[or]X Guardian Spirit\n", "Sword, High Stance");
    Same(Sword(1, x), "Sword|Mid Stance\nUp Elixir 5\nLeft Enki Core 1\nRT+Y[or]X Guardian Spirit\n", "Sword, Mid Stance");
    Same(Sword(2, x), "Sword|Low Stance\nX>Y Windstorm\nX>LB+Y Sign of the Cross\n--Up Elixir 5\nLeft Enki Core 1\nRT+Y[or]X Guardian Spirit\n", "Sword, Low Stance");
    Same(Sword(-1, x), "Sword|\n[hold]Y Sword Ki High Stance\nX>Y Windstorm High or Low Stance\nX>LB+Y Sign of the Cross Low Stance\n--Up Elixir 5\nLeft Enki Core 1\nRT+Y[or]X Guardian Spirit\n", "the stance is not known: every art with its stance, none dimmed");
    // ---- the Ninja style: no stances, ninjutsu; what is used up is dimmed
    Same(Ninja(x), "Ninja Hoko and Shield|\nY>X Bedrock Breaker\nX>Y Slashing Butterfly\nLB+X Erosion Wave\n--RB+Y Shuriken 6\n(RB+X Caltrops 0)\nUp Elixir 3\nLeft Fire Talisman 3\nRT+Y[or]X Guardian Spirit\n", "Ninja");
    { MvNow n = Ninja(x); n.style = 0; n.stance = 0; n.weapon = 0; Same(n, "Spear|High Stance\nUp Elixir 3\nLeft Fire Talisman 3\nRT+Y[or]X Guardian Spirit\n", "Samurai style: no ninjutsu, no Ninja arts"); }
    // ---- every command that is proven, and no other
    { int known = 0; for (int c = 0; c < 256; ++c) { known += MvCommandKnown(c); Keys k; for (auto& o : k.of) snprintf(o, sizeof o, "k"); ArtSpot a; a.button = (uint16_t)c; char t[96]; Is(MvCommandKnown(c) || !ComboText(a, k, t, sizeof t), "all commands the texts of the cards know"); } Is(known == 34, "34 commands");
      for (const FullArt& a : kFull) Is(!a.command || MvCommandKnown(a.command), "a line for the command of every Martial Art there is"); }
    { MvNow n = Now0(1, 0, x); Art(n, "Proven", 40, 1); Art(n, "Nobody knows", 63, 1); Same(n, "Sword|High Stance\nLB+X Proven\n", "an unknown command has no line"); }
    { MvNow n = Now0(1, 0, x); n.keys.of[kMvArt1].have = 0; Art(n, "No button", 40, 1); Art(n, "Half", 35, 1); Art(n, "Good", 49, 1); Same(n, "Sword|High Stance\nLB+Y Good\n", "a button that is not set or not known: no line"); }
    { MvNow n = Now0(1, 0, x); Art(n, "A", 14, 1); Art(n, "B", 24, 1); Art(n, "C", 29, 7); Art(n, "D", 53, 1); Art(n, "E", 60, 1); Same(n, "Sword|High Stance\nLB[+ hold]A A\nA>Y B\n[in air, hold]Y C\n[in air]LB+X D\n[attack]>RB E\n", "holding, in the air, after an attack"); }
    { MvNow n = Now0(1, 0, x); Use(n.item[0], "", 4); Use(n.item[2], "Elixir", -1); n.keys.of[kMvItem + 3].have = 0; Use(n.item[3], "Stone", 1); Same(n, "Sword|High Stance\nRight Elixir\n", "a thing without a name or button has no line; uses that are not known are not shown"); }
    { MvNow n = Now0(1, 0, x); Art(n, "Iai", 17, 1); Art(n, "Ruse", 18, 1); Art(n, "Moon", 46, 1); Art(n, "Parry", 45, 1); Art(n, "Rush", 61, 1); Same(n, "Sword|High Stance\n[hold]RT+RB Iai\n[with Ki Pulse] Ruse\n[Ki Pulse]>RB+Y Moon\n[before a hit]LB[+ forward] Parry\n[attack]>RB[+ forward] Rush\n", "sheathing, a Ki Pulse, a parry"); }
    { MvNow n = Now0(1, 0, x); Art(n, "Sword Ki", 3, 7); n.art[0].next = kKaQuick + 1; Art(n, "Long", 24, 1); n.art[1].next = kKaArt1 + 1; Art(n, "Half", 5, 1); n.art[2].next = kKaStrong + 1; n.keys.of[kMvStrong].two = 1; n.keys.of[kMvStrong].shift = Pad(CTB_LT).key;
      const std::string s = Text(Pic(n)); Is(s.find("[hold]LT+Y>X Sword Ki\n") != std::string::npos, "with its follow-up"); Is(s.find("Long") != std::string::npos && s.find("A>LT+Y Long") != std::string::npos, "one that does not fit whole is left out"); }
    // ---- more than fits
    { MvNow n = Ninja(x); for (int i = 0; i < 20; ++i) { char t[24]; snprintf(t, sizeof t, "More %d", i); Art(n, t, 5, 8); }
      Use(n.item[2], "Barrier Talisman", 2); Use(n.item[3], "Kasha Core", 1); const MvPic p = Pic(n); Is(p.n == kMvLines, "never more than eight lines"); Is(!strcmp(p.line[2].name, "Erosion Wave") && !strcmp(p.line[3].name, "Shuriken"), "three arts stay, then the things"); }
    { MvNow n = Now0(1, 0, x); for (int i = 0; i < 12; ++i) { char t[24]; snprintf(t, sizeof t, "Art %d", i); Art(n, t, 5, i < 6 ? 4 : 1); } const MvPic p = Pic(n); Is(p.n == 6 && !strcmp(p.line[0].name, "Art 6") && !p.line[5].dim, "only this stance"); }
    // ---- what works right now lights up: the art that follows the attack he is doing, and the follow-up of the art he is doing
    { MvNow n = Now0(1, 2, x); Art(n, "After Quick", 5, 4); Art(n, "After Strong", 6, 4); Art(n, "Dodge", 24, 4); Art(n, "Any time", 40, 4); Art(n, "Any attack", 60, 4); for (int i = 0; i < 5; ++i) n.art[i].id = (uint16_t)(i + 1); n.art[3].next = kKaQuick + 1;
      const auto lit = [&](int flow, int doing) { n.flow = (uint8_t)flow; n.doing = (uint16_t)doing; const MvPic p = Pic(n); std::string s; for (int i = 0; i < p.n; ++i) s += p.line[i].lit ? '1' : '0'; return s; };
      Is(lit(0, 0) == "00000" && lit(kMvfQuick | kMvfAttack, 0) == "10001" && lit(kMvfStrong | kMvfAttack, 0) == "01001" && lit(kMvfDodge, 0) == "00100" && lit(kMvfAttack, 4) == "00011" && lit(kMvfAttack, 1) == "00001", "what follows now is lit"); }
    // ---- it changes at once, and only when something changed
    { const MvPic a = Pic(Sword(0, x)), b = Pic(Sword(0, x)), c = Pic(Sword(2, x)); MvNow n = Sword(0, x); n.item[0].uses = 4; const MvPic d = Pic(n); n = Sword(0, x); n.weapon = 0; const MvPic e = Pic(n); n = Sword(0, PadKeys(1)); const MvPic f = Pic(n);
      Is(!memcmp(&a, &b, sizeof a), "the same moment is the same picture"); Is(memcmp(&a, &c, sizeof a) && memcmp(&a, &d, sizeof a) && memcmp(&a, &e, sizeof a) && memcmp(&a, &f, sizeof a), "stance, uses, weapon, controller"); }
    Is(Pic(Now0(-1, -1, x)).n == 0, "nothing known, nothing shown");
    // ---- the buttons
    Is(MvPadCode(0x7A) == CTB_X && MvPadCode(0x64) == CTB_RT && MvPadCode(0x3A) == CTB_DOWN && MvPadCode(0x46) == CT_NONE && MvPadCode(0) == CT_NONE, "a controller's buttons");
    Is(MvMouseCode(0xB5) == (CT_KEY | 1) && MvMouseCode(0x51) == CT_NONE, "the mouse");
    Is(MvVkCode('R') == (CT_KEY | 'R') && MvVkCode(0x26) == CTB_UP && MvVkCode(0x10) == (CT_KEY | 0xA0) && MvVkCode(0x70) == CT_NONE && MvVkCode(0) == CT_NONE, "keys");
    { MvKey k; Is(!MvKeyOf(&k, CT_NONE, "") && !MvKeyOf(&k, CT_NONE, "a word that is too long") && MvKeyOf(&k, CT_NONE, "Num +") && MvKeyOf(&k, CTB_A, ""), "a key without a name is not known"); }
    Is(MvPage(0) == 0 && MvPage(2) == 2 && MvPage(8) == 3 && MvPage(3) == -1 && MvPage(-1) == -1, "stances");
    // ---- the pictures
    for (int H : {720, 1080, 1440, 2160}) for (int look = 0; look < kMvLooks; ++look) {
        Look(dir, "sword_xbox", Sword(0, x), look, H); Look(dir, "ninja_xbox", Ninja(x), look, H); Look(dir, "sword_ps", Sword(2, PadKeys(1)), look, H); Look(dir, "ninja_ps", Ninja(PadKeys(1)), look, H);
        Look(dir, "sword_nintendo", Sword(0, PadKeys(2)), look, H); Look(dir, "sword_keys", Sword(0, KbKeys()), look, H);
    }
    {   // a sword with all its arts: more lines than fit and follow-ups, and still no higher than eight lines nor much wider than before
        MvNow n = Now0(1, 0, x); Art(n, "Sword Ki", 3, 7); n.art[0].next = kKaQuick + 1; Art(n, "Iai Quickdraw", 17, 7); Art(n, "Revolving Parry", 45, 1); for (const char* t : {"Heaven Flash", "Kinetic Strike", "Tempest", "Rainbow Ruse"}) Art(n, t, 40, 1);
        Use(n.item[0], "Elixir", 5); Use(n.item[1], "Enki Core", 1); n.spirit = 1; const MvPic p = Pic(n); int w = 0, h = 0, w0 = 0, h0 = 0; Is(p.n == kMvLines && MvSize(p, 0, 1080, &w, &h) && MvSize(Pic(Ninja(x)), 0, 1080, &w0, &h0) && h == h0 && w * 10 <= w0 * 14, "not bigger");
        for (int look = 0; look < kMvLooks; ++look) Look(dir, "sword_full", n, look, 1080);
    }
    // ---- the move he is learning, big, on top: it stays in the left part of the screen for every art on every controls, and is there without any other line
    for (int kb = 0; kb < 3; ++kb) { MvKeys k = kb == 2 ? KbKeys() : PadKeys(kb); if (kb == 2) { k.of[kMvStrong] = Key(CT_NONE, "Middle Click"); k.of[kMvArt1] = Key(CT_NONE, "Page Down", CT_KEY | 0xA0); }
        for (int i = 0; i < kFullArts; ++i) { const FullArt& a = kFull[i]; if (!a.command || a.root) continue;
            MvNow n = Now0(1, a.pages == 8 ? 8 : a.pages & 2 ? 0 : 1, k); const AoSkillName* s = nullptr; for (const AoSkillName& t : k_ao_skills) if (t.id == a.id) s = &t; Art(n, s->name, a.command, a.pages); n.art[0].id = a.id; if (a.pages == 8) n.weapon = 15;
            LearnQ q; LearnAdd(q, a.id, true); MvPic p = Pic(n); LearnLine(q, n, LearnStep(q, n, 0), &p); Is(p.big.n && !strcmp(p.big.name, s->name), "the big line");
            for (int H : {720, 1080}) { int w = 0, h = 0; Is(MvSize(p, 0, H, &w, &h) && w <= H * 16 / 9 * 40 / 100 && h < H / 4, s->name); if (w > H * 16 / 9 * 40 / 100) printf("  %d wide of %d: %s, controls %d\n", w, H * 16 / 9, s->name, kb); } } }
    { MvNow n = Sword(0, x); n.flow = kMvfQuick | kMvfAttack; n.art[2].id = 0x5CCF; MvPic p = Pic(n); LearnQ q; LearnAdd(q, 0x5CCF, true); LearnLine(q, n, LearnStep(q, n, 0), &p); Is(p.bigWait && !strcmp(p.big.name, "Sign of the Cross") && strstr(p.bigNote, "In Low Stance."), "says the stance it needs");
      for (int look = 0; look < kMvLooks; ++look) for (int H : {720, 1080, 2160}) { int w = 0, h = 0; Is(MvSize(p, look, H, &w, &h), "size"); std::vector<uint32_t> px((size_t)w * h + 64, 0xCDCDCDCDu); Is(MvDraw(px.data(), w, h, p, look, H), "drawn"); bool out = false; for (int i = 0; i < 64; ++i) out = out || px[(size_t)w * h + i] != 0xCDCDCDCDu; Is(!out, "nothing beyond the picture"); if (H == 1080) { px.resize((size_t)w * h); Bmp(dir, "learn_" + std::to_string(look), px, w, h); } }
      MvPic e; memset(&e, 0, sizeof e); e.big = p.big; e.style = p.style; memcpy(e.bigNote, p.bigNote, sizeof e.bigNote); int w = 0, h = 0; Is(MvSize(e, 0, 1080, &w, &h), "alone"); std::vector<uint32_t> px((size_t)w * h); Is(MvDraw(px.data(), w, h, e, 0, 1080), "alone"); }
    { int w, h; const MvPic p = Pic(Now0(1, 0, x)); Is(!MvSize(p, 0, 1080, &w, &h), "no moves, no picture"); }
    printf("rl_moves_test: %d of %d ok\n", g_all - g_bad, g_all);
    return g_bad != 0;
}

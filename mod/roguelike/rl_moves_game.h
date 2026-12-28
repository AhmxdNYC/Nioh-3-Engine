// rl_moves_game.h - Roguelike: reads for the moves on the screen (rl_moves_calc.h) what the character has on now: the Martial Arts of the weapon in hand and the
// buttons they lie on, the d-pad's quick slots and their uses, the ninjutsu, the Guardian Spirit, and the player's own buttons for all of it. Reads only, with the
// places the kit has found (rl_kit_calc.h, rl_kit_keys.h) and one of its own; a part that is not found has no lines. Included after rl_kit_game.h. Game thread.
#pragma once
#include "rl_moves_calc.h"
#include "rl_rewards_calc.h"
#include "../common/move_names/an_name_calc.h"

namespace rl {
namespace kit {

// The game's function that says which of a style's four sets of quick slots is on (a setting makes both styles share one). tests/rl_moves_patterns_test.py
static const char kMvSet[] = "48 8B 05 ?? ?? ?? ?? 48 8B 09 48 85 C0 74 ?? 80 78 5C 00 75 ?? 8B 81 ?? ?? ?? ?? C3 48 63 C2 8B 84 81 ?? ?? ?? ?? C3";
typedef int (*MvSetFn)(uint64_t items, int style);
static MvSetFn g_mvSet;                 // nullptr = not found: then no d-pad lines
static volatile LONG g_mvState;         // 0 not looked yet, 1 looked, 2 a read went wrong: no moves any more in this session

inline void KitMovesFind() {  // any thread, once
    const uint8_t* at = nullptr; int n = 0;
    __try {
        Image im; im.at = (const uint8_t*)GetModuleHandleW(nullptr); im.q = (uint64_t)im.at;
        uint32_t pe; std::memcpy(&pe, im.at + 0x3C, 4); std::memcpy(&im.size, im.at + pe + 80, 4);
        Span sp[32]; const int ns = Spans(im, sp, 32);
        for (int s = 0; s < ns; ++s) {
            if (!sp[s].code) continue;
            const uint8_t *a = im.at + sp[s].lo, *e = im.at + sp[s].hi;
            for (; a + 48 < e && (a = (const uint8_t*)std::memchr(a, 0x48, (size_t)(e - a - 48))) != nullptr; ++a)
                if (a[1] == 0x8B && a[2] == 0x05 && a[7] == 0x48 && a[8] == 0x8B && a[9] == 0x09 && N3PsMatch(a, e, kMvSet)) { at = a; ++n; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    if (n == 1) g_mvSet = (MvSetFn)at;
    InterlockedCompareExchange(&g_mvState, 1, 0);
    Say("RUN KIT moves on the screen: the player's buttons %s, the d-pad's set %s", g_keysOk ? "found" : "not found, no moves are shown", n == 1 ? "found" : "not found, no d-pad lines");
}

// ---- the buttons ----
inline bool MvKeyRead(int show, uint32_t code, MvKey* k) {
    char word[24]; uint16_t c = CT_NONE;
    KeyName(g_keys, show, code, KeyChar, word);
    if (show != kKsKeyboard) c = MvPadCode(code);
    else if ((c = MvMouseCode(code)) == CT_NONE)
        for (int i = 0; i < g_keys.nScan; ++i) {
            if (g_keys.scans[2 * i] != code) continue;
            const uint32_t s = g_keys.scans[2 * i + 1];
            if (s < 0x47 || s > 0x53) c = MvVkCode((int)MapVirtualKeyW(s >= 0x80 ? 0xE000u | (s & 0x7F) : s, MAPVK_VSC_TO_VK_EX));  // the number pad's keys by their word: Windows takes them for arrows
            break;
        }
    return MvKeyOf(k, c, word);
}
inline bool MvKeysRead(int padShow, MvKeys* k) {
    const uint64_t set = Q((uint64_t)g_keys.settings);
    int show = set ? ((int (*)())g_keys.show)() : 0;
    if (show != kKsKeyboard && padShow) show = padShow;
    if (show < kKsPlayStation || show > kKsNintendo) return false;
    k->style = show == kKsPlayStation ? 1 : show == kKsNintendo ? 2 : 0;
    for (int i = 0; i < kMvActs; ++i) {
        const volatile uint32_t* p = (const volatile uint32_t*)(set + (show == kKsKeyboard ? g_keys.kb : g_keys.pad) + (uint64_t)kMvKeyId[i] * kKeyStep);
        const uint32_t shift = p[0], key = p[1]; MvBind& b = k->of[i];
        b.two = shift != kNoKey;
        b.have = key != kNoKey && MvKeyRead(show, key, &b.key) && (!b.two || MvKeyRead(show, shift, &b.shift));
        if (!b.have) std::memset(&b, 0, sizeof b);
    }
    return true;
}

// ---- what lies on them ----
inline void MvCopy(char* to, size_t n, const char* s) { snprintf(to, n, "%s", s); }
inline int MvOrder(uint16_t skill) { const FullArt* a = FullArtOf(ArtRoot(skill)); return a ? (int)(a - kFull) : kFullArts; }
inline uint8_t MvNext(const Now& n, uint16_t skill) {  // the follow-up's button, when the character has learned it
    const uint16_t root = ArtRoot(skill); const FullArt* a = FullArtOf(root);
    if (!a || !a->next) return 0;
    for (const FullArt& f : kFull) if (f.root == root && f.id != skill && !f.command && Has(n, f.id)) return a->next;
    return 0;
}
inline void MvArtsRead(const Now& n, MvNow* o) {
    const uint64_t row = o->weapon >= 0 && o->weapon < kWeapons ? ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), ArtAt(o->weapon, 0).skill) : 0;
    const int w = row ? At<int8_t>(row + g_at.rowWeapon) : -1;  // the game's number for this weapon stands in the row of any of its arts
    if (w < 0 || w >= kButtonWeapons) return;
    const uint64_t common = o->style ? 0 : ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), kFull[kFullAt[kFullSamurai]].id);
    int all = common ? At<int8_t>(common + g_at.rowWeapon) : -1; if (all >= kButtonWeapons) all = -1;
    static uint16_t told[16]; static int tolds; uint16_t skill[kMvArts];
    for (int page = o->style ? 3 : 0; page < (o->style ? 4 : 3); ++page)
        for (int c = 1; c < 64 * (all >= 0 && all != w ? 2 : 1); ++c) {  // the second half: what every Samurai weapon has (Frost Moon) lies under a number of its own
            if (c == 64) continue;
            const uint16_t s = ((uint16_t(*)(uint64_t, uint32_t, uint32_t, uint16_t))g_at.buttonGet)(n.sys, (uint32_t)(c < 64 ? w : all), (uint32_t)page, (uint16_t)(c & 63));
            const AoSkillName* a = s ? AoSkill(s) : nullptr;
            if (!a || (a->kind != AO_K_MA && a->kind != AO_K_TA) || !Has(n, s)) continue;
            if (!MvCommandKnown(c & 63)) {  // left out, and said once
                bool old = tolds >= 16; for (int i = 0; i < tolds; ++i) old = old || told[i] == s;
                if (!old) { told[tolds++] = s; Say("RUN KIT moves on the screen: %s lies on command %d, whose buttons are not known: not shown", a->name, c & 63); }
                continue;
            }
            int i = 0; while (i < o->arts && (skill[i] != s || o->art[i].command != (c & 63))) ++i;
            if (i == kMvArts) continue;
            if (i == o->arts) { skill[i] = s; ++o->arts; o->art[i].command = (uint16_t)(c & 63); o->art[i].id = ArtRoot(s); o->art[i].next = MvNext(n, s); MvCopy(o->art[i].name, sizeof o->art[i].name, a->name); }
            o->art[i].page |= (uint8_t)(1 << page);
        }
    for (int i = 1; i < o->arts; ++i) for (int k = i; k && MvOrder(skill[k]) < MvOrder(skill[k - 1]); --k) {  // the best first, for only a few fit
        const uint16_t s = skill[k]; skill[k] = skill[k - 1]; skill[k - 1] = s; const MvArt a = o->art[k]; o->art[k] = o->art[k - 1]; o->art[k - 1] = a;
    }
}
inline const char* MvItemName(int kind, uint16_t id) { for (int d = 0; d < kOtherDefs; ++d) if (OtherAt(d).kind == kind && OtherAt(d).gameId == id) return OtherAt(d).name; return ""; }
inline void MvItemsRead(const Now& n, MvNow* o) {
    if (!(KitCan() & kCanQuick) || !g_mvSet) return;
    const int set = g_mvSet((uint64_t)g_at.items, o->style);
    if (set < 0 || set > 3) return;
    for (int i = 0; i < kMvItems; ++i) {
        const uint16_t id = QuickAt(n, o->style, set * 4 + i); MvUse& u = o->item[i];
        if (!id) continue;
        const uint64_t line = KitCan() & kCanTalismans ? MagicLine(n, id) : 0;
        if (id == g_at.it.elixir) { MvCopy(u.name, sizeof u.name, "Elixir"); u.uses = CountItem(n, id); continue; }
        MvCopy(u.name, sizeof u.name, MvItemName(kItTalisman, id));
        for (int c = 0; !u.name[0] && (KitCan() & kCanCores) && c < kCoreSlots; ++c) {
            const uint16_t seal = (uint16_t)CoreAt(n, c);
            if (!seal || CoreThrows(seal, c) != id) continue;
            const char* s = MvItemName(kItCore, seal); MvCopy(u.name, sizeof u.name, s[0] ? s : "Soul Core");
        }
        if (line) u.uses = CountOf(line);
    }
}
inline void MvNinRead(const Now& n, MvNow* o) {
    if (o->style != 1 || !(KitCan() & kCanNinjutsu)) return;
    uint16_t s[kNinSlots]; NinRead(n, s);
    for (int i = 0; i < NinN() && i < kMvNins; ++i) {
        const AoSkillName* a = s[i] ? AoSkill(s[i]) : nullptr;
        if (!a) continue;
        MvCopy(o->nin[i].name, sizeof o->nin[i].name, a->name);
        const Kept* k = nullptr; for (int j = 0; j < g_keep.n; ++j) if (g_keep.k[j].kind == kItTool && g_keep.k[j].skill == s[i]) k = &g_keep.k[j];
        if (!k || OwnRun() || k->uses < 1) continue;  // how many uses one of his own has is not known
        int slot = -1; const float full = FullOf(n, *k, s, &slot);
        if (full <= 1.f) o->nin[i].uses = (int)(full * (float)k->uses + .001f);
    }
}
// weapon: as rl::Weapon, -1 = not known; padShow: as KitCombos. The caller has cleared *o
inline bool KitMoves(MvNow* o, int weapon, int style, int stance, int padShow) {
    if (g_mvState != 1 || !g_keysOk || !(KitCan() & kCanSkills)) return false;
    __try {
        Now n;
        if (!Look(&n) || !Me() || !MvKeysRead(padShow, &o->keys)) return false;
        o->weapon = weapon; o->style = style; o->stance = stance;
        for (MvUse& u : o->item) u.uses = -1;
        for (MvUse& u : o->nin) u.uses = -1;
        MvArtsRead(n, o); MvItemsRead(n, o); MvNinRead(n, o);
        o->spirit = (KitCan() & kCanStats) && At<uint32_t>(n.st + g_at.spirit + (uint64_t)style * 4) != 0;
        o->burst = (KitCan() & kCanSkillActive) && Has(n, 0x956C) && SkillOn(n, 0x956C);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_mvState, 2); Say("RUN KIT moves on the screen: a read went wrong, they stay off"); return false; }  // only they, not the kit
}

}  // namespace kit
}  // namespace rl

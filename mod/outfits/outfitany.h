// outfitany.h - "Show on any armor" (docs/engineer/outfit-any-armor.md): while the switch is on, the outfits that are on show on the player
// whatever armor is equipped. Rules: outfitany_calc.h.
//   game thread  OnFill runs in place of the game's call that dresses the player: the game's own fill, then our words over the copy it made.
//                The save is never written. Every look rebuild comes through here: loading, changing gear or style, dying.
//                The title screen, the character editor and photo mode use a local player too. OnViewerFill is the same for the one figure
//                that is not: the character viewer's.
//   worker       reads the switch, matches the outfits with the game's tables, publishes the table for OnFill, asks for one rebuild when the
//                player's words are not what the table says. Installs the two patches when the switch is first on.
//   page         the switch and, while it is on, the On / Off of every outfit row (under the page lock, like the worker).
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "../shared/callswap.h"
#include "of_game.h"
#include "outfitany_calc.h"
#include "outfits.h"

namespace outfitany {

inline constexpr const char *kSection = "Outfits", *kKey = "AnyArmor";
inline volatile LONG g_on = 0;                 // the switch
inline volatile LONG g_installed = 0;          // 0 not tried, 1 the call is ours, -1 not on this game version
inline bool (*g_modOn)() = nullptr;            // [Mods] Outfits
inline char g_ini[MAX_PATH] = "";              // "" = the switch is not saved (tests)
inline void (*g_fill)(void*, int) = nullptr;   // the game's fill
inline Site g_site;
inline volatile LONG g_ownWords = -1, g_viewerWords = -1;  // words of ours in the last look filled at each place, for the log. -1 = none yet

inline SRWLOCK g_tableLock = SRWLOCK_INIT;     // g_table. The game thread takes nothing else under it
inline Table g_table;

// page lock from here on
inline std::vector<ItemLook> g_items;
inline Fit g_fits[outfits::kMaxOutfits];
inline bool g_fitKnown = false;
inline uint64_t g_fitGen = 0;                  // outfits::g_listGen of g_fits
inline int g_sex = -1;                         // the player's, as last seen; -1 = no player yet
inline bool g_wasOn = false, g_started = false;  // started: the switch was looked at once, a later change is the player's
inline bool g_due = false;                     // the table changed and the player does not show it yet
inline uint64_t g_asked = 0;                   // the state the last rebuild was asked for: never twice for the same one
inline uint64_t g_iniStamp = ~0ull;

inline bool On() { return g_on != 0 && g_installed >= 0; }
inline bool Live() { return g_on && (!g_modOn || g_modOn()) && !ofgame::OnlineNow(); }

// ---- game thread --------------------------------------------------------------------------------------------------------------
// block = comp + g_site.block. Its owner is [comp]; anything that does not fit together is left as the game made it.
inline int ApplyBlock(const Table& t, uint8_t* block, bool dry) {
    __try {
        const uint8_t* chr = *reinterpret_cast<uint8_t* const*>(block - g_site.block);
        if (!chr || *reinterpret_cast<const uint8_t* const*>(chr + ofaddr::g.wear.look.comp) != block - g_site.block) return -1;
        const int sex = *reinterpret_cast<const int32_t*>(chr + g_site.sex) ? kFemale : kMale;
        return Apply(t, sex, block + g_site.words, dry);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
inline void Dress(void* block, int style, volatile LONG& words) {
    g_fill(block, style);
    int n = 0;
    if (Live()) {
        AcquireSRWLockShared(&g_tableLock);
        n = ApplyBlock(g_table, static_cast<uint8_t*>(block), false);
        ReleaseSRWLockShared(&g_tableLock);
    }
    InterlockedExchange(&words, n > 0 ? n : 0);
}
inline void OnFill(void* block, int style) { Dress(block, style, g_ownWords); }
inline void OnViewerFill(void* block, int style) { Dress(block, style, g_viewerWords); }

// ---- worker: the place in the game's code ----------------------------------------------------------------------------------------------
inline bool DecodeHits(uint8_t* const (&h)[4]) {
    __try {
        return Decode(h[0], h[1], h[2], h[3], ofaddr::g.wear.look.comp, ofaddr::g.wear.state, g_site) &&
               g_site.fill > ofaddr::g.imgLo && g_site.fill < ofaddr::g.imgHi;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline const char* Swap(uintptr_t at, void (*fn)(void*, int)) {  // the call at `at` goes to fn. "" = done, else why not
    uint8_t ours[5];
    uint8_t* call = reinterpret_cast<uint8_t*>(at);
    if (!callswap::Bytes(ofaddr::g.imgLo, ofaddr::g.imgHi, call, reinterpret_cast<void*>(fn), ours)) return "no memory near the game's code";
    return codepatch::FrozenWriteBytes(call, ours, sizeof ours) ? "" : "the game's code could not be written";
}
inline uintptr_t ViewerCall() {
    uint8_t* h = nullptr;
    if (ofscan::Count(ofaddr::g.base, kViewerSig, &h) != 1) return 0;
    __try {
        return DecodeViewer(h, ofaddr::g.wear.look.comp, g_site);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
inline void Install(void (*log)(const char*, ...)) {
    if (g_installed) return;
    static const char* const kSigs[4] = {kFillSig, kCopySig, kWordsSig, kSexSig};
    uint8_t* h[4] = {};
    int n[4];
    bool ok = ofaddr::g.wear.ok;
    for (int i = 0; i < 4; ++i) ok &= (n[i] = ofscan::Count(ofaddr::g.base, kSigs[i], &h[i])) == 1;
    const char* why = "";
    if (!ok || !DecodeHits(h)) {
        why = "not found on this game version";
    } else {
        g_fill = reinterpret_cast<void (*)(void*, int)>(g_site.fill);
        why = Swap(g_site.call, &OnFill);
    }
    InterlockedExchange(&g_installed, why[0] ? -1 : 1);
    if (why[0]) log("OUTFITS: show on any armor is not available: %s (sites %d %d %d %d - need 1 each)", why, n[0], n[1], n[2], n[3]);
    else log("OUTFITS: show on any armor ready (look fill call +%llX, words +%X, sex +%X)", (unsigned long long)(g_site.call - ofaddr::g.base),
             g_site.block + g_site.words, g_site.sex);
    if (why[0]) return;
    const uintptr_t viewer = ViewerCall();
    why = viewer ? Swap(viewer, &OnViewerFill) : "not found on this game version";
    if (why[0]) log("OUTFITS: the character viewer shows the equipped armor: %s", why);
    else log("OUTFITS: the character viewer is dressed too (call +%llX)", (unsigned long long)(viewer - ofaddr::g.base));
}
inline void Seen(void (*log)(const char*, ...)) {  // the first look at each place: the title's figure is the first of a game start
    static bool own = false, viewer = false;
    if (!own && g_ownWords >= 0) own = true, log("OUTFITS: first look of the player since the start: %ld words are ours", g_ownWords);
    if (!viewer && g_viewerWords >= 0) viewer = true, log("OUTFITS: first look in the character viewer: %ld words are ours", g_viewerWords);
}

// The local player's block, null = no player. sex = -1 then.
inline uint8_t* PlayerBlock(int& sex) {
    sex = -1;
    __try {
        const uint8_t* chr = reinterpret_cast<uint8_t* (*)(int)>(ofaddr::g.wear.look.getPlayer)(0);
        uint8_t* comp = chr ? *reinterpret_cast<uint8_t* const*>(chr + ofaddr::g.wear.look.comp) : nullptr;
        if (!comp || *reinterpret_cast<const uint8_t* const*>(comp) != chr) return nullptr;
        sex = *reinterpret_cast<const int32_t*>(chr + g_site.sex) ? kFemale : kMale;
        return comp + g_site.block;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        sex = -1;
        return nullptr;
    }
}
inline uint64_t Hash(uint64_t h, const void* p, size_t n) {
    __try {
        for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return h;
}

// ---- which outfit shows (page lock) --------------------------------------------------------------------------------------------------
inline bool SafeFits(const outfits::Tables& t) {
    __try {
        if (g_items.empty()) ListItems(t, g_items);
        for (int i = 0; i < outfits::g_count; ++i)
            for (int s : {kMale, kFemale})
                for (int g = 0; g < 5; ++g) g_fits[i].id[s][g] = ItemFor(t, g_items, outfits::g_list[i], g, s, &outfits::g_unsafe);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline void Lacks() {  // the pieces this character can't show, for the page's On / Off (outfits::SetOn)
    for (int i = 0; i < outfits::g_count; ++i) {
        const unsigned can = g_sex < 0 ? g_fits[i].Mask(kMale) | g_fits[i].Mask(kFemale) : g_fits[i].Mask(g_sex);
        outfits::g_lack[i] = outfits::PieceMask(outfits::g_list[i]) & ~can;
        outfits::g_lackKnown[i] = true;
    }
}
inline bool Match() {  // false = the game's tables can't be read yet
    if (g_fitKnown && g_fitGen == outfits::g_listGen) return true;
    outfits::Tables t;
    if (!outfits::ReadTables(t) || !SafeFits(t)) return false;
    g_fitKnown = true;
    g_fitGen = outfits::g_listGen;
    Lacks();
    return true;
}
// The menu's view: the slots of the character we last saw; before that, whatever has something to show.
inline int Shows(int g) {
    if (!g_fitKnown || g_fitGen != outfits::g_listGen) return -1;
    int i = -1;
    for (int s : {kMale, kFemale})
        if (i < 0 && (g_sex < 0 || g_sex == s)) i = PickFor(outfits::g_saved, outfits::g_list, g_fits, outfits::g_count, g, s);
    return i;
}
inline bool PlanAny(outfits::Plan& p) {  // outfits::g_planAny, under outfits::g_lock
    if (!On()) return false;
    p = outfits::Plan{};
    for (int g = 0; g < 5; ++g)
        if (const int i = Shows(g); i >= 0) snprintf(p.piece[g], sizeof p.piece[g], "%s", outfits::g_list[i].slug);
    return true;
}
inline Table Make() {
    using namespace outfits;
    Table t;
    t.on = true;
    AcquireSRWLockShared(&g_lock);
    for (int g = 0; g < 5; ++g) {
        if (!CallSlotIndex(kArmorKeys[g], t.idx[g]) || t.idx[g] < kArmorLo || t.idx[g] > kArmorHi) { t.idx[g] = -1; continue; }
        for (int s : {kMale, kFemale})
            if (const int i = PickFor(g_saved, g_list, g_fits, g_count, g, s); i >= 0) t.id[s][g] = g_fits[i].id[s][g];
        for (int set = 0; set < kSets; ++set) {
            t.ours[set][g] = g_saved.touched[set][t.idx[g]];
            t.wrote[set][g] = g_saved.wrote[set][t.idx[g]];
            t.orig[set][g] = g_saved.orig[set][t.idx[g]];
        }
    }
    ReleaseSRWLockShared(&g_lock);
    return t;
}
inline bool Publish(const Table& t) {  // true = it changed
    AcquireSRWLockExclusive(&g_tableLock);
    const bool same = g_table == t;
    g_table = t;
    ReleaseSRWLockExclusive(&g_tableLock);
    return !same;
}
inline void Ask() {
    outfits::Step st;
    st.kind = outfits::kStepShow;
    st.slot = outfits::kShowSlot;
    outfits::Enqueue(&st, 1);
}

// Game thread (outfits::GameTick, kStepShow): what the look rebuild that comes now shows, for the status line and the log.
inline void Status(char* out, size_t cap) {
    if (!On()) {
        snprintf(out, cap, "Show on any armor: off");
        return;
    }
    char slots[64] = "";
    size_t n = 0;
    AcquireSRWLockShared(&g_tableLock);
    const int s = g_sex < 0 ? kFemale : g_sex;
    for (int g = 0; g < 5; ++g)
        if (g_table.id[s][g] && n + 10 < sizeof slots) n += (size_t)snprintf(slots + n, sizeof slots - n, "%s%s", n ? ", " : "", outfits::SectionName(1 + g));
    ReleaseSRWLockShared(&g_tableLock);
    snprintf(out, cap, slots[0] ? "Shown on any armor: %s" : "No outfit shows: your own armor", slots);
}

// ---- the switch -------------------------------------------------------------------------------------------------------------------------
inline void ReadIni() {
    if (!g_ini[0]) return;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExA(g_ini, GetFileExInfoStandard, &d)) d = WIN32_FILE_ATTRIBUTE_DATA{};
    uint64_t h = 14695981039346656037ull;
    for (DWORD v : {d.ftLastWriteTime.dwLowDateTime, d.ftLastWriteTime.dwHighDateTime, d.nFileSizeLow}) h = (h ^ v) * 1099511628211ull;
    if (h == g_iniStamp) return;
    g_iniStamp = h;
    InterlockedExchange(&g_on, GetPrivateProfileIntA(kSection, kKey, 0, g_ini) == 1);
}
// Page side.
inline void Switch(bool on) {
    if (On() == on) return;
    if (on && g_installed < 0) {
        snprintf(outfits::g_status, sizeof outfits::g_status, "Show on any armor is not available on this game version");
        return;
    }
    if (g_ini[0] && !WritePrivateProfileStringA(kSection, kKey, on ? "1" : "0", g_ini)) {
        snprintf(outfits::g_status, sizeof outfits::g_status, "Could not save the setting (nothing changed)");
        return;
    }
    InterlockedExchange(&g_on, on);
    snprintf(outfits::g_status, sizeof outfits::g_status, "Show on any armor: %s", on ? "on" : "off");
}
// Page side, while the switch is on: outfit i on / off in slot g, 5 = every slot it has. Only our record changes, never the save.
inline void Press(int i, int g, bool on) {
    using namespace outfits;
    const Outfit& o = g_list[i];
    if (!g_fitKnown || g_fitGen != g_listGen) {
        snprintf(g_status, sizeof g_status, g_installed < 0 ? "Show on any armor is not available on this game version" : "Still getting ready: try again in a moment. Nothing changed.");
        return;
    }
    const unsigned ask = g < 5 ? 1u << g : 31u, has = PieceMask(o) & ask;
    const Plan p = PlanNow();
    const unsigned to = on ? has & ~g_lack[i] : p.Mask(o.slug) & ask;
    if (!to) {
        const bool other = g_sex >= 0 && (g_fits[i].Mask(1 - g_sex) & ask);
        snprintf(g_status, sizeof g_status, "Can't show %s: %s. Nothing changed.", o.name,
                 !o.checked ? "start Nioh 3 Mod Forge once (it checks the outfit's files first)" :
                 other ? (g_sex == kMale ? "it is made for female characters" : "it is made for male characters") : "no piece passed the safety checks");
        return;
    }
    char off[160] = "";
    const int cnt = on ? Others(i, to, p, off, sizeof off) : 0;
    AcquireSRWLockExclusive(&g_lock);
    for (int k = 0; k < 5; ++k)
        if (to >> k & 1) snprintf(g_saved.any[k], sizeof g_saved.any[k], "%s", on ? o.slug : kAnyNone);
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_saveDirty, 1);
    char left[64] = "";
    size_t n = 0;
    for (int k = 0; k < 5 && on; ++k)
        if ((has & ~to) >> k & 1) n += (size_t)snprintf(left + n, sizeof left - n, "%s%s", n ? ", " : "", SectionName(1 + k));
    snprintf(g_status, sizeof g_status, "%s%s%s: %s%s%s%s%s", o.name, g < 5 ? " " : "", g < 5 ? SectionName(1 + g) : "", on ? "on" : "off",
             left[0] ? ". Not for your character: " : "", left, cnt ? ". Turned off: " : "", off);
}
inline void PressAllOff() {
    AcquireSRWLockExclusive(&outfits::g_lock);
    for (auto& a : outfits::g_saved.any) snprintf(a, sizeof a, "%s", outfits::kAnyNone);
    ReleaseSRWLockExclusive(&outfits::g_lock);
    InterlockedExchange(&outfits::g_saveDirty, 1);
    snprintf(outfits::g_status, sizeof outfits::g_status, "Every outfit is off");
}

// ---- worker, twice a second (page lock). found = the game's code was looked up with success (of_run.h) -----------------------------------
inline void Tick(bool found, void (*log)(const char*, ...)) {
    using namespace outfits;
    ReadIni();
    if (!found) return;
    int sex;
    if (!On()) {
        g_started = true;
        if (!g_wasOn) return;
        g_wasOn = false;
        for (bool& k : g_lackKnown) k = false;
        Publish(Table{});
        if (PlayerBlock(sex)) Ask();  // back to what the game shows by itself
        log("OUTFITS: show on any armor off");
        return;
    }
    if (!g_wasOn) {
        const bool pressed = g_started;
        g_wasOn = true;
        g_asked = 0;
        AcquireSRWLockExclusive(&g_lock);
        bool all = pressed;
        for (const auto& a : g_saved.any) all &= !strcmp(a, kAnyNone);
        for (auto& a : g_saved.any)
            if (all) a[0] = 0;  // every outfit off and then the switch on: the player wants to see something
        ReleaseSRWLockExclusive(&g_lock);
        if (all) InterlockedExchange(&g_saveDirty, 1);
        log("OUTFITS: show on any armor on");
    }
    g_started = true;
    Install(log);
    if (g_installed < 0) g_wasOn = false;  // the tab goes on as with the switch off
    if (g_installed == 1) Seen(log);
    if (g_installed != 1 || !Match()) return;
    uint8_t* block = PlayerBlock(sex);
    if (block && sex != g_sex) {
        g_sex = sex;
        Lacks();
    }
    const Table t = Make();
    const bool changed = Publish(t);
    if (changed) {
        char ids[160] = "";
        size_t n = 0;
        for (int g = 0; g < 5; ++g) n += (size_t)snprintf(ids + n, sizeof ids - n, " %s=%04x/%04x", SlotName(kArmorKeys[g]), t.id[kMale][g], t.id[kFemale][g]);
        log("OUTFITS: show on any armor:%s (male/female items)", ids);
    }
    g_due = block && (g_due || changed);  // no player yet: his first look is made with this table
    if (!block || ofgame::OnlineNow()) return;
    // The words against the table. A slot that was ours and is not any more looks right here, so a new table always asks.
    uint64_t now = Hash(Hash(14695981039346656037ull, &block, sizeof block), block + g_site.words, kSets * kSetStride);
    now = Hash(Hash(now, t.id, sizeof t.id), t.orig, sizeof t.orig);
    if (!g_due && (ApplyBlock(t, block, true) <= 0 || now == g_asked)) return;
    g_due = false;
    g_asked = now;
    Ask();
}
inline void Init(void* self) {  // the settings file beside the DLL
    HMODULE m = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(self), &m)) {
        const DWORD n = GetModuleFileNameA(m, g_ini, MAX_PATH);
        char* s = n && n < MAX_PATH ? strrchr(g_ini, '\\') : nullptr;
        if (s && s + 1 - g_ini + sizeof "Nioh3Outfits.ini" <= MAX_PATH) strcpy_s(s + 1, MAX_PATH - (s + 1 - g_ini), "Nioh3Outfits.ini");
        else g_ini[0] = 0;
    }
    ReadIni();
    outfits::g_planAny = &PlanAny;
    outfits::g_showStatus = &Status;
}

}  // namespace outfitany

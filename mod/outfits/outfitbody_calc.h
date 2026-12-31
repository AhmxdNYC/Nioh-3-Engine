// outfitbody_calc.h - pure logic of the mod menu's Outfits > Body page: per outfit, per body region Auto / Hide / Show,
// applied LIVE to the game's body mask table (the same overrides as Mod Forge's outfit card > Body sub-tab). No game access
// here (outfitbody.h does the reads/writes); tests/outfitbody_test.cpp covers all of it offline.
//
// One source of truth: Mod Forge writes <game>\shrine-outfit-body.tsv (launcher/shrine/BodyPlan.cs) on every mask sync -
// the region names/bits (BodyRegions.cs, so this file has no name table of its own), every outfit that is On in bake order,
// per outfit the rows its overrides go on with what its own rules do there, and each row's shipped + baked mask. The
// overrides themselves stay in shrine-skins\<slug>\skin.json ("bodyHide" / "bodyShow"); the menu edits those numbers, Mod
// Forge bakes them into layer 31 at its next start with the game closed (BodyPlan.Stale).
//
// How the game uses the table (static RE of 3.00.02 / 3.00.01, both identical here; live read of the running game):
//   2FF574 (character body visibility, run from the character update 3292D8): mask = 0; for each equipped piece:
//     key = [model + 1F8h]; row = 300CF8([[G] + 60h], key); mask |= [row + 8]   (G = the game-data table directory, the
//     same global the Outfits tab's kTablesSig finds; [G]+58h = equip-model table, +68h = item table)
//   then body mesh i is shown when bit i of mask is clear. 300CF8 = &data[8 + idx * 20] (data = [object], "00 22 04 20",
//   u32 count, rows of 5 x u32 {key, flags, hideMask, ?, ?}). The rows are in writable heap memory, so writing a row's
//   hideMask and rebuilding the player's look (the Outfits tab's refresh) shows the change live.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "outfitbody_site_calc.h"

namespace outfitbody {

// ---- the plan file ---------------------------------------------------------------------------------------------------
constexpr int kMaxRegions = 40, kMaxSkins = 24, kMaxOps = 768, kMaxRows = 768;
enum Mode { kAuto = 0, kHide = 1, kShow = 2 };

struct Region {
    char id[24] = "", name[48] = "", group[16] = "";
    uint32_t bits = 0;
    bool Advanced() const { return !strcmp(group, "Advanced"); }
};
struct Skin {
    char slug[64] = "", name[80] = "";
    uint32_t bakedHide = 0, bakedShow = 0;  // what layer 31 was baked with (the table in memory at boot)
    uint32_t modHide = 0, modShow = 0;      // what the outfit's own mask does (union of its rules)
    uint32_t hide = 0, show = 0;            // the player's overrides now (skin.json)
    int firstOp = 0, nOps = 0;
};
struct Op {
    int row = 0;
    uint32_t key = 0, h = 0, s = 0;
};
struct Row {
    int row = 0;
    uint32_t key = 0, base = 0, baked = 0;
};
struct Plan {
    int version = 0;
    int nRegions = 0, nSkins = 0, nOps = 0, nRows = 0;
    Region region[kMaxRegions];
    Skin skin[kMaxSkins];
    Op op[kMaxOps];
    Row rows[kMaxRows];
    bool overflow = false;
};

// copy a tab-separated field, ASCII only (the menu font)
inline const char* Field(const char* s, char* out, size_t cap) {
    size_t n = 0;
    while (*s && *s != '\t' && *s != '\n' && *s != '\r') {
        const unsigned char c = (unsigned char)*s++;
        if (c >= 0x80 && (c & 0xC0) == 0x80) continue;  // UTF-8 continuation: dropped (the lead byte became '?')
        if (n + 1 < cap) out[n++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return *s == '\t' ? s + 1 : s;
}
inline bool Hex(const char* s, uint32_t& v) {
    if (!s[0]) return false;
    char* e = nullptr;
    const unsigned long x = strtoul(s, &e, 16);
    if (!e || *e || x > 0xFFFFFFFFul) return false;
    v = (uint32_t)x;
    return true;
}
inline bool Dec(const char* s, int& v) {
    if (!s[0]) return false;
    char* e = nullptr;
    const long x = strtol(s, &e, 10);
    if (!e || *e || x < 0 || x > 1000000) return false;
    v = (int)x;
    return true;
}
inline int SkinIndex(const Plan& p, const char* slug) {
    for (int i = 0; i < p.nSkins; ++i)
        if (!strcmp(p.skin[i].slug, slug)) return i;
    return -1;
}
inline int RowIndex(const Plan& p, int row) {
    for (int i = 0; i < p.nRows; ++i)
        if (p.rows[i].row == row) return i;
    return -1;
}

// Returns false when the text is not a version-1 plan or is inconsistent (an op on a row without a "row" line, ops of one
// outfit not together). Bad single lines are skipped.
inline bool ParsePlan(const char* text, Plan& p) {
    p = Plan{};
    const char* s = text ? text : "";
    int lastSkinOfOp = -1;
    bool split = false;
    while (*s) {
        const char* line = s;
        while (*s && *s != '\n') ++s;
        const char* next = *s ? s + 1 : s;
        char f[8][96];
        const char* q = line;
        int nf = 0;
        while (nf < 8 && q < next && *q != '\n' && *q) {
            q = Field(q, f[nf], sizeof f[nf]);
            ++nf;
            if (*q == '\r' || *q == '\n') break;
        }
        s = next;
        if (!nf || f[0][0] == '#') continue;
        if (!strcmp(f[0], "v") && nf >= 2) {
            Dec(f[1], p.version);
        } else if (!strcmp(f[0], "region") && nf >= 5) {
            if (p.nRegions >= kMaxRegions) { p.overflow = true; continue; }
            Region& r = p.region[p.nRegions];
            snprintf(r.id, sizeof r.id, "%s", f[1]);
            snprintf(r.name, sizeof r.name, "%s", f[2]);
            snprintf(r.group, sizeof r.group, "%s", f[3]);
            if (Hex(f[4], r.bits) && r.bits && r.id[0] && r.name[0]) ++p.nRegions;
        } else if (!strcmp(f[0], "skin") && nf >= 7) {
            if (p.nSkins >= kMaxSkins) { p.overflow = true; continue; }
            Skin& k = p.skin[p.nSkins];
            k = Skin{};
            snprintf(k.slug, sizeof k.slug, "%s", f[1]);
            snprintf(k.name, sizeof k.name, "%s", f[2]);
            if (!k.slug[0] || SkinIndex(p, k.slug) >= 0) continue;
            if (Hex(f[3], k.bakedHide) && Hex(f[4], k.bakedShow) && Hex(f[5], k.modHide) && Hex(f[6], k.modShow)) {
                k.bakedHide &= ~k.bakedShow;
                k.hide = k.bakedHide;
                k.show = k.bakedShow;
                k.firstOp = p.nOps;
                ++p.nSkins;
            }
        } else if (!strcmp(f[0], "op") && nf >= 6) {
            const int si = SkinIndex(p, f[1]);
            Op o;
            if (si < 0 || !Dec(f[2], o.row) || !Hex(f[3], o.key) || !Hex(f[4], o.h) || !Hex(f[5], o.s)) continue;
            if (p.nOps >= kMaxOps) { p.overflow = true; continue; }
            Skin& k = p.skin[si];
            if (k.nOps && lastSkinOfOp != si) split = true;
            if (!k.nOps) k.firstOp = p.nOps;
            lastSkinOfOp = si;
            o.h &= ~o.s;
            p.op[p.nOps++] = o;
            ++k.nOps;
        } else if (!strcmp(f[0], "row") && nf >= 5) {
            Row r;
            if (!Dec(f[1], r.row) || !Hex(f[2], r.key) || !Hex(f[3], r.base) || !Hex(f[4], r.baked) || RowIndex(p, r.row) >= 0) continue;
            if (p.nRows >= kMaxRows) { p.overflow = true; continue; }
            p.rows[p.nRows++] = r;
        }
    }
    if (p.version != 1 || split || p.overflow || !p.nRegions) return false;
    for (int i = 0; i < p.nOps; ++i) {
        const int r = RowIndex(p, p.op[i].row);
        if (r < 0 || p.rows[r].key != p.op[i].key) return false;
    }
    return true;
}

// ---- modes (BodyRegions.cs: Merge / Normalize / ModeOf / SetMode) ------------------------------------------
inline void Normalize(uint32_t& hide, uint32_t& show) { hide &= ~show; }
inline uint32_t Merge(uint32_t mask, uint32_t hide, uint32_t show) {
    Normalize(hide, show);
    return (mask | hide) & ~show;
}
inline Mode ModeOf(const Region& r, uint32_t hide, uint32_t show) {
    Normalize(hide, show);
    if ((hide & r.bits) == r.bits) return kHide;
    if ((show & r.bits) == r.bits) return kShow;
    return kAuto;
}
inline void SetMode(const Region& r, Mode m, uint32_t& hide, uint32_t& show) {
    hide &= ~r.bits;
    show &= ~r.bits;
    if (m == kHide) hide |= r.bits;
    else if (m == kShow) show |= r.bits;
}
inline const char* ModeName(Mode m) { return m == kHide ? "Hide" : m == kShow ? "Show" : "Auto"; }

// The mask each listed row should hold with the overrides set now (or baked = with the ones the layer was baked with):
// base, then per outfit in bake order its own rules' op and its overrides - BodyPartMasks.Apply exactly.
inline void Compute(const Plan& p, bool baked, uint32_t* out /* p.nRows */) {
    for (int i = 0; i < p.nRows; ++i) out[i] = p.rows[i].base;
    for (int k = 0; k < p.nSkins; ++k) {
        const Skin& sk = p.skin[k];
        const uint32_t hide = baked ? sk.bakedHide : sk.hide, show = baked ? sk.bakedShow : sk.show;
        for (int j = sk.firstOp; j < sk.firstOp + sk.nOps; ++j) {
            const int r = RowIndex(p, p.op[j].row);
            if (r < 0) continue;
            out[r] = Merge((out[r] | p.op[j].h) & ~p.op[j].s, hide, show);
        }
    }
}
// The plan agrees with itself: replaying the baked overrides gives every "baked" column (else Mod Forge and this code
// disagree on the rules - refuse rather than write a wrong mask).
inline bool SelfConsistent(const Plan& p) {
    static uint32_t v[kMaxRows];
    Compute(p, true, v);
    for (int i = 0; i < p.nRows; ++i)
        if (v[i] != p.rows[i].baked) return false;
    return true;
}
// The plan hides or shows something the game would not by itself (needs the overrides read in).
inline bool Changes(const Plan& p) {
    static uint32_t v[kMaxRows];
    Compute(p, false, v);
    for (int i = 0; i < p.nRows; ++i)
        if (v[i] != p.rows[i].base) return true;
    return false;
}
inline bool HasRows(const Skin& s) { return s.nOps > 0; }
// The page's On / Off: what outfit k's rows hold without its own overrides (game, earlier outfits, the outfit's own mask).
struct Auto {
    uint32_t all = 0, any = 0;  // bits hidden in every row / in at least one row
};
inline Auto AutoOf(const Plan& p, int k) {
    Auto a;
    a.all = 0xFFFFFFFFu;
    const Skin& sk = p.skin[k];
    for (int j = sk.firstOp; j < sk.firstOp + sk.nOps; ++j) {
        const int r = RowIndex(p, p.op[j].row);
        if (r < 0) continue;
        uint32_t m = p.rows[r].base;
        for (int e = 0; e < k; ++e)
            for (int i = p.skin[e].firstOp; i < p.skin[e].firstOp + p.skin[e].nOps; ++i)
                if (p.op[i].row == p.op[j].row) m = Merge((m | p.op[i].h) & ~p.op[i].s, p.skin[e].hide, p.skin[e].show);
        m = (m | p.op[j].h) & ~p.op[j].s;
        a.all &= m;
        a.any |= m;
    }
    return a;
}
// On = shown, at least in part.
inline bool RegionOn(const Region& r, const Skin& k, const Auto& a) { return (Merge(a.all, k.hide, k.show) & r.bits) != r.bits; }
inline bool RegionPart(const Region& r, const Skin& k, const Auto& a) { return RegionOn(r, k, a) && (Merge(a.any, k.hide, k.show) & r.bits); }
// The setting that turns a region on / off: none when it is like that by itself, so a change taken back leaves nothing behind.
inline Mode ModeFor(const Region& r, bool on, const Auto& a) {
    if (on) return a.any & r.bits ? kShow : kAuto;
    return (a.all & r.bits) == r.bits ? kAuto : kHide;
}
inline bool Differs(const Skin& s) { return s.hide != s.bakedHide || s.show != s.bakedShow; }

// ---- skin.json (JavaScriptSerializer output of RdbSkins.SaveSkinRecord) ------------------------------------------------
// Finds "name":<unsigned number>; false when the key is missing or not a plain number.
inline bool JsonUInt(const std::string& j, const char* name, uint32_t& v) {
    const std::string k = std::string("\"") + name + "\":";
    const size_t at = j.find(k);
    if (at == std::string::npos) return false;
    size_t i = at + k.size();
    while (i < j.size() && j[i] == ' ') ++i;
    unsigned long long x = 0;
    size_t d = 0;
    while (i < j.size() && j[i] >= '0' && j[i] <= '9' && d < 11) x = x * 10 + (unsigned)(j[i++] - '0'), ++d;
    if (!d || x > 0xFFFFFFFFull) return false;
    v = (uint32_t)x;
    return true;
}
inline bool JsonBool(const std::string& j, const char* name, bool& v) {
    const std::string k = std::string("\"") + name + "\":";
    const size_t at = j.find(k);
    if (at == std::string::npos) return false;
    if (!j.compare(at + k.size(), 4, "true")) return v = true, true;
    if (!j.compare(at + k.size(), 5, "false")) return v = false, true;
    return false;
}
// skin.json -> the overrides (missing keys = 0, like RdbSkins.LoadSkinRecord). False = not a skin record.
inline bool ReadOverrides(const std::string& j, uint32_t& hide, uint32_t& show) {
    hide = show = 0;
    if (j.size() < 2 || j.find("\"slug\":") == std::string::npos) return false;
    JsonUInt(j, "bodyHide", hide);
    JsonUInt(j, "bodyShow", show);
    Normalize(hide, show);
    return true;
}
// Returns skin.json with bodyHide / bodyShow set (replaced in place, or added before the final '}'); "" = can't edit it.
inline std::string WriteOverrides(const std::string& j, uint32_t hide, uint32_t show) {
    Normalize(hide, show);
    if (j.find("\"slug\":") == std::string::npos) return "";
    std::string out = j;
    const struct { const char* k; uint32_t v; } kv[2] = {{"bodyHide", hide}, {"bodyShow", show}};
    for (const auto& e : kv) {
        char num[16];
        snprintf(num, sizeof num, "%u", e.v);
        const std::string k = std::string("\"") + e.k + "\":";
        const size_t at = out.find(k);
        if (at != std::string::npos) {
            size_t i = at + k.size(), d = i;
            while (d < out.size() && out[d] >= '0' && out[d] <= '9') ++d;
            if (d == i) return "";  // not a plain number: leave the file alone
            out.replace(i, d - i, num);
        } else {
            const size_t end = out.find_last_of('}');
            if (end == std::string::npos) return "";
            size_t b = end;
            while (b > 0 && (out[b - 1] == ' ' || out[b - 1] == '\r' || out[b - 1] == '\n' || out[b - 1] == '\t')) --b;
            const bool empty = b > 0 && out[b - 1] == '{';
            out.insert(end, std::string(empty ? "" : ",") + k + num);
        }
    }
    return out;
}

// ---- the table in memory -----------------------------------------------------------------------------------------------
// Every plan row must be in the table with its key, holding either the baked mask or the value we wrote last (wrote may be
// null). Returns the first bad plan row index, or -1 when all agree.
inline int CheckTable(const Plan& p, const uint8_t* data, uint32_t count, const uint32_t* wrote, const bool* haveWrote) {
    for (int i = 0; i < p.nRows; ++i) {
        const Row& r = p.rows[i];
        if ((uint32_t)r.row >= count || RowKey(data, (uint32_t)r.row) != r.key) return i;
        const uint32_t m = RowMask(data, (uint32_t)r.row);
        if (m != r.baked && !(wrote && haveWrote && haveWrote[i] && m == wrote[i])) return i;
    }
    return -1;
}

}  // namespace outfitbody

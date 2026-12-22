// outfits_help.h - what each row's explanation says (moved unchanged from Engine Fix's menu; outfits_page.h has the rows), and how
// the two texts and the last action's status line fit into a menu page (one footer and one message line, pages_abi.h).
#pragma once
#include <algorithm>
#include <string>

#include "outfits_page.h"

namespace ofpage {

struct Help {
    char what[320] = "", effect[320] = "";
    int cut = 0;  // an outfit's list of replaced armor is shortened by this many characters (0 = whole), see Compose
};
inline const char* const kRepair = "Close Nioh 3, open Nioh 3 Mod Forge once, then start the game again.";
// st / bst = the last action's status of the Outfits / Body page (outfits::g_status, outfitbody::g_status; "" leaves it out)
inline void ExplainBody(int id, const char* st, const char* bst, Help& h) {
    using namespace outfitbody;
    if (id == kIdBodyEmpty && g_hidden[0]) {
        snprintf(h.what, sizeof h.what, "The body parts of the outfits that are on in Mod Forge do not show in the game: %s.", g_hidden);
        snprintf(h.effect, sizeof h.effect, "%s", kRepair);
        return;
    }
    if (id == kIdBodyEmpty) {
        snprintf(h.what, sizeof h.what, "Outfit Body: hide or show body parts under each outfit that is On (the same choices as Mod Forge's outfit Body tab). %s",
                 g_planOk ? "" : g_planWhy);
        snprintf(h.effect, sizeof h.effect, "Turn outfits on in Nioh 3 Mod Forge -> Outfits, then A / Enter here to refresh.");
        return;
    }
    const Skin* k = Current();
    const char* nm = k ? k->name : "outfit";
    if (id == kIdBodySkin)
        snprintf(h.what, sizeof h.what, "Outfit: Left / Right picks which outfit's body parts you change (%d outfit(s) On in Mod Forge). %s", g_plan.nSkins,
                 k && !HasRows(*k) ? "This one has no mask file and replaces no known armor, so it has no body rows to change." : "");
    else if (id == kIdBodyAdv)
        snprintf(h.what, sizeof h.what, "Advanced: mask bits nobody has named yet (Other (bit N)). Most outfits never use them.");
    else if (id == kIdBodyReset)
        snprintf(h.what, sizeof h.what, "Reset all: every region of %s back to Auto (the outfit mod's own body mask).", nm);
    else
        snprintf(h.what, sizeof h.what, "%s under %s. Auto = what the outfit mod does (shown after 'Auto:'); Hide = always hidden; Show = always shown.",
                 In(id, kIdRegion, g_plan.nRegions) ? g_plan.region[id - kIdRegion].name : "Region", nm);
    snprintf(h.effect, sizeof h.effect, "%s%s%s%sApplies live once you are in control in the field; saved to the outfit (Mod Forge shows the same).", bst,
             bst[0] ? " " : "", st, st[0] ? " " : "");
}
inline void ExplainPiece(int id, const char* st, Help& h) {
    using namespace outfits;
    const int g = (id - kIdPiece) / kRowMax;
    const Outfit& o = g_list[(id - kIdPiece) % kRowMax];
    if (g < 5)
        snprintf(h.what, sizeof h.what, "%s - %s only; your other pieces stay as they are. %s%s%s", o.name, SectionName(1 + g),
                 o.female && !o.male ? "Made for female characters (others keep their own look). " : "",
                 !o.checked ? "Not checked yet: start Nioh 3 Mod Forge once. " : !PieceWearable(o, g) ? "Not offered: " : "",
                 o.checked && !PieceWearable(o, g) ? o.note : "");
    else
        snprintf(h.what, sizeof h.what, "%s: %s", o.name,
                 !o.checked ? "not checked yet - start Nioh 3 Mod Forge once." : o.note[0] ? o.note : "no piece Mod Forge could offer.");
    snprintf(h.effect, sizeof h.effect, "%s%sShows it over what you wear (the game's appearance change, saved with your save). "
             "Applies once you are in control in the field.", st, st[0] ? " " : "");
}
inline void Explain(int id, const char* st, const char* bst, Help& h) {
    using namespace outfits;
    const int cut = h.cut;
    h = Help{};
    if (id >= kIdBodyEmpty) return ExplainBody(id, st, bst, h);
    if (id == kIdEmpty && g_hidden[0]) {
        snprintf(h.what, sizeof h.what, "The outfits that are on in Mod Forge do not show in the game: %s. %s", g_hidden, st);
        snprintf(h.effect, sizeof h.effect, "%s", kRepair);
    } else if (id == kIdEmpty) {
        snprintf(h.what, sizeof h.what, "Outfits: wear an outfit mod you turned on in Mod Forge, right now, without equipping its armor. %s", st);
        snprintf(h.effect, sizeof h.effect, "Turn outfits on in Nioh 3 Mod Forge -> Outfits, then A / Enter here to refresh the list.%s",
                 g_unbuilt ? " If some are on there already: close Nioh 3 and open Mod Forge once." : "");
    } else if (id == kIdOriginal) {
        snprintf(h.what, sizeof h.what, "Original look: every piece back to your equipped armor (what you had before picking here). %s", st);
        snprintf(h.effect, sizeof h.effect, "Outfits on in Mod Forge replace their armor's look, so that armor still shows its outfit here. "
                 "For the armor's own look, turn the outfit off in Mod Forge.");
    } else if (In(id, kIdSec, kSections)) {
        const int sec = id - kIdSec;
        snprintf(h.what, sizeof h.what, "%s", sec == kSecSets ? "Full sets: one row per outfit mod. A wears every piece it provides, one piece after the other."
                 : sec == kSecOther ? "Other: outfits whose pieces Mod Forge did not list (start Mod Forge once to check them)."
                 : "This slot's pieces from every outfit. Pick one per slot to mix outfits; 'Original' puts your own armor back here.");
        snprintf(h.effect, sizeof h.effect, "A / Enter folds or opens this section (Left folds, Right opens). %s", st);
    } else if (In(id, kIdSlotOrig, 5)) {
        const char* s = SectionName(1 + id - kIdSlotOrig);
        snprintf(h.what, sizeof h.what, "Original %s: show your equipped armor's %s again; other pieces stay. %s", s, s, st);
        snprintf(h.effect, sizeof h.effect, "Applies once you are in control in the field.");
    } else if (In(id, kIdSet, g_count)) {
        const Outfit& o = g_list[id - kIdSet];
        const int have = (int)strlen(o.replaces), keep = cut <= 0 ? have : have > cut + 3 ? have - cut - 3 : 0;
        h.cut = snprintf(h.what, sizeof h.what, "%s%s%.*s%s. %s%s%s", o.name, o.replaces[0] ? " - replaces " : "", keep, o.replaces, keep < have ? "..." : "",
                 o.female && !o.male ? "Made for female characters (others keep their own look). " : "",
                 !o.checked ? "Not checked yet: start Nioh 3 Mod Forge once. " : o.note[0] ? "Not offered: " : "", o.checked ? o.note : "");
        snprintf(h.effect, sizeof h.effect, "%s%sWears every piece it provides, one after another (other slots stay). "
                 "Applies once you are in control in the field.", st, st[0] ? " " : "");
    } else if (In(id, kIdPiece, kPieceGroups * kRowMax) && (id - kIdPiece) % kRowMax < g_count) {
        ExplainPiece(id, st, h);
    }
}

// ---- fitting it into a page: footer (kFooterMax bytes) + one message line (kMessageMax) ---------------------------------------
constexpr size_t kFooterMax = 239, kMessageMax = 159;  // N3PageSnapshot.footer / .toast without their NUL
struct Lines {
    std::string footer, message;
};
inline std::string Join(std::string a, const std::string& b) {
    while (!a.empty() && a.back() == ' ') a.pop_back();
    if (!a.empty() && !b.empty()) a += ' ';
    return a + b;
}
// How much of s fits into max bytes: whole when it does, else up to the last sentence end, else the last space.
inline size_t FitLen(const std::string& s, size_t max) {
    if (s.size() <= max) return s.size();
    for (size_t i = max; i > max / 3; --i)
        if (s[i] == ' ' && (s[i - 1] == '.' || s[i - 1] == ';')) return i;
    const size_t sp = s.rfind(' ', max);
    return sp == std::string::npos || !sp ? max : sp;
}
// Status texts always show in full on the message line; the explanation fills the footer, and what is left of it goes to the
// message line when no status needs it.
inline Lines Compose(int id, const char* st, const char* bst) {
    Lines out;
    Help h;
    Explain(id, "", "", h);  // h.cut = the first text's full length for an outfit row
    if (h.cut > (int)kFooterMax) {  // what matters ("Not checked yet", "Not offered") stands after the long armor list: shorten the list
        h.cut -= (int)kFooterMax;
        Explain(id, "", "", h);
    }
    const std::string all = Join(h.what, h.effect), 
                      status = id == kIdBodyEmpty ? "" : id > kIdBodyEmpty ? Join(bst, st) : std::string(st);
    const size_t n = FitLen(all, kFooterMax);
    out.footer = all.substr(0, n);
    const size_t rest = (std::min)(all.find_first_not_of(' ', n), all.size());
    out.message = status.empty() ? all.substr(rest) : status;
    out.message.resize(FitLen(out.message, kMessageMax));
    return out;
}

}  // namespace ofpage

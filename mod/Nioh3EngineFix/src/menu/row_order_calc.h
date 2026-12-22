// row_order_calc.h - which row stands where (pure; tests/sections_test.cpp).
//
// The menu owns the ORDER: per page a list of places, each an anchor ("Patches.VRR") and the group title it stands under. The rows
// come from the mods (sections). The rule:
//   1. Every place shows the row(s) with that anchor, whoever owns them. Nobody has it (its owner is off, missing or has no such
//      row on this PC): the place is empty and the places after it are not affected.
//   2. Every other row of a section is shown in the section's own block at the end of the section's page: rows without an anchor and
//      rows whose anchor is in no list. Such a row brings its own header, else the section's title stands over it.
//   3. An anchor in another page's list is not a stray: the row is on that page only.
//   4. A section for a page the menu does not have goes to the fallback page. So no row is ever lost.
#pragma once
#include <algorithm>
#include "sections_calc.h"

namespace roworder {

struct Place {
    const char* anchor;
    const char* group;  // title over the run of places with the same one, nullptr = none
};
struct Page {
    const char* host;  // N3SectionProvider.host of the sections that belong here ("EngineFix.Cpu"), nullptr = none
    const Place* places;
    int n;
};
struct Section {
    const char* host;
    const char* title;  // seccalc::Title
    const seccalc::Cache* rows;
};

class Order {
  public:
    // pages must outlive the object. fallback = index of the page for sections with an unknown host.
    Order(const Page* pages, int n, int fallback) : pages_(pages), n_(n), fallback_(fallback) {
        for (int p = 0; p < n; ++p)
            for (int i = 0; i < pages[p].n; ++i) all_.push_back({seccalc::Hash(pages[p].places[i].anchor), pages[p].places[i].anchor});
        std::sort(all_.begin(), all_.end(), [](const Known& a, const Known& b) { return a.hash < b.hash; });
    }
    // some page has a place for this anchor
    bool Listed(const seccalc::Item& it) const {
        if (!it.r.v2.anchor[0]) return false;
        for (auto k = std::lower_bound(all_.begin(), all_.end(), it.anchor, [](const Known& a, uint32_t h) { return a.hash < h; });
             k != all_.end() && k->hash == it.anchor; ++k)
            if (!std::strcmp(k->anchor, it.r.v2.anchor)) return true;
        return false;
    }
    int PageOf(const char* host) const {
        for (int p = 0; p < n_; ++p)
            if (host && pages_[p].host && !std::strcmp(pages_[p].host, host)) return p;
        return fallback_;
    }
    // out(section, item, header): the page's rows in order; header = the title to draw above this row, nullptr = none.
    // selectable = only rows the cursor can stand on.
    template <class Out>
    void Compose(int page, const Section* s, int ns, bool selectable, Out&& out) const {
        const char* over = nullptr;  // the title above the row before
        auto give = [&](int si, const seccalc::Item& it, const char* title) {
            if (selectable && !seccalc::Selectable(it.r.v2)) return;
            const bool draw = title && title[0] && (!over || std::strcmp(over, title));
            over = title && title[0] ? title : nullptr;
            out(si, it, draw ? title : nullptr);
        };
        for (int i = 0; i < pages_[page].n; ++i) {
            const Place& pl = pages_[page].places[i];
            const uint32_t h = seccalc::Hash(pl.anchor);
            for (int si = 0; si < ns; ++si)
                for (const seccalc::Item& it : s[si].rows->rows)
                    if (it.anchor == h && !std::strcmp(it.r.v2.anchor, pl.anchor)) give(si, it, pl.group);
        }
        for (int si = 0; si < ns; ++si) {
            if (PageOf(s[si].host) != page) continue;
            const char* head = s[si].title;
            for (const seccalc::Item& it : s[si].rows->rows) {
                if (Listed(it)) continue;
                if (it.r.v2.header[0]) head = it.r.v2.header;
                else if (it.r.v2.anchor[0]) head = s[si].title;
                give(si, it, head);
            }
        }
    }

  private:
    struct Known {
        uint32_t hash;
        const char* anchor;
    };
    const Page* pages_;
    int n_, fallback_;
    std::vector<Known> all_;
};

}  // namespace roworder

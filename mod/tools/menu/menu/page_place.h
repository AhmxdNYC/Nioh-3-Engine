// page_place.h - the pages the manifests say (modtabs::g_data, page_data_calc.h) get their row ids: a slot for a page a mod draws
// (page_route_calc.h), the fixed row of a page the menu draws itself (kOwnPages), and the page sections go to sections.h. Included by items.h.
#pragma once

namespace modtabs {
inline bool OwnRow(int row) {  // a page the menu draws itself
    for (const OwnPage& o : kOwnPages) if (o.row == row) return true;
    return false;
}
inline void PlacePages() {
    int home = -1, slots = 0;
    pageroute::g_slotN = 0;
    std::vector<const pagedata::Page*> sections;
    for (auto& p : g_data.pages) {
        const std::string& key = p.p.svc;
        p.row = 0;
        if (key.rfind("page.", 0) == 0) {
            bool twice = false;
            for (int i = 0; i < slots; ++i) twice = twice || pageroute::g_pageSlot[i].svc == key;
            if (twice) { MLOG("mod tabs: %s: a second page with the name %s, left out", p.mod.c_str(), key.c_str()); continue; }
            if (slots >= pageroute::kSlots) { MLOG("mod tabs: more than %d pages, %s left out", pageroute::kSlots, key.c_str()); continue; }
            pageroute::Slot& slot = pageroute::g_pageSlot[slots];
            slot.svc = p.p.svc; slot.mod = p.mod; slot.when = p.p.when;
            if (p.p.home && home < 0) home = slots;
            p.row = kHostedFirst + slots++;
        } else if (key.rfind("section.", 0) == 0) sections.push_back(&p);
        else if (!_stricmp(p.mod.c_str(), kOwnName))
            for (const OwnPage& o : kOwnPages) if (key == o.key) p.row = o.row;
    }
    pageroute::g_slotN = slots;
    pageroute::g_home = home;
    for (const OwnPage& o : kOwnPages) {  // its manifest is gone or damaged: every page is still there, under one heading, by its bare name
        if (PageOfRow(o.row)) continue;
        pagedata::Page g;
        g.p.svc = o.key; g.p.label = g.p.shortName = strchr(o.key, '.') + 1; g.p.category = kOwnName; g.p.always = true;
        g.mod = g.disp = kOwnName; g.row = o.row;
        g_data.pages.push_back(g);
    }
    std::stable_sort(sections.begin(), sections.end(), [](const auto* a, const auto* b) { return a->p.order < b->p.order; });
    secs::Forget();
    for (const auto* p : sections) secs::Know(p->p.svc, p->mod, p->p.in);
}
}  // namespace modtabs

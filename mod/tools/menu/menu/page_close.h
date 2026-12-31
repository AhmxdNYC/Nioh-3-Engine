// page_close.h - close requests of pages that are not on screen (closereq_calc.h has the rule). Included in menu.cpp's private
// namespace after menu_rematch_host.h. Render thread only.
#pragma once
#include "closereq_calc.h"

// Call once per frame. true = a page of a mod that is on asked for the menu to close while another page was showing.
bool HiddenPageWantsClose(bool open, ULONGLONG now) {
    static closereq::Watch watch[kHostMax];
    static ULONGLONG next = 0;
    if (!open) {
        for (auto& w : watch) w.MenuOpened();  // what is set now is old when the menu opens
        next = 0;
        return false;
    }
    if (g_rematchPage && g_activeHost >= 0 && g_rematchFreshAt) watch[g_activeHost].Shown((g_rematchView.flags & rmb::CloseRequested) != 0);
    if (now < next) return false;
    next = now + 100;
    bool close = false;
    for (int i = 0; i < kHostMax; ++i) {
        const ProvHost& h = g_prov[i];
        if (!h.p || !h.session || (g_rematchPage && i == g_activeHost) || ProviderTable(i) != h.p || CoreFlag(h.p->mod) == 0) continue;
        static rmb::Snapshot s;
        s = rmb::Snapshot{};
        s.size = sizeof s;
        s.version = rmb::kVersion;
        if (h.api.CopySnapshot(h.session, &s, sizeof s) != rmb::Accepted || !ValidHostSnapshot(s, h.session)) continue;
        if (!watch[i].Hidden((s.flags & rmb::CloseRequested) != 0, (s.flags & pageroute::kFlagGoto) != 0)) continue;
        if (g_log) g_log("MENU: %s asked to close the menu while another page was open", HostSvcName(i));
        close = true;
    }
    return close;
}

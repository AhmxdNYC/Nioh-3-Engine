// look_put.h - the rows of look_rows.h as text rows (included by draw.h, which has the colours and the row type).
#pragma once

namespace look {
// The two kinds of rows as text rows (draw.h FillBody).
template <class P, class R>
bool Put(P& put, R (&body)[kBodyMax], int& nb, int& selRow, int id) {
    char lab[96], val[48];
    const bool sel = id == g_sel;
    if (id == kMenuLookRow) {
        snprintf(lab, sizeof lab, "%sMenu look", sel ? "> " : "  ");
        snprintf(val, sizeof val, "< %s >", g_cfg.look ? "Classic text" : "New");
        if (sel) selRow = nb;
        put(body, nb, kBodyMax, lab, "", val, sel ? cWhite : cGray, g_cfg.look ? cYellow : cGray, sel, false);
        return true;
    }
    if (!IsGroupRow(id)) return false;
    const std::vector<Group> g = Groups();
    const int i = id - kModsGroupFirst;
    if (i >= (int)g.size()) return true;
    snprintf(lab, sizeof lab, "%s%s", sel ? "> " : "  ", g[i].name.c_str());
    if (g[i].settings) snprintf(val, sizeof val, "%d", (int)g[i].rows.size());
    else snprintf(val, sizeof val, "%d/%d active", g[i].on, (int)g[i].rows.size());
    if (sel) selRow = nb;
    put(body, nb, kBodyMax, lab, "", val, sel ? cWhite : cGray, cGray, sel, false);
    return true;
}
}  // namespace look

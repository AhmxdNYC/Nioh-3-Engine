// ---- UO #10: glyph set from the connected pad ---------------------------------------------------------------------------
// [Menu] ButtonStyle Auto (default) picks Xbox / PlayStation / Nintendo from the vendor id of the HID joysticks / gamepads
// (pad_family.h); Xbox / PlayStation / Nintendo in the ini is an override. Checked on the first frame and at every menu open
// (a few user32 calls, no memory scan), so a pad swapped while the menu is closed shows its glyphs at the next open.
int g_btnStyleIni = pad_family::kAuto;
volatile LONG g_btnStyleChecked = 0;
int (*g_enumPads)(padcard::PadId* out, int cap) = nullptr;  // tests: fake vendor / product ids
int EnumPads(padcard::PadId* out, int cap) {  // also feeds the UO #8 status card
    if (g_enumPads) return g_enumPads(out, cap);
    return padlist::Connected(out, cap);
}
const char* StyleName(int s) { return s == pad_family::kPlayStation ? "PlayStation" : s == pad_family::kNintendo ? "Nintendo" : "Xbox"; }
void RefreshButtonStyle() {
    padcard::PadId pads[16];
    uint16_t vids[16];
    const int n = g_btnStyleIni >= 0 ? 0 : EnumPads(pads, 16);
    for (int i = 0; i < n; ++i) vids[i] = pads[i].vid;
    const int s = pad_family::Effective(g_btnStyleIni, vids, n);
    const bool first = !InterlockedExchange(&g_btnStyleChecked, 1);
    if (first || s != menu_style::g_btnStyle) {
        if (g_btnStyleIni >= 0) MLOG("button style %s (ini override)", StyleName(s));
        else MLOG("button style %s (auto: %d pad(s)%s%04X)", StyleName(s), n, n ? ", first vid " : "", n ? vids[0] : 0);
    }
    menu_style::g_btnStyle = s;
}
int ButtonStyle() { return menu_style::g_btnStyle; }  // menustate button_style

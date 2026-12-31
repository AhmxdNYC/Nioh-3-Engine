// menu_our_pages.h - the menu tests with the pages our own mods have: the manifests of this repository (menu/modtabs.h g_testManifests), and the
// row ids of their pages by the name of the page's service. Included inside namespace menu, after menu.cpp. Nothing here is the menu's.
#pragma once

inline std::vector<n3m::Manifest> OurManifests() {
    std::vector<n3m::Manifest> v;
    const std::filesystem::path mod = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    for (const auto& dir : {mod, mod / "tools"})
        for (const auto& d : std::filesystem::directory_iterator(dir)) {
            std::ifstream f(d.path() / "manifest.ini", std::ios::binary);
            if (!f) continue;
            std::stringstream s;
            s << f.rdbuf();
            n3m::Manifest m;
            std::string err;
            if (n3m::Parse(s.str(), m, err) && !m.internal) v.push_back(m);
        }
    return v;
}
inline int RowOf(const char* svc) {
    const pagedata::Page* p = modtabs::PageOfKey(svc);
    return p ? p->row : -1;
}
inline void UseOurPages() {
    modtabs::g_testManifests = &OurManifests;
    modtabs::ReadManifests();
    modtabs::g_read = false;  // the first Load of a test has its own game folder
}
const bool g_ourPages = (UseOurPages(), true);
// a line of the Modes tab's front page by its name (its place in the list changes with what is installed)
inline int ModeAt(const char* name) {
    const std::vector<modehome::Entry> v = modehome::Modes();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].name == name) return (int)i;
    return -1;
}
inline modehome::Entry ModeNamed(const char* name) { return modehome::At(ModeAt(name)); }
inline int SecSlotOf(const char* svc) { for (int s = 0; s < secs::g_slots; ++s) if (secs::g_secSlot[s].svc == svc) return s; return -1; }
#define kHomeHost pageroute::g_home
#define kRematchRow RowOf("page.BossRush.Match")
#define kBossRunRow RowOf("page.BossRush")
#define kBossRushRow RowOf("page.BossRush.Home")
#define kPracticeRow RowOf("page.Training")
#define kPlayerRow RowOf("page.Training.Player")
#define kSoulCoresRow RowOf("page.SoulCores")
#define kFrameMeterTabRow RowOf("page.FrameMeter")
#define kCamKiTabRow RowOf("page.CamKi")
#define kColorFiltersTabRow RowOf("page.ColorFilters")
#define kCarnageRow RowOf("page.Carnage")
#define kOutfitsTabRow RowOf("page.Outfits")
#define kOutfitBodyTabRow RowOf("page.Outfits.Body")
#define kSavesTabRow RowOf("page.Saves")
#define kHudLayoutTabRow RowOf("page.HudLayout")

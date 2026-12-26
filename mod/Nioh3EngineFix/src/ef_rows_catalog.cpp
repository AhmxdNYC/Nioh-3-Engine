// ef_rows_catalog.cpp - Engine Fix's catalog rows: every key of Nioh3EngineFix.ini in mod/settings/catalog.json that no other mod owns
// (ef_catalog_gen.h). The Settings pages show some of them, the "All config" pages all of them, each at "<Section>.<Key>".
//
// Most count from the next start of the game. A few apply at once: a [Tuning] / CBS value through Engine Fix's live setter, and a
// setting that also is a row of ours (HitStopFix, FrameWarp) through that row. A press waits for the menu to close to be saved.
#include "ef_rows_catalog.h"
#include <windows.h>
#include "../../common/catsec.h"
#include "ef_catalog_gen.h"
#include "menu_shipped_defaults.h"

namespace efrows::catalog {
namespace {
catsec::Section g_rows;
std::vector<std::string> g_live;  // per row: the value the running game has (TuningLive rows)
std::vector<N3SectionRowV3> g_made;  // the filled rows: the menu reads them all on every page build
uint64_t g_madeRev = 0;
SRWLOCK g_madeLock = SRWLOCK_INIT, g_liveLock = SRWLOCK_INIT;

const setting_ui::Def& Def(uint32_t key) { return eficat::kRows[key - 1]; }
bool Live(uint32_t key) { return Def(key).apply == setting_ui::Apply::TuningLive; }

// Hands a live value to its fix. "2" of a switch = installed but off: off now, not installed from the next start.
bool Tune(uint32_t key, const std::string& v, char* reply, size_t cap) {
    const setting_ui::Def& d = Def(key);
    AcquireSRWLockExclusive(&g_liveLock);
    g_live[key - 1] = v;
    ReleaseSRWLockExclusive(&g_liveLock);
    if (Host().tuning && Host().tuning(d.liveKey, !strcmp(d.section, "Patches") && v == "2" ? "0" : v.c_str(), reply, cap)) return true;
    snprintf(reply, cap, "Live setter unavailable; save for the next launch.");
    return false;
}
// The row has a new value: apply it if it can be, and say how it counts.
void Pressed(uint32_t key, char* note, uint32_t cap) {
    const setting_ui::Def& d = Def(key);
    const std::string v = g_rows.Now(key);
    char reply[256] = "Next launch: save to ini, then restart the game.";
    const bool on = atoi(v.c_str()) != 0;
    if (Live(key)) Tune(key, v, reply, sizeof reply);
    else if (d.apply == setting_ui::Apply::MenuLive) {
        const bool ok = SetTwin(d.section, d.key, atoi(v.c_str()));
        if (!strcmp(d.key, "HitStopFix"))
            snprintf(reply, sizeof reply, "%s", !ok ? "Move slow-mo patch (P11) is not installed this session; save for the next launch."
                                                : on ? "Move slow-mo fix on now. Save to keep it." : "Move slow-mo fix off now. Save to keep it.");
        else
            snprintf(reply, sizeof reply, "%s", on ? "Frame warp on now (auto-supports FSR Frame Gen). Save to keep it." : "Frame warp off now. Save to keep it.");
    }
    if (note && cap) snprintf(note, cap, "%s", reply);
    if (Host().log) Host().log("MENU: [%s] %s requested %s - %s", d.section, d.key, v.c_str(), reply);
}
template <class Edit>
int Do(uint32_t key, char* note, uint32_t cap, Edit&& edit) {
    if (note && cap) note[0] = 0;
    if (!key || key > (uint32_t)eficat::kRowN) return N3SEC_NO_ROW;
    if (Def(key).kind == setting_ui::Kind::Manual) return N3SEC_BAD_ARG;
    const std::string was = g_rows.Now(key);
    const int r = edit();
    if (r == N3SEC_OK && g_rows.Now(key) != was) Pressed(key, note, cap);
    return r;
}
}  // namespace

void Start(const wchar_t* ini) {
    g_rows.SaveOnClose(true);
    g_rows.ReloadOnly(true);
    g_rows.Init(eficat::kRows, eficat::kRowN, ini);
    for (uint32_t k = 1; k <= (uint32_t)eficat::kRowN; ++k) g_live.push_back(g_rows.Now(k));
}
int Count(uint32_t* n) {
    *n = (uint32_t)eficat::kRowN;
    return N3SEC_OK;
}
int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (i >= (uint32_t)eficat::kRowN) return N3SEC_NO_ROW;
    if (bytes < sizeof(N3SectionRowV3)) return g_rows.Row(i, o, bytes);
    uint64_t rev = 0;
    if (const int r = g_rows.Revision(&rev)) return r;
    if (!TryAcquireSRWLockExclusive(&g_madeLock)) return N3SEC_BUSY;
    int r = N3SEC_OK;
    if (g_made.empty() || rev != g_madeRev) {
        g_made.resize((size_t)eficat::kRowN);
        for (uint32_t k = 0; k < (uint32_t)eficat::kRowN && !r; ++k) {
            N3SectionRow& m = g_made[k].v2;
            const setting_ui::Def& d = eficat::kRows[k];
            if ((r = g_rows.Row(k, &m, sizeof g_made[k])) != N3SEC_OK || !(m.flags & N3SEC_ROW_RESET)) continue;
            const bool at = catsec::AtDefault(d, g_rows.Now(k + 1), shipped_defaults::Get(d.section, d.key, d.initial));  // what Change() sets back
            m.flags = (m.flags & ~N3SEC_ROW_NOT_DEFAULT) | (at ? 0u : N3SEC_ROW_NOT_DEFAULT);
        }
        g_madeRev = r ? 0 : rev;  // the revision starts at 1
    }
    if (!r) memcpy(static_cast<void*>(o), &g_made[i], sizeof g_made[i]);
    ReleaseSRWLockExclusive(&g_madeLock);
    return r;
}
int Help(uint32_t key, N3SectionHelp* o, uint32_t bytes) { return g_rows.Help(key, o, bytes); }
int Choice(uint32_t key, uint32_t i, char* raw, uint32_t rc, char* shown, uint32_t sc) { return g_rows.Choice(key, i, raw, rc, shown, sc); }
int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    return Do(key, note, cap, [&] {
        const setting_ui::Def& d = Def(key);
        return dir == N3SEC_DIR_RESET ? g_rows.SetRaw(key, shipped_defaults::Get(d.section, d.key, d.initial), nullptr, 0) : g_rows.Change(key, dir, nullptr, 0);
    });
}
int SetRaw(uint32_t key, const char* raw, char* note, uint32_t cap) {
    return Do(key, note, cap, [&] { return g_rows.SetRaw(key, raw, nullptr, 0); });
}
int Commit() { return g_rows.Commit(); }
int Status(N3SectionStatus* o, uint32_t bytes) { return g_rows.Status(o, bytes); }

uint32_t Find(const char* section, const char* key) {
    for (int i = 0; i < eficat::kRowN; ++i)
        if (!strcmp(eficat::kRows[i].section, section) && !strcmp(eficat::kRows[i].key, key)) return (uint32_t)i + 1;
    return 0;
}
void Follow(uint32_t key, const std::string& v, bool running) { g_rows.Follow(key, v, running); }
bool Unsaved(uint32_t key, std::string& v) {
    v = g_rows.Now(key);
    return g_rows.Unsaved(key);
}
void TakeFile() {
    g_rows.Reload();
    for (uint32_t key = 1; key <= (uint32_t)eficat::kRowN; ++key) {
        if (!Live(key)) continue;
        const std::string v = g_rows.Now(key);
        AcquireSRWLockShared(&g_liveLock);
        const bool same = g_live[key - 1] == v;
        ReleaseSRWLockShared(&g_liveLock);
        if (same) continue;
        char reply[256] = "";
        Tune(key, v, reply, sizeof reply);
        if (Host().log) Host().log("MENU: Shrine live: [%s] %s -> %s - %s", Def(key).section, Def(key).key, v.c_str(), reply);
    }
}
}  // namespace efrows::catalog

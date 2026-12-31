// ct_pages.h - "Play a trial" in the mod menu, the first row of the tab, as a page of this mod's own tab (page.ComboTrials, shared/abi/pages_abi.h + shared/page_kit.h): the trials of the weapon in
// hand, play, record, rename, delete. The menu calls these from its own thread, so nothing here touches a file or the game: a row only leaves an order (CtOrder) for
// the mod's thread, which also hands over the list (CtPagesList).
#pragma once
#include "../shared/page_kit.h"
#include "ct_files.h"
#include "../common/codes_client.h"
#include "ct_code_calc.h"
#define CTPG_WHITE 0x00DEE9EFu  // mod menu colours without alpha (menu/items.h)
#define CTPG_DIM 0x007A848Au
#define CTPG_YELLOW 0x0067B5E5u
enum { CTO_NONE, CTO_RECORD, CTO_PLAY, CTO_STOP, CTO_RENAME, CTO_DELETE, CTO_SHOW, CTO_SHOWME, CTO_COPY, CTO_PASTE };
typedef struct { int what; char file[CT_FILE_NAME], title[CT_TITLE]; } CtOrder;
enum { CTPG_ROOT = 1, CTPG_ONE, CTPG_NAME, CTPG_PASTE };
enum { CTID_WEAPON = 1, CTID_RECORD, CTID_STOP, CTID_PLAY, CTID_RENAME, CTID_DELETE, CTID_LETTER, CTID_ERASE, CTID_SAVE, CTID_SHOW, CTID_SHOWME, CTID_COPY, CTID_PASTE, CTID_KEEP, CTID_CANCEL, CTID_ITEM = 100, CTID_BAD = 1000 };
static const char k_ctpg_abc[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -+";

static struct {
    SRWLOCK lock;          // list, order, said
    CtList list;
    CtOrder order;
    CtTrial give;          // CTO_PASTE: the trial to save
    char said[96]; int saidBad;
    volatile LONG weapon, busy, opened;  // in hand (-1 = not known) / 1 records, 2 plays / the tick a page was last drawn
    volatile LONG inited;
    const char* volatile no;             // why nothing can be recorded or played, null = it can. A constant text
} g_ctp;
static N3Pk g_ctpKit;     // the rest is guarded by its lock
static int g_ctpShow = -1, g_ctpAuto = 1, g_ctpLetter, g_ctpSure;
static LONG g_ctpSince;   // the tick the page was opened
static CtItem g_ctpOne;
static char g_ctpName[CT_TITLE];
static CtTrial g_ctpNew;                       // the pasted one, looked at before it is saved
static CtCode g_ctpCode;
static N3Codes g_ctpCodes;                     // the Menu tool's share codes; no api = no code rows

static void CtpOrder(int what, const char* file, const char* title) {
    AcquireSRWLockExclusive(&g_ctp.lock);
    g_ctp.order.what = what;
    snprintf(g_ctp.order.file, sizeof g_ctp.order.file, "%s", file); snprintf(g_ctp.order.title, sizeof g_ctp.order.title, "%s", title);
    ReleaseSRWLockExclusive(&g_ctp.lock);
}
static int CtpCannot(N3Pk* k) {  // says it and leaves the menu open
    const char* const no = g_ctp.no;
    if (no) n3pk_toast(k, CTPG_YELLOW, "%s", no);
    return no != nullptr;
}
static bool CtPagesSeen() { const LONG t = g_ctp.opened; return t && (LONG)GetTickCount() - t < 1500; }  // somebody looks at the page now
static void CtpRoot(N3PkSink* s) {
    char v[96];
    const int hand = g_ctp.weapon;
    if (g_ctpAuto) g_ctpShow = hand;  // -1: not read yet, then no weapon and no trials are named
    const int known = g_ctpShow >= 0;
    AcquireSRWLockShared(&g_ctp.lock);
    const CtList* l = &g_ctp.list;
    n3pk_title(s, "Combo trials");
    if (g_ctp.busy) n3pk_row(s, CTID_STOP, CTPG_YELLOW, g_ctp.busy == 1 ? "Stop and save the recording" : "Stop playing", "");  // while one runs: what the page was opened for
    if (known) snprintf(v, sizeof v, "< %s >", AoWeaponName(g_ctpShow)); else v[0] = 0;
    n3pk_row(s, CTID_WEAPON, CTPG_WHITE, known && g_ctpShow == hand ? "Weapon in your hand" : "Weapon", v);
    const char* const no = g_ctp.no;
    if (no) n3pk_note(s, CTPG_YELLOW, "%s", no);
    n3pk_section(s, "Trials");
    int here = 0, bad = 0, other = 0;
    for (int i = 0; i < l->n; ++i) {
        const CtItem* it = &l->it[i];
        if (it->weapon < 0) { ++bad; continue; }
        if (it->weapon != g_ctpShow) { other += known; continue; }
        snprintf(v, sizeof v, "%d step%s", it->steps, it->steps == 1 ? "" : "s");
        n3pk_row(s, CTID_ITEM + i, CTPG_WHITE, it->title, v);
        ++here;
    }
    if (!known) { if (GetTickCount() - (DWORD)g_ctpSince > 2000) n3pk_note(s, CTPG_DIM, "Choose a weapon above."); }  // it cannot be read
    else if (!here) { n3pk_note(s, CTPG_DIM, "No trial for this weapon yet."); n3pk_note(s, CTPG_DIM, "Record one, or add a trial file."); }  // a note is one line of the menu
    if (other) n3pk_note(s, CTPG_DIM, "%d more for other weapons", other);
    if (l->more) n3pk_note(s, CTPG_YELLOW, "Too many files: %d are not shown", l->more);
    if (!g_ctp.busy) { n3pk_section(s, "New"); n3pk_row(s, CTID_RECORD, no ? CTPG_DIM : CTPG_WHITE, "Record a new trial", no ? "not possible" : "A: start"); } else if (g_ctpCodes.api) n3pk_section(s, "New");
    if (g_ctpCodes.api) n3pk_row(s, CTID_PASTE, CTPG_WHITE, "Paste code", "A: look at it");
    if (bad) {
        n3pk_section(s, "Files that do not work");
        for (int i = 0; i < l->n; ++i) if (l->it[i].weapon < 0) n3pk_row(s, CTID_BAD + i, CTPG_YELLOW, l->it[i].file, l->it[i].bad.why);
    }
    ReleaseSRWLockShared(&g_ctp.lock);
}
static void CtpNew(N3PkSink* s) {  // what is in the pasted code
    const CtTrial* t = &g_ctpNew;
    const int hand = g_ctp.weapon, skills = 6;
    int same = 0;
    AcquireSRWLockShared(&g_ctp.lock);
    for (int i = 0; i < g_ctp.list.n; ++i) same |= g_ctp.list.it[i].weapon >= 0 && !_stricmp(g_ctp.list.it[i].title, t->title);
    ReleaseSRWLockShared(&g_ctp.lock);
    n3pk_title(s, "Pasted: %s", t->title);
    n3pk_row(s, CTID_KEEP, CTPG_WHITE, "Save this trial", same ? "with a number" : "");
    n3pk_row(s, CTID_CANCEL, CTPG_WHITE, "Cancel", "");
    n3pk_section(s, "What it is");
    n3pk_note(s, CTPG_WHITE, "Weapon: %s", AoWeaponName(t->weapon));
    n3pk_note(s, CTPG_WHITE, "Style: %s", CtStyle(t));
    n3pk_note(s, CTPG_WHITE, "Steps: %d", t->n);
    if (t->by[0]) n3pk_note(s, CTPG_WHITE, "By: %s", t->by);
    if (same) n3pk_note(s, CTPG_YELLOW, "You have a trial of this name. Both stay.");
    if (hand >= 0 && hand != t->weapon) { n3pk_section(s, "To play it"); n3pk_note(s, CTPG_YELLOW, "Take: %s (you hold: %s)", AoWeaponName(t->weapon), AoWeaponName(hand)); }
    if (!CtSkillOf(t, 0)) return;
    n3pk_section(s, "Skills you need for it");
    for (int i = 0; const char* k = CtSkillOf(t, i); ++i) {
        if (i < skills) n3pk_note(s, CTPG_WHITE, "%s", k);
        else if (!CtSkillOf(t, i + 1)) n3pk_note(s, CTPG_DIM, "and %d more", i + 1 - skills);
    }
}
static void CtpRows(N3Pk*, int page, N3PkSink* s) {
    if (!CtPagesSeen()) { g_ctp.weapon = -1; g_ctpSince = (LONG)GetTickCount(); }  // opened: what he held the last time says nothing
    InterlockedExchange(&g_ctp.opened, (LONG)GetTickCount());
    if (page == CTPG_ROOT) { CtpRoot(s); return; }
    if (page == CTPG_PASTE) { CtpNew(s); return; }
    if (page == CTPG_ONE) {
        n3pk_title(s, "%s", g_ctpOne.title);
        n3pk_row(s, CTID_PLAY, CTPG_WHITE, "Play", "");
        n3pk_row(s, CTID_SHOW, CTPG_WHITE, "Show me", "a ghost does it");
        n3pk_row(s, CTID_SHOWME, CTPG_WHITE, "Show me with my character", "");
        if (g_ctpCodes.api) n3pk_row(s, CTID_COPY, CTPG_WHITE, "Copy code", "to share it");
        n3pk_row(s, CTID_RENAME, CTPG_WHITE, "Rename", "");
        n3pk_row(s, CTID_DELETE, g_ctpSure ? CTPG_YELLOW : CTPG_WHITE, g_ctpSure ? "Delete it for good? A: yes" : "Delete", "");
        n3pk_note(s, CTPG_DIM, "%s, %d steps", AoWeaponName(g_ctpOne.weapon), g_ctpOne.steps);
        n3pk_note(s, CTPG_DIM, "File: %s", g_ctpOne.file);
        return;
    }
    char v[8];
    n3pk_title(s, "New name: %s_", g_ctpName);
    snprintf(v, sizeof v, "< %c >", k_ctpg_abc[g_ctpLetter] == ' ' ? '_' : k_ctpg_abc[g_ctpLetter]);
    n3pk_row(s, CTID_LETTER, CTPG_WHITE, "Letter", v);
    n3pk_row(s, CTID_ERASE, CTPG_WHITE, "Erase the last letter", "");
    n3pk_row(s, CTID_SAVE, CTPG_WHITE, "Save this name", "");
}
static void CtpAct(N3Pk* k, int page, int id, uint32_t a) {
    const int side = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    if (id != CTID_DELETE) g_ctpSure = 0;
    if (page == CTPG_ROOT) {
        if (id == CTID_WEAPON) { g_ctpAuto = !side; if (side) g_ctpShow = (g_ctpShow < 0 && side < 0 ? 0 : g_ctpShow + side + AO_WEAPONS_N) % AO_WEAPONS_N; return; }
        if (id == CTID_RECORD && !side) { if (CtpCannot(k)) return; CtpOrder(CTO_RECORD, "", ""); n3pk_close_menu(k); return; }
        if (id == CTID_STOP && !side) { CtpOrder(CTO_STOP, "", ""); return; }
        if (id == CTID_PASTE && !side) {
            char why[200] = "";
            if (g_ctpCodes.api && g_ctpCodes.api->paste(g_ctpCodes.kind, CtCodeWalk, &g_ctpCode, why, sizeof why) && CtCodeDone(&g_ctpCode, why, sizeof why)) { g_ctpNew = g_ctpCode.t; n3pk_push(k, CTPG_PASTE); }
            else n3pk_toast(k, CTPG_YELLOW, "%s", why);
            return;
        }
        if (id < CTID_ITEM || id >= CTID_BAD) return;
        CtItem it = {}; it.weapon = -1;
        AcquireSRWLockShared(&g_ctp.lock);
        if (id - CTID_ITEM < g_ctp.list.n) it = g_ctp.list.it[id - CTID_ITEM];
        ReleaseSRWLockShared(&g_ctp.lock);
        if (it.weapon < 0) return;
        if (!side) { if (CtpCannot(k)) return; CtpOrder(CTO_PLAY, it.file, ""); n3pk_close_menu(k); return; }
        if (side > 0) { g_ctpOne = it; n3pk_push(k, CTPG_ONE); }
        return;
    }
    if (page == CTPG_PASTE) {
        if (side) return;
        if (id == CTID_KEEP) { AcquireSRWLockExclusive(&g_ctp.lock); g_ctp.give = g_ctpNew; ReleaseSRWLockExclusive(&g_ctp.lock); CtpOrder(CTO_PASTE, "", ""); }
        n3pk_pop(k);
        return;
    }
    if (page == CTPG_ONE) {
        if (side) return;
        if (id == CTID_COPY) CtpOrder(CTO_COPY, g_ctpOne.file, "");
        if (id == CTID_PLAY && !CtpCannot(k)) { CtpOrder(CTO_PLAY, g_ctpOne.file, ""); n3pk_close_menu(k); }
        if ((id == CTID_SHOW || id == CTID_SHOWME) && !CtpCannot(k)) { CtpOrder(id == CTID_SHOW ? CTO_SHOW : CTO_SHOWME, g_ctpOne.file, ""); n3pk_close_menu(k); }
        if (id == CTID_RENAME) { snprintf(g_ctpName, sizeof g_ctpName, "%s", g_ctpOne.title); g_ctpLetter = 0; n3pk_push(k, CTPG_NAME); }
        if (id == CTID_DELETE) { if (!g_ctpSure) { g_ctpSure = 1; return; } g_ctpSure = 0; CtpOrder(CTO_DELETE, g_ctpOne.file, ""); n3pk_pop(k); n3pk_toast(k, CTPG_YELLOW, "Deleted: %s", g_ctpOne.title); }
        return;
    }
    const int n = (int)strlen(g_ctpName), abc = (int)sizeof k_ctpg_abc - 1;
    if (id == CTID_LETTER && side) g_ctpLetter = (g_ctpLetter + side + abc) % abc;
    if (id == CTID_LETTER && !side) { if (n < CT_TITLE - 1) { g_ctpName[n] = k_ctpg_abc[g_ctpLetter]; g_ctpName[n + 1] = 0; } else n3pk_toast(k, CTPG_YELLOW, "The name is full."); }
    if (id == CTID_ERASE && !side && n) g_ctpName[n - 1] = 0;
    if (id == CTID_SAVE && !side) {
        if (!n || g_ctpName[0] == ' ') { n3pk_toast(k, CTPG_YELLOW, "A name starts with a letter."); return; }
        CtpOrder(CTO_RENAME, g_ctpOne.file, g_ctpName);
        n3pk_pop(k); n3pk_pop(k);
    }
}
static const char* CtpHelp(N3Pk*, int page, int id) {
    if (page == CTPG_NAME) return id == CTID_LETTER ? "Left / Right picks a letter, A adds it. The file gets the same name." : "The file gets the same name.";
    if (id == CTID_WEAPON) return "Left / Right shows the trials of another weapon. A: back to the weapon in your hand.";
    if (id == CTID_RECORD) return "Closes the menu. Do your combo; it saves itself after 4 seconds of rest, or with the key. Then it is in the list above.";
    if (id == CTID_SHOW) return "Closes the menu. A see-through ghost of you does the trial in front of you. The first time your own character may do it instead. Any button stops it.";
    if (id == CTID_SHOWME) return "Closes the menu. Your own character does the trial once with the right timing and goes back. Any button stops it.";
    if (id == CTID_COPY) return "Puts this trial on the clipboard as a short text. Paste it in a chat (Ctrl + V). The ghost is not in it; to share that too, send the files from Mods\\ComboTrials\\trials.";
    if (id == CTID_PASTE) return "Copy a trial code first (Ctrl + C), it starts with N3CT. You see what it is before it is saved.";
    if (id == CTID_KEEP) return "Adds it to your trials and changes none of them. You can save it even if you lack the weapon or a skill; the mod cannot see which skills you have.";
    if (id == CTID_CANCEL) return "Goes back. Nothing is saved.";
    if (id >= CTID_BAD) return "This file is not used. The text on the right says why.";
    if (id >= CTID_ITEM) return "A: play it. Right: show it, copy its code, rename or delete. To share it: Right, then Copy code.";
    return nullptr;
}
static const N3PkDef kCtpDef = {CtpRows, CtpAct, CtpHelp, CTPG_ROOT};
N3PK_PROVIDER(CtPages, g_ctpKit, "ComboTrials", "Play a trial")

static int CtPagesPublish(const Nioh3CoreApi* api) {
    if (InterlockedExchange(&g_ctp.inited, 1)) return 1;
    g_ctp.weapon = -1;
    n3pk_init(&g_ctpKit, &kCtpDef);
    return NIOH3_CORE_HAS_V4(api) && api->svc_publish ? api->svc_publish("page.ComboTrials", N3PAGES_VERSION, &CtPages_provider, (uint32_t)sizeof CtPages_provider, "ComboTrials") : 0;
}
static bool CtPagesOrder(CtOrder* o) {
    AcquireSRWLockExclusive(&g_ctp.lock); *o = g_ctp.order; g_ctp.order.what = CTO_NONE; ReleaseSRWLockExclusive(&g_ctp.lock);
    return o->what != CTO_NONE;
}
static void CtPagesSay(uint32_t color, const char* text, int weapon) {  // the answer to an order; weapon >= 0: the page shows its trials now
    AcquireSRWLockExclusive(&g_ctpKit.lock);
    n3pk_toast(&g_ctpKit, color, "%s", text);
    if (weapon >= 0) { g_ctpShow = weapon; g_ctpAuto = 0; }
    ReleaseSRWLockExclusive(&g_ctpKit.lock);
}
static void CtPagesList(const CtList* l) {  // a new generation: what the player pressed on the old list is not done to the new one
    AcquireSRWLockExclusive(&g_ctpKit.lock);
    AcquireSRWLockExclusive(&g_ctp.lock); g_ctp.list = *l; ReleaseSRWLockExclusive(&g_ctp.lock);
    ++g_ctpKit.gen;
    ReleaseSRWLockExclusive(&g_ctpKit.lock);
}

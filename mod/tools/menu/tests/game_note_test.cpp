// game_note_test.cpp - the menu's note about the game's version (menu/game_note.h) with Engine Fix there, older, and missing.
#include <cstdio>
#include <cstring>
#include "../menu/game_note.h"

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

static int32_t Note(char* out, int32_t cap) { return snprintf(out, (size_t)cap, "game is newer") > 0; }
static char g_said[N3EFST_NOTE_MAX];
static void Say(const char* t) { snprintf(g_said, sizeof g_said, "%s", t); }
static const char* Take(const N3EfStatus* st) {
    Say("old");
    gamenote::Take(st, Say);
    return g_said;
}

int main() {
    CHECK(!*Take(nullptr));  // no Engine Fix
    N3EfStatus st = {N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)};
    st.game_note = Note;
    CHECK(!strcmp(Take(&st), "game is newer"));
    st.game_note = nullptr;
    CHECK(!*Take(&st));
    st.game_note = Note;
    st.hdr.version = 1;  // an older Engine Fix, without the note
    st.hdr.size = (uint32_t)offsetof(N3EfStatus, game_note);
    CHECK(!*Take(&st));
    st.hdr.version = 2;  // says 2, is too short
    CHECK(!*Take(&st));
    printf("game_note_test: %s\n", g_bad ? "FAILED" : "ALL PASSED");
    return g_bad != 0;
}

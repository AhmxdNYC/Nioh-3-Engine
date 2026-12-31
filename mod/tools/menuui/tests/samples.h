// samples.h - sample menu views for the renderer and the tests (no game data: labels made up from the approved mock).
#ifndef MU_SAMPLES_H
#define MU_SAMPLES_H
#include <stdio.h>
#include <string.h>
#include "../../../shared/abi/menuui_abi.h"
#define COUNT(a) ((int32_t)(sizeof(a) / sizeof((a)[0])))
enum { S = N3MU_F_SELECTED, C = N3MU_F_CHILD, D = N3MU_F_DISABLED, X = N3MU_F_CHANGED, O = N3MU_F_DIM };

static const N3MenuTab kTabsMods[] = {{1, S, 0, "Mods", 0}, {2, 0, 0, "Optimize", 0}, {3, 0, 0, "QoL & Visuals", 0}, {4, 0, 0, "HUD & Meters", 0},
    {5, 0, 0, "Outfits", 0}, {6, 0, 0, "Combat & Gameplay", 0}, {7, 0, 0, "Boss Rush", 0}, {8, 0, 1, "Hotkeys", 0}, {9, 0, 0, "Menu", 0}, {10, 0, 0, "Report & Notes", 0}};
static const N3MenuTab kTabsCam[] = {{1, 0, 0, "Mods", 0}, {2, 0, 0, "Optimize", 0}, {3, S, 0, "QoL & Visuals", 0}, {31, S | C, 0, "Camera", 0},
    {32, C, 0, "Weather & Sky", 0}, {33, C, 0, "Color Filter", 0}, {34, C, 0, "Game HUD", 0}, {35, C, 0, "QoL", 0}, {36, C, 0, "Particles", 0},
    {4, 0, 0, "HUD & Meters", 0}, {5, 0, 0, "Outfits", "12"}, {6, 0, 0, "Combat & Gameplay", 0}, {7, 0, 0, "Boss Rush", 0}, {8, 0, 1, "Hotkeys", 0}, {9, 0, 0, "Menu", 0},
    {10, 0, 0, "Report & Notes", "2"}};
static const N3MenuHint kHints[] = {{"A", "Select"}, {"B", "Back"}, {"LB / RB", "Switch tab"}, {"\xE2\x97\x82 \xE2\x96\xB8", "Change"}, {"Y", "Close"}};

static const N3MenuRow kMods[] = {
    {100, N3MU_ROW_GROUP, S, 1, 0, 0, "Engine Fix Side Mods", "17/23 active", "1 warning", 0},
    {101, N3MU_ROW_SWITCH, C, 1, 0, 0, "Camera Customization", 0, 0, 0}, {102, N3MU_ROW_SWITCH, C, 1, 0, 0, "Color Filters & Look", 0, 0, 0},
    {103, N3MU_ROW_SWITCH, C, 1, 0, 0, "Weather & Time of Day", 0, 0, 0}, {104, N3MU_ROW_SWITCH, C | O, 0, 0, 0, "Particle Reducer", 0, 0, 0},
    {105, N3MU_ROW_SWITCH, C | O, 0, 0, 0, "Clean HUD / Hide Game HUD", 0, 0, 0},
    {106, N3MU_ROW_GROUP, 0, 0, 0, 0, "Nioh 3 Engine Fix", "5/5 active", 0, 0}, {107, N3MU_ROW_GROUP, 0, 0, 0, 0, "Modded Outfits", "6/7 active", "2 warnings", 0},
    {108, N3MU_ROW_GROUP, 0, 0, 0, 0, "Other mods", "4/4 active", "3 warnings", 0}};
static const N3MenuRow kCam[] = {
    {200, N3MU_ROW_SLIDER, S | X, 0, 0.7f, 0.5f, "Left / right", "+100", 0, 0}, {201, N3MU_ROW_SLIDER, X, 0, 0.58f, 0.5f, "Down / up", "+40", 0, 0},
    {202, N3MU_ROW_SLIDER, 0, 0, 0.5f, 0.5f, "Distance", "0", 0, 0}, {203, N3MU_ROW_SLIDER, 0, 0, 0.5f, 0.5f, "Lens", "0", 0, 0},
    {204, N3MU_ROW_SWITCH, 0, 1, 0, 0, "Camera effects", 0, 0, 0}, {205, N3MU_ROW_ACTION, 0, 0, 0, 0, "Return to default camera", "Reset", 0, 0}};
#define JP "\xE9\x8E\xA7\xE6\xAD\xA6\xE8\x80\x85\xE3\x81\xAE\xE9\x96\x83\xE5\x85\x89 \xE8\xA1\xA3\xE8\xA3\x85\xE3\x83\x91\xE3\x83\x83\xE3\x82\xAF"
static const N3MenuRow kLong[] = {
    {300, N3MU_ROW_HEADER, 0, 0, 0, 0, "Everything a row can be", "8 kinds", 0, 0},
    {301, N3MU_ROW_INFO, 0, 0, 0, 0, "This page shows long text. An information row wraps over as many lines as it needs, so nothing is cut off on a small screen or with larger text.", 0, 0, 0},
    {302, N3MU_ROW_INFO, 0, 0, 0, 0, "Game version", "2.02", 0, 0},
    {303, N3MU_ROW_CHOICE, X, 0, 0, 0, "Style names", "Devil May Cry", 0, "Pick the words shown while a combo is running."},
    {304, N3MU_ROW_CHOICE, D, 0, 0, 0, "Frame generation", "Off", 0, "Needs a restart of the game."},
    {305, N3MU_ROW_KEY, 0, 0, 0, 0, "Open the menu", "LB + RB", 0, 0}, {306, N3MU_ROW_KEY, X, 0, 0, 0, "Take a picture", "Ctrl + Shift + F7", 0, 0},
    {307, N3MU_ROW_KEY, 0, 0, 0, 0, "Retry the fight", "Not set", 0, 0},
    {308, N3MU_ROW_HEADER, 0, 0, 0, 0, "Names from players", 0, 0, 0},
    {309, N3MU_ROW_SWITCH, S, 1, 0, 0, JP, 0, "2 files clash", "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4, \xE4\xB8\xAD\xE6\x96\x87, \xCE\x95\xCE\xBB\xCE\xBB\xCE\xAC\xCE\xB4\xCE\xB1"},
    {310, N3MU_ROW_SWITCH, 0, 0, 0, 0, "A mod with a very long name that somebody typed without ever thinking about menus and their width", 0, 0, 0},
    {311, N3MU_ROW_SWITCH, D, 1, 0, 0, "Locked on by another mod", "Boss Rush", 0, 0},
    {312, N3MU_ROW_SLIDER, D, 0, 0.3f, 0, "Smoothing", "30 %", 0, 0}, {313, N3MU_ROW_SLIDER, 0, 0, 0.8f, 0, "Meter size", "80 %", 0, "How large the meters are on screen."},
    {314, N3MU_ROW_ACTION, 0, 0, 0, 0, "Open the reports folder", "Open", 0, 0}, {315, N3MU_ROW_ACTION, O, 0, 0, 0, "Old saves", "3 found", 0, 0},
    {316, N3MU_ROW_GROUP, 0, 0, 0, 0, "Last group", "0/2 active", 0, "Nothing in here is on."}, {317, N3MU_ROW_ACTION, 0, 0, 0, 0, "The last row", "End", 0, 0}};
static const N3MenuRow kBtn[] = {{400, N3MU_ROW_ACTION, 0, 0, 0, 0, "Cancel", 0, 0, 0}, {401, N3MU_ROW_ACTION, S, 0, 0, 0, "Send report", 0, 0, 0}};
static const N3MenuDialog kDialog = {"Send a report", "Tell us what happened. The log files go with it, your saves do not.",
    "The camera jumps to the side after the second phase starts", 24, kBtn, 2, 0, 0, 0};
static const N3MenuKey kKeys[] = {{0, 0, 1, "q"}, {1, S, 1, "w"}, {2, 0, 1, "e"}, {3, 0, 1, "r"}, {4, 0, 1, "t"}, {5, 0, 1, "y"}, {6, 0, 1, "u"}, {7, 0, 1, "i"}, {8, 0, 1, "o"},
    {9, 0, 1, "p"}, {40, X, 2, "Caps"}, {42, 0, 5, "Space"}, {47, 0, 2, "Del"}, {49, 0, 1, "Done"}};
static const N3MenuDialog kDialogKeys = {"Send a report", "Tell us what happened.", "The camera jumps", 16, kBtn, 2, kKeys, COUNT(kKeys), 10};

static N3MenuView Base16x9(int w, int h, float text) {
    N3MenuView v;
    memset(&v, 0, sizeof v);
    v.size = sizeof v;
    v.screen_w = w; v.screen_h = h;
    v.w = (int)((float)h * 1080 / 1125 + 0.5f); v.h = h;
    if (v.w > w) v.w = w;
    v.x = w - v.w;
    v.scale = (float)h / 1080 * text;
    v.mouse_x = v.mouse_y = -1;
    v.title = "Nioh 3 Mod Menu";
    v.status = "Changes save by themselves";
    v.hints = kHints; v.hint_count = COUNT(kHints);
    return v;
}
static N3MenuView ModsView(int w, int h, float text) {
    N3MenuView v = Base16x9(w, h, text);
    v.page_title = "Mods"; v.page_note = "32 of 39 active";
    v.tabs = kTabsMods; v.tab_count = COUNT(kTabsMods); v.rows = kMods; v.row_count = COUNT(kMods);
    v.help_title = "Engine Fix Side Mods"; v.help_text = "Optional extras for looks, meters and fights. Press A to open or close the group.";
    return v;
}
static N3MenuView CamView(int w, int h, float text) {
    N3MenuView v = Base16x9(w, h, text);
    v.page_title = "Camera"; v.page_note = "Move the camera while you watch the game";
    v.tabs = kTabsCam; v.tab_count = COUNT(kTabsCam); v.rows = kCam; v.row_count = COUNT(kCam);
    v.help_title = "Left / right"; v.help_text = "Slides the camera to one side of your character. Press A to put it back to 0.";
    return v;
}
static N3MenuView LongView(int w, int h, float text) {
    N3MenuView v = CamView(w, h, text);
    v.page_title = "Long page"; v.page_note = "Every kind of row, long names and other alphabets";
    v.rows = kLong; v.row_count = COUNT(kLong);
    v.help_title = JP;
    v.help_text = "Help text wraps too. This one is long on purpose: it goes on for a while, so you can see that the box grows with it and that the list above gives up the room it needs, without covering a row.";
    v.toast = "Saved";
    return v;
}

// ---- v4 topbar card-deck sample matching the Nioh gold-card accordion mockup
static const N3MenuTab kTopTabs[] = {
    {1, S, 0, "Mods", "32"},
    {2, 0, 0, "Overlays", "6"},
    {3, 0, 0, "Combat & Gameplay", "8"},
    {4, 0, 0, "Modes", "6"}
};
static const uint8_t kTopTabIcons[] = {N3MU_IC_CUBE, N3MU_IC_CUBE, N3MU_IC_SWORDS, N3MU_IC_GRID};
static const N3MenuHint kTopHints[] = {
    {"A", "Toggle"}, {"B", "Back"}, {"X", "Expand / Collapse"}, {"Y", "Reset"}, {"LB / RB", "Switch Tab"}, {"MENU", "Help"}
};
static const N3MenuRow kTopRows[] = {
    {501, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW | N3MU_F_GROUP_ON, 0, 0, 0, "Style Meter", 0, 0, "Adjusts style meter behavior."},
    {502, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW, 0, 0, 0, "Combat Flow", 0, 0, "Tweaks combat timing and flow."},
    {503, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW, 0, 0, 0, "Heavier Movement", 0, 0, "Adds more weight to movement."},
    {504, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_SELECTED | N3MU_F_GROUP_SW | N3MU_F_GROUP_ON, 1, 0, 0, "Boss Rush", "(1.7.0)", 0, "Fight bosses in sequence."},
    {505, N3MU_ROW_CHOICE, C, 0, 0, 0, "Sequence", "All Bosses", 0, 0},
    {506, N3MU_ROW_SWITCH, C, 1, 0, 0, "Rest at Checkpoint", 0, 0, 0},
    {507, N3MU_ROW_CHOICE, C, 0, 0, 0, "Boss Order", "Default", 0, 0},
    {508, N3MU_ROW_CHOICE, C, 0, 0, 0, "Rewards", "Standard", 0, 0},
    {509, N3MU_ROW_SLIDER, C, 0, 0.49f, 0.0f, "Health Scale", "1.00\xC3\x97", 0, 0},
    {510, N3MU_ROW_SLIDER, C, 0, 0.49f, 0.0f, "Damage Scale", "1.00\xC3\x97", 0, 0},
    {511, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW | N3MU_F_GROUP_ON, 0, 0, 0, "Level Cap", 0, 0, "Remove or adjust the level cap."},
    {512, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW, 0, 0, 0, "Camera Customization", 0, 0, "Adjust field of view and camera offset."},
    {513, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW | N3MU_F_GROUP_ON, 0, 0, 0, "Clean HUD", 0, 0, "Hide cluttered HUD elements during combat."},
    {514, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW, 0, 0, 0, "Weather & Sky", 0, 0, "Override lighting, weather, and time of day."},
    {515, N3MU_ROW_GROUP, N3MU_F_CARD | N3MU_F_GROUP_SW | N3MU_F_GROUP_ON, 0, 0, 0, "Enemy Aggression", 0, 0, "Tune enemy attack frequency and recovery."}
};
static const uint8_t kTopRowIcons[] = {
    N3MU_IC_PEN, N3MU_IC_SWORDS, N3MU_IC_BOOT, N3MU_IC_ONI,
    0, 0, 0, 0, 0, 0,
    N3MU_IC_BARS, N3MU_IC_CAMERA, N3MU_IC_EYE, N3MU_IC_SPARK, N3MU_IC_SHIELD
};
static const N3MenuBar kTopBar = {
    NULL, "Search mods...", -1, 0, 0, N3MU_BAR_SEARCH | N3MU_BAR_FILTERS,
    "Fight bosses in sequence.", "6 / 32 active"
};
static N3MenuView TopbarMockView(int w, int h, float text) {
    N3MenuView v;
    memset(&v, 0, sizeof v);
    v.size = sizeof v;
    v.screen_w = w; v.screen_h = h;
    v.w = (int)((float)h * 1.18f + 0.5f); v.h = h;
    if (v.w > w) v.w = w;
    v.x = (w - v.w) / 2;
    v.scale = (float)h / 1080 * text;
    v.mouse_x = v.mouse_y = -1;
    v.title = "Mod Menu";
    v.status = NULL;
    v.page_title = "Mods";
    v.tabs = kTopTabs; v.tab_count = COUNT(kTopTabs);
    v.rows = kTopRows; v.row_count = COUNT(kTopRows);
    v.help_title = "Boss Rush  (1.7.0)";
    v.help_text = "Runs a custom sequence of boss fights with optional scaling and rewards.";
    v.hints = kTopHints; v.hint_count = COUNT(kTopHints);
    v.layout_flags = N3MU_LAY_TOPBAR;
    v.bar = &kTopBar;
    v.tab_icons = kTopTabIcons;
    v.row_icons = kTopRowIcons;
    return v;
}
#endif

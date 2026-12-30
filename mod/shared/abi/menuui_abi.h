// menuui_abi.h - the MenuUi tool (mod/tools/menuui): paints the in-game mod menu (Mod Forge style) into a BGRA picture.
// The menu's owner (Menu & Overlay) describes ONE frame of the menu as a N3MenuView; the tool turns it into pixels and says where
// everything landed (hit boxes for the mouse). The tool knows no mod, no page and no setting, and never touches the game or D3D.
// The owner shows the picture through its overlay. No tool = the owner draws its plain text menu.
// Strings are UTF-8 and owned by the caller for the duration of the call. Rules for changes: shared/abi/n3svc.h.
#ifndef N3_MENUUI_ABI_H
#define N3_MENUUI_ABI_H
#include "n3svc.h"

#define N3_MENUUI_SVC "menuui"
#define N3_MENUUI_VERSION 5

// what a row looks like
enum {
    N3MU_ROW_ACTION = 0,   // label, value text on the right ("Reset", "Open")
    N3MU_ROW_SWITCH = 1,   // on / off: `on`
    N3MU_ROW_SLIDER = 2,   // frac 0..1 with the value text; `origin` 0..1 = where the gold part starts (0.5 = centered at 0)
    N3MU_ROW_CHOICE = 3,   // < value > picked with left / right
    N3MU_ROW_INFO = 4,     // read-only text, value optional; wraps
    N3MU_ROW_HEADER = 5,   // section title inside a page (not selectable)
    N3MU_ROW_GROUP = 6,    // collapsible group: `on` = open, value = "17/23 active", warn = "1 warning"
    N3MU_ROW_KEY = 7       // a hotkey: value drawn as key caps ("F7", "LB + A")
};
enum {
    N3MU_F_SELECTED = 1,   // keyboard / pad focus
    N3MU_F_DISABLED = 2,   // cannot be changed now (dimmed)
    N3MU_F_CHANGED = 4,    // differs from its default
    N3MU_F_CHILD = 8,      // inside the open group above it
    N3MU_F_DIM = 16,       // off: dimmed label, still selectable
    N3MU_F_SWATCH = 32,    // a CHOICE row that picks a colour: `on` = 0x00RRGGBB. A tool that does not know it draws the row without
    N3MU_F_GROUP_SW = 64,   // a GROUP row also shows a clickable pill switch on the right (N3MU_HIT_GROUP_SW)
    N3MU_F_GROUP_ON = 128,  // the GROUP pill switch state (1 = on, 0 = off)
    N3MU_F_CARD = 256,      // v4 topbar: render row as an accordion mod card header
    N3MU_F_CARD_NO_EXP = 512, // v4 topbar: card cannot be expanded (hides chevron)
    N3MU_F_SUBPAGE = 1024,  // v4 topbar: card opens a subpage on activate
    N3MU_F_ADVANCED = 2048  // v4 topbar: advanced setting / section marker
};
enum {
    N3MU_LAY_TOPBAR = 1     // v4: horizontal category pill tabs + search/filter toolbar + accordion cards
};
enum {
    N3MU_BAR_SEARCH = 1,       // show search input box
    N3MU_BAR_FILTERS = 2,      // show All/Active/Inactive + filter/sort buttons
    N3MU_BAR_SEARCH_FOCUS = 4  // search input box has focus (gold highlight + caret)
};
enum {
    N3MU_IC_NONE = 0,
    N3MU_IC_CUBE = 1,
    N3MU_IC_SWORDS = 2,
    N3MU_IC_GRID = 3,
    N3MU_IC_PEN = 4,
    N3MU_IC_BOOT = 5,
    N3MU_IC_ONI = 6,
    N3MU_IC_BARS = 7,
    N3MU_IC_SLIDERS = 8,
    N3MU_IC_EYE = 9,
    N3MU_IC_KEY = 10,
    N3MU_IC_GEAR = 11,
    N3MU_IC_SHIELD = 12,
    N3MU_IC_SEARCH = 13,
    N3MU_IC_FILTER = 14,
    N3MU_IC_SORT = 15,
    N3MU_IC_INFO = 16,
    N3MU_IC_MENU = 17,
    N3MU_IC_EMBLEM = 18,
    N3MU_IC_SPARK = 19,
    N3MU_IC_CAMERA = 20,
    N3MU_IC_COUNT
};
typedef struct N3MenuBar {
    const char* search;         // current search text, may be NULL
    const char* placeholder;    // placeholder when search is empty, may be NULL
    int32_t search_caret;       // byte offset in search, -1 = no caret
    int32_t filter;             // 0 = All, 1 = Active, 2 = Inactive
    int32_t sort_mode;          // 0 = Default, >0 = active sort mode
    uint32_t flags;             // N3MU_BAR_* (bit0=show_search, bit1=show_filters, bit2=search_focused)
    const char* help_sub;       // secondary subtitle under help_title in the 2-column info card
    const char* active_text;    // top-right summary text, e.g. "6 / 32 active"
} N3MenuBar;
typedef struct N3MenuRow {
    int32_t id;            // the owner's id, comes back in hit boxes
    int32_t kind;          // N3MU_ROW_*
    uint32_t flags;        // N3MU_F_*
    int32_t on;            // SWITCH, GROUP; the colour with N3MU_F_SWATCH
    float frac, origin;
    const char* label;
    const char* value;     // may be NULL
    const char* warn;      // gold pill text, may be NULL
    const char* note;      // small grey text under the label, may be NULL
} N3MenuRow;
typedef struct N3MenuTab {
    int32_t id;
    uint32_t flags;        // N3MU_F_SELECTED = the open tab, N3MU_F_CHILD = a page of the open tab
    int32_t gap;           // 1 = a divider line above it (Hotkeys / Menu / Report block)
    const char* label;
    const char* badge;     // small count, may be NULL
} N3MenuTab;
typedef struct N3MenuHint { const char* keys; const char* text; } N3MenuHint;  // "A" "Select"; "LB / RB" "Switch tab"
typedef struct N3MenuKey {      // one key of an on-screen keyboard
    int32_t id;            // comes back in N3MU_HIT_KEY
    uint32_t flags;        // N3MU_F_SELECTED = the controller is on it, N3MU_F_CHANGED = held on (Caps), N3MU_F_DISABLED
    int32_t span;          // columns it takes (1 = a letter)
    const char* label;
} N3MenuKey;
typedef struct N3MenuDialog {   // on top of the page: confirm, key capture, report text box
    const char* title;
    const char* text;
    const char* input;     // NULL = no text box; else its current text
    int32_t caret;         // byte offset in input, -1 = no caret
    const N3MenuRow* buttons;
    int32_t button_count;
    const N3MenuKey* keys; int32_t key_count;   // an on-screen keyboard between the input and the buttons, NULL = none
    int32_t key_cols;                           // columns of one line of keys; keys fill the lines in order
} N3MenuDialog;
typedef struct N3MenuView {
    uint32_t size;         // sizeof(N3MenuView) of the caller
    int32_t screen_w, screen_h;   // back buffer
    int32_t x, y, w, h;           // the panel on screen, pixels
    float scale;                  // 1 = 1080p; text size setting included
    float scroll;                 // first visible row, in rows; the tool clamps it and returns the used one.
                                  // A newly selected row is scrolled into view: pass the returned value next time
    float mouse_x, mouse_y;       // on screen, -1 = no mouse (hover look)
    const char* title;            // "Nioh 3 Mod Menu"
    const char* status;           // top right, may be NULL
    const char* page_title;
    const char* page_note;        // may be NULL
    const N3MenuTab* tabs;   int32_t tab_count;
    const N3MenuRow* rows;   int32_t row_count;
    const char* help_title;       // the box at the bottom explains the selected row; NULL = no box
    const char* help_text;
    const N3MenuHint* hints; int32_t hint_count;
    const char* toast;            // short message, may be NULL
    const N3MenuDialog* dialog;   // may be NULL
    // v4 fields (present when view->size >= sizeof(N3MenuView))
    uint32_t layout_flags;        // N3MU_LAY_* (0 = v3 sidebar)
    const N3MenuBar* bar;         // optional v4 toolbar / info-sub / active-count metadata
    const uint8_t* tab_icons;     // optional array of tab_count N3MU_IC_* IDs
    const uint8_t* row_icons;     // optional array of row_count N3MU_IC_* IDs
    const char* tab_prev_hint;    // left tab-switch cap label, NULL -> "LB"
    const char* tab_next_hint;    // right tab-switch cap label, NULL -> "RB"
    // v5 fields (present when view->size >= sizeof(N3MenuView))
    const char* sub_prev_hint;    // left sub-tab cap label, NULL -> "LT"
    const char* sub_next_hint;    // right sub-tab cap label, NULL -> "RT"
} N3MenuView;

enum { N3MU_HIT_TAB = 1, N3MU_HIT_ROW = 2, N3MU_HIT_LESS = 3, N3MU_HIT_MORE = 4, N3MU_HIT_SLIDER = 5, N3MU_HIT_SCROLL = 6,
       N3MU_HIT_BUTTON = 7,
       N3MU_HIT_KEY = 8,     // a key of the on-screen keyboard
       N3MU_HIT_THUMB = 9,   // the part of the scroll bar that is dragged, on top of N3MU_HIT_SCROLL (the whole bar)
       N3MU_HIT_GROUP_SW = 10, // the pill switch on the right of a GROUP row (toggles the whole group without expanding)
       N3MU_HIT_SEARCH = 11,   // v4 search box
       N3MU_HIT_FILTER = 12,   // v4 segmented filter pill (id: 0=All, 1=Active, 2=Inactive)
       N3MU_HIT_SORT = 13,     // v4 sort button
       N3MU_HIT_CAT_FILTER = 14, // v4 funnel/category filter button
       N3MU_HIT_TAB_PREV = 15, // v4 left bumper / prev-tab button
       N3MU_HIT_TAB_NEXT = 16, // v4 right bumper / next-tab button
       N3MU_HIT_CARD_EXP = 17, // v4 card expand/collapse chevron button
       N3MU_HIT_SUB_PREV = 18, // v5 left trigger / prev-sub-tab button
       N3MU_HIT_SUB_NEXT = 19 }; // v5 right trigger / next-sub-tab button
typedef struct N3MenuHit { int32_t what, id; float x, y, w, h; } N3MenuHit;   // screen pixels; later boxes are on top

typedef struct N3MenuPicture {
    uint32_t size;         // set by the caller: sizeof(N3MenuPicture)
    const void* bgra;      // premultiplied, valid until the next paint call
    int32_t w, h, stride;
    uint64_t generation;   // changes only when the pixels changed: upload again only then
    const N3MenuHit* hits; int32_t hit_count;
    float scroll;          // the scroll used after clamping
    int32_t rows_visible;  // whole rows that fit
    float scroll_max;      // the scroll with the end of the list in view, 0 = everything fits. The thumb moves over (bar - thumb) pixels for it
    int32_t dirty_y0, dirty_y1;   // lines [y0, y1) that this call changed; equal = none
    int32_t unfinished;    // 1 = some characters are boxes for now, their font is still being looked for: call again with the same view
} N3MenuPicture;

typedef struct N3MenuUiApi {
    N3SvcHeader hdr;
    // One thread at a time, never the present thread (the owner calls it from its own worker). 1 = `out` is filled in.
    // An unchanged view returns the last picture at once.
    int32_t (*paint)(const N3MenuView* view, N3MenuPicture* out);
} N3MenuUiApi;

N3_SVC_ASSERT_HDR(N3MenuUiApi);
#endif

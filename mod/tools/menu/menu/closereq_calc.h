// closereq_calc.h - a page that is not on screen may ask for the menu to close (N3PG_F_CLOSE_REQ, shared/abi/pages_abi.h): a save
// import that finishes after the player went to another tab. One request closes the menu once. Pure (tests/view_calc_test.cpp).
#pragma once

namespace closereq {

// One provider. The flag stays set until its page is opened again, so only its rise counts; what was already set when the menu
// opened, and a request the page made while it was on screen, are old.
struct Watch {
    bool known = false, was = false;
    void MenuOpened() { known = false; }
    void Shown(bool flag) { known = true; was = flag; }  // on screen: the page host acts on it
    // off screen: true = close the menu now. `jump` = the page asked for another tab with it (N3PG_F_GOTO), not for a closed menu.
    bool Hidden(bool flag, bool jump) {
        const bool rise = known && flag && !was;
        known = true;
        was = flag;
        return rise && !jump;
    }
};

}  // namespace closereq

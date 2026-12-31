// page_script.h - one walk through the Saves page. page_before.txt is what Engine Fix's own page showed for it before the move;
// page_test.cpp plays it on the new page. P has Open(), Key(dir: 0 = A, -1 = Left, 1 = Right), Down(n) and Show(title).
#pragma once
#include "fake_savefiles.h"
template <class P> void PlayPageScript(P& p) {
    using namespace savefiles;
    p.Open();            p.Show("opened");
    p.Key(0);            p.Show("first press on a backup");
    p.Key(-1);           p.Show("left on a save");
    p.Down(1); p.Key(0); p.Show("press on the save in use");
    p.Down(1); p.Key(0); p.Key(0); p.Show("second press imports");
    fPending = fLive = true; fProgress = 40; fStage = "Step 1/3: copying the save in (Yoritomo Practice)"; fNote = "Importing Yoritomo Practice at the title...";
    p.Show("import runs");
    fPending = fLive = false; fProgress = 85; fStage = "Step 3/3: reloading the title with your save"; fNote = "Imported; title reloading with the newest save.";
    p.Open();            p.Show("title reloads");
    fProgress = -1;
    p.Down(3); p.Key(0); p.Show("first press on Back up");
    p.Key(1);            p.Show("right takes it back");
    p.Key(0); p.Key(0);  p.Show("second press backs up");
    fPending = true; fNote = "Backing up your saves as Backup-20261221-111213-456...";
    p.Show("backup runs");
    p.Key(0);            p.Show("cancelled");
    p.Open(); p.Down(4); p.Key(0); p.Show("refresh");
    p.Down(1); p.Key(0); p.Show("open folder");
    fLiveOk = false;
    p.Open(); p.Key(0); p.Key(0); p.Show("Selected save");
    p.Key(0);            p.Show("first press on Switch after Quit");
    p.Key(0);            p.Show("second press queues the switch");
    p.Down(1);           p.Show("Back row");
    fPending = true; fNative = false; fNote = "Switch queued: Backup-20261221-101112-123.";
    p.Open();            p.Show("waits for the game to close");
    fPending = false; fNative = true; fLiveOk = true;
    fNote = "Refused; nothing overwritten: Refused with a reason that is a good deal longer than one line of the help text, because the save library names the file, the folder and what it expected to find in there instead";
    p.Open();            p.Show("long result");
}

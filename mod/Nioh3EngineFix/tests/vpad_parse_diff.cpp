// differential driver for the vpad::Parse split (cx-pc #161012): fixed + random command lines through vpad::Parse, prints every
// Cmd field. Build twice (cl, -I base src vs -I split src; run_split_diff_161012.py); the outputs must be byte-identical.
#include "vpad_core.h"
#include <cstdio>
#include <random>
#include <string>

static void Dump(const char* line) {
    const vpad::Cmd c = vpad::Parse(line);
    printf("[%s] op%d m%04x s%d x%.17g y%.17g ms%d dik%u v%d k[%s] t[%s] pad %04x %u %u %d %d %d %d\n", line ? line : "(null)", (int)c.op,
           c.mask, (int)c.side, c.x, c.y, c.ms, c.dik, c.value, c.key, c.text, c.pad.buttons, c.pad.lt, c.pad.rt, c.pad.lx, c.pad.ly,
           c.pad.rx, c.pad.ry);
}

int main() {
    static const char* fixed[] = {
        "", "   ", "\t\r\n", "ping", "PING", "help", "state", "arm", "disarm", "realpads", "realpads on", "realpads OFF", "realpads x",
        "realpads on off", "log", "log hello world", "  log   spaced\ttext\rwith\nbreaks", "LOG x", "logx y", "pad", "pad 0x1000 0 0 0 0 0 0",
        "pad 1000 255 255 32767 -32768 1 -1", "pad 0x 0 0 0 0 0 0", "pad 10000 0 0 0 0 0 0", "pad zz 0 0 0 0 0 0", "pad 1 256 0 0 0 0 0",
        "pad 1 0 -1 0 0 0 0", "pad 1 0 0 32768 0 0 0", "pad 1 0 0 0 0 0 1.5", "pad 1 0 0 0 0 0", "pad 0X00ff 1 2 3 4 5 6", "pad 0xFFFF 0 0 0 0 0 0", "pad FFFF 1 1 1 1 1 1", "pad 0x10000 0 0 0 0 0 0", "wait",
        "wait 100", "wait 100ms", "wait 60000", "wait 60001", "wait -1", "wait 5MS", "wait ms", "wait 1 2", "press", "press A",
        "press A+B 250", "press A 250ms", "press A x", "press A 1 2", "press Q", "press A+", "press +A", "hold LB+RB", "hold LB 5",
        "release all", "release ALL x", "release X", "release x y", "stick", "stick L 0.5 -0.5", "stick right 1 1 300", "stick R 1.1 0",
        "stick M 0 0", "stick L a 0", "stick L 0 0 bad", "stick L 0 0 1 2", "trigger", "trigger L 1", "trigger RT 255 10", "trigger LT 256",
        "trigger L -1", "trigger X 1", "trigger R 0.5 bad", "key", "key ESC", "key enter 50", "key 0x1C", "key 0x100", "key 0x0", "key nope",
        "key F12 1 2", "key A 70000", "menu", "menu get", "menu get Foo", "menu get Foo bar", "menu set Foo 1", "menu set Foo on",
        "menu set Foo TRUE", "menu set Foo off", "menu set Foo false", "menu set Foo x", "menu set HideHudIds 1,2,3", "menu set hidehudids none",
        "menu set Foo", "menu bogus", "bogus", "PRESS a", "a b c d e f g h i j k l m n o p",
    };
    for (const char* l : fixed) Dump(l);
    Dump(nullptr);
    std::string longId = "menu set HideHudIds " + std::string(199, '1');
    Dump(longId.c_str());
    longId += "1";
    Dump(longId.c_str());
    std::string longKey = "menu get " + std::string(80, 'K');
    Dump(longKey.c_str());
    std::string longLog = "log " + std::string(600, 'z');
    Dump(longLog.c_str());
    static const char* words[] = {"ping", "help", "state", "arm", "disarm", "realpads", "log", "pad", "wait", "press", "hold",
                                  "release", "stick", "trigger", "key", "menu", "on", "off", "all", "get", "set", "L", "R", "LT",
                                  "RT", "left", "right", "A", "B+X", "LB+RB+Y", "CROSS", "x", "0", "1", "-1", "0.5", "-0.5", "1.5",
                                  "255", "256", "100", "100ms", "60000", "60001", "0x1C", "0xFF", "ESC", "F5", "HideHudIds", "true",
                                  "false", "32767", "-32768", "abc", "+", ""};
    const int nw = sizeof(words) / sizeof(words[0]);
    for (int seed = 1; seed <= 200000; ++seed) {
        std::mt19937 r(seed);
        std::string l;
        const int n = (int)(r() % 10);
        static const char* seps[] = {" ", "  ", "\t", " \r", "\n "};
        if (r() % 5 == 0) l += seps[r() % 5];
        for (int i = 0; i < n; ++i) {
            if (i) l += seps[r() % 5];
            l += (i == 0 && r() % 4) ? words[r() % 16] : words[r() % nw];
        }
        Dump(l.c_str());
    }
    return 0;
}

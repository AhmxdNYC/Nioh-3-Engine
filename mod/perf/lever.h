// lever.h - the shape every EngineFix render/perf lever shares (rewrite M5 F2).
//   * StartInfo: each lever's start parameters begin with lever::Base {log, iniPath} (dllmain's Log, Nioh3EngineFix.ini).
//   * Live tuning: a lever that takes LiveCtl "Tuning.<key>" values exposes a lever::TuningFn; dllmain asks them in one
//     table (kLeverTuning) instead of a hand-written if-chain, so a new lever is one table row.
//   * 30 s status: a lever with a status line exposes it as a lever::StatusRow (dllmain kLeverStats, same order and
//     format as before), instead of one hand-written block per lever in the stats thread.
#pragma once
#include <cstddef>

namespace lever {

using LogFn = void (*)(const char* fmt, ...);

struct Base {
    LogFn log = nullptr;               // dllmain's Log
    const wchar_t* iniPath = nullptr;  // Nioh3EngineFix.ini (the lever's sections are named in its header)
};

// true = the key is this lever's (reply says what was applied or why not); false = not this lever's key or refused.
using TuningFn = bool (*)(const char* key, const char* val, char* reply, size_t n);

// One 30 s stats line: line() fills buf (empty = nothing to say), dllmain logs it with fmt ("stats/s %s", ...).
// cap = the buffer size the line is written with (its truncation length).
struct StatusRow {
    const char* fmt;
    unsigned cap;
    void (*line)(char* buf, unsigned n);
};

}  // namespace lever

// heartbeat.h - freeze heartbeat ([Debug] Heartbeat, default 1; #192866, GH #272: a 4-core PC where Windows stopped responding
// and nothing from the last seconds survived).
//
// One below-normal-priority thread writes one line per second: local time, gap since the previous line, process CPU (% of one
// core) and whole-system CPU, the 3 busiest threads of the game over that second (id + GetThreadDescription name + %), process
// private bytes + working set, system free RAM / load / commit charge, and the newest game frame time + ms since its Present
// (the profiler, through the Probe tool; "-" before the first frames). A gap far over 1000 ms or a frame age that keeps growing marks a stall.
//
// Lines go to a ring of 64 fixed-size lines in Nioh3EngineFix-heartbeat.txt in the engine root (heartbeat_core.h layout), opened
// with FILE_FLAG_WRITE_THROUGH and overwritten in place (the file never grows), so the last ~60 s survive a hard hang or a
// reset. At start the previous session's file becomes Nioh3EngineFix-heartbeat-prev.txt and its last line is logged; the menu
// Report (and so the report box send) carries both rings, a crash report carries this session's (static data, no heap).
//
// Cost: per second ~10 syscalls + one GetThreadTimes per game thread (handles cached; the thread list is refreshed with one
// CreateToolhelp32Snapshot every 5 s) + two small in-place writes. Nothing on any game thread.
#pragma once
#include <cstddef>

struct Nioh3CoreApi;

namespace heartbeat {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    const wchar_t* dir = nullptr;  // folder of the file, trailing backslash
    const Nioh3CoreApi* core = nullptr;  // the services and keys of the other modules
};
void Start(const StartInfo& info);  // reads [Debug] Heartbeat; never blocks
void Stop();                        // DLL_PROCESS_DETACH: header state=exit (a clean end), no waiting

// Report text: previous = false -> this session's lines (static data only: safe on the crash path); true -> the previous
// session's last lines + how it ended (read at Start). Returns bytes written (0 = nothing), always NUL-terminated.
size_t Text(char* out, size_t cap, bool previous);

}  // namespace heartbeat

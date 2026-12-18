// Arts Proficiency Info split (TASK #197465, human #197461): Training's AP tracker as the panel DLL sees it,
// and the table Nioh3ArtsProficiency.dll gives back. The DLL does not link Training.
#ifndef N3_AP_HOST_H
#define N3_AP_HOST_H
#include <stdint.h>
#include <windows.h>
#define N3_AP_VERSION 1
#define N3_AP_HOST_VERSION 1
typedef struct ApHost {
    uint32_t version;
    void* ap;               // ApTrack (ap_track.h), written by Training's game thread under lock
    SRWLOCK* lock;
    volatile LONG* ver;     // bumps every tracker step
    int* ok;                // 1 = game code as expected
    int* step_ms;
    int* step_pct10;
    int (*GateMenuOpen)(void);
} ApHost;
typedef struct ArtsProficiencyApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    void (*Tick)(void);     // game thread, after each tracker step
    volatile LONG* info;    // [ArtsProficiency] Info
    HWND* wnd;              // panel window (the other overlays stay clear of it)
} ArtsProficiencyApi;
#endif

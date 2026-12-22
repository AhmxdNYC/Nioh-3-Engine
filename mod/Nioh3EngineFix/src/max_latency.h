// max_latency.h - [Latency] MaxFrameLatency: how many frames the game may queue ahead (IDXGISwapChain2::SetMaximumFrameLatency), on every
// presenting swapchain that was created with DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT (the game's frame-generation chain:
// flags 0x842). Looked at again every 2 s and on a change, so a rebuilt swapchain gets it again; 0 gives the game's own value back.
// Fed by Engine Fix's client of the Present tool (ef_present.cpp); works without the overlay and the menu.
#pragma once
#include <cstdint>
#include "max_latency_calc.h"

struct IDXGISwapChain;

namespace maxlatency {

void Start(const wchar_t* iniPath, bool wine, void (*log)(const char* fmt, ...));  // reads the ini
int Want();               // 0 = the game's own value, 1..16
void SetWant(int v);      // from the menu; the ini value -1 is kept while the value is what "automatic" gave
void SetIni(int v);       // as if the ini said v (-1 = automatic)
int Ini();                // what to save: -1 while it is automatic and unchanged
Status Now();             // the game's own swapchain, else the one that presented last

// Right after a Present, on the presenting thread, for DXGI's own swapchains only (no frame-generation proxy). game: the game's own chain.
void OnPresented(IDXGISwapChain* sc, bool game, int64_t qpc);

}  // namespace maxlatency

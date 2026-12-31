// gameopt_stub.h - stand-in for src/ef_gameopt.cpp: what the rows are told about the game's own display options, and what they ask for.
#pragma once
#include "../src/ef_gameopt.h"
namespace gameopt {
inline int g_shown[kOptN] = {-1, -1, -1, -1}, g_wanted[kOptN] = {-1, -1, -1, -1};
inline bool g_can = false;
inline unsigned g_values = 0xF;
void Start(const StartInfo&) {}
void Poll() {}
int Shown(Opt o) { return g_wanted[o] >= 0 ? g_wanted[o] : g_shown[o]; }
bool Pending(Opt o) { return g_wanted[o] >= 0; }
bool Can(Opt) { return g_can; }
unsigned Values(Opt) { return g_values; }
void Want(Opt o, int v) { g_wanted[o] = v; }
}  // namespace gameopt

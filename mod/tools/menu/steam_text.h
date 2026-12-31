// steam_text.h - typing with a controller through Steam's own keyboard, for the menu's Report box ([Report] SteamKeyboard = 1;
// 0 = always the menu's key grid). Uses the steam_api64.dll the game already loaded, by export name.
#pragma once
#include <cstddef>

namespace steamtext {

void Start(void (*log)(const char* fmt, ...), const wchar_t* iniPath);
bool Enabled();                                          // wanted, and the exports are there
bool Show(const char* existing, unsigned maxChars);      // true = Steam took the request
int Poll(char* out, size_t cap);                         // 0 still open, 1 submitted (text in out), 2 dismissed or failed

}  // namespace steamtext

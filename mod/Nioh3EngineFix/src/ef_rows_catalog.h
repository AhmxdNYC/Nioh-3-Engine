// ef_rows_catalog.h - Engine Fix's catalog rows (ef_rows_catalog.cpp), for the provider in ef_rows.cpp. A row's key = its number from 1.
#pragma once
#include "ef_rows.h"

namespace efrows {
// ef_rows.cpp: a setting that also is one of our own rows, set there. false = that row is not there or cannot be used now.
// Called while the provider's lock is held.
bool SetTwin(const char* section, const char* key, int v);

namespace catalog {
void Start(const wchar_t* ini);
int Count(uint32_t* n);
int Row(uint32_t i, N3SectionRow* o, uint32_t bytes);
int Help(uint32_t key, N3SectionHelp* o, uint32_t bytes);
int Choice(uint32_t key, uint32_t i, char* raw, uint32_t rc, char* shown, uint32_t sc);
int Change(uint32_t key, int32_t dir, char* note, uint32_t cap);
int SetRaw(uint32_t key, const char* raw, char* note, uint32_t cap);
int Commit();
int Status(N3SectionStatus* o, uint32_t bytes);

uint32_t Find(const char* section, const char* key);  // 0 = no such row
void Follow(uint32_t key, const std::string& v, bool running);  // our own row for the same setting was changed; running = it applies now
bool Unsaved(uint32_t key, std::string& v);           // v = its value
void TakeFile();                                      // Mod Forge wrote the ini (the watch thread)
}  // namespace catalog
}  // namespace efrows

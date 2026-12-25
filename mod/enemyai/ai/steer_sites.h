// steer_sites.h - [Flank]: the game's functions behind steer_tick.h, found by byte pattern (each exactly once in the game's code; one missing = [Flank] stays off).
// Addresses of game 6B223E95 in the comments, for reading only.
#pragma once
enum { ST_P_MOVE, ST_P_UPD, ST_P_SETPOS, ST_P_GROUND, ST_P_INPUT, ST_P_N };
static const char* const kStName[ST_P_N] = {"walk (MoveToTarget)", "AI frame", "position setter", "ground check", "input object"};
static const char* const kStPat[ST_P_N] = {
    "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 44 89 48 20 55 41 54 41 55 41 56 41 57 48 8D 68 B1 48 81 EC A0 00 00 00",          // 15B540 (brain, kind of position, speed, 4, const float offset[4], u8)
    "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 83 EC 30 45 33 FF 0F 29 70 D8 0F 28 F1",          // 5F5DEC (brain, float dt): countdown, then the behaviour tree
    "48 83 EC 28 4C 8B C9 4D 63 D8 48 8B CA 4C 8B D2 E8 ?? ?? ?? ??",                                                                // 209458 (brain, const float pos[4], kind 3..20)
    "48 8B C4 48 89 58 10 48 89 68 18 48 89 70 20 48 89 48 08 57 48 83 EC 40 0F 29 70 E8 49 8B D8 48 8B F2 E8 ?? ?? ?? ?? 33 ED",   // 25A810 (unused, const float pos[4], chr): not 0 = on walkable ground
    "48 83 EC 28 44 8B DA 4C 8B D1 E8 ?? ?? ?? ?? 45 8B CB BA 01 00 00 00"};                                                          // 7A289C (input, button, how): the pressed buttons
enum { ST_KIND = 6 };   // a position of the brain (3..20) no code and none of the 301 behaviour trees uses; 7 is free too
// the heads of the two hooked functions: mov rax,rsp / mov [rax+8],rbx = 7 bytes
enum { ST_MOVE_NHEAD = 7, ST_UPD_NHEAD = 7 };
static const uint8_t kStMoveHead[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x48,0x89,0x78,0x18};
static const uint8_t kStUpdHead[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18};
// what else is read out of these functions: at this distance from the start of the function the game's instruction must begin with these bytes; then its offset or call target
// is taken. Other bytes there = another game version = [Flank] stays off, never a wrong offset.
enum { ST_O_MODE, ST_O_CODE, ST_O_ALLY, ST_O_PAUSE, ST_O_NAV, ST_O_PRESSED, ST_O_STOP, ST_O_FLAG, ST_O_N };
typedef struct { uint8_t fn, call, n, op[4]; uint16_t at; const char* what; } StOffSite;
static const StOffSite kStOff[ST_O_N] = {
    {ST_P_UPD, 0, 2, {0x8B, 0x8E}, 0x81, "brain: 1 = an AI enemy in a fight"},                    // +1430
    {ST_P_UPD, 0, 2, {0x8B, 0x86}, 0x95, "brain: behaviour code"},                                // +1AE8
    {ST_P_MOVE, 0, 3, {0x44, 0x38, 0xA7}, 0x79D, "brain: a companion"},                           // +1F59
    {ST_P_MOVE, 0, 2, {0x83, 0xBE}, 0x592, "character: paused"},                                  // +8B8
    {ST_P_MOVE, 0, 3, {0x48, 0x8B, 0x9E}, 0x454, "character: path finder"},                       // +550
    {ST_P_INPUT, 0, 4, {0x4D, 0x09, 0x8C, 0xC2}, 0x48, "input: pressed buttons"},                 // +4A8, 4 x 8 bytes
    {ST_P_UPD, 1, 1, {0xE8}, 0x6B, "must-not-act check"},                                         // 5F6610 (brain): reads only
    {ST_P_MOVE, 1, 1, {0xE8}, 0x1C4, "character flag check"}};                                    // 25E5C4 (brain, 1 = himself, flag); flag 1 = on a ladder

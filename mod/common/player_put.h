// player_put.h - put the player somewhere and reset the camera, the game's own way. One copy for the Trips tool (its Warp), Training (recovery) and
// Combo Trials (back to the start of a try). Game thread only. Needs B, Rd64, Grva / GrFn (common/gamerva.h + mod_base.h).
// CharacterSetPositionYaw 1C27010(character, float pos[4], yaw in degrees) moves, turns, and, unless the character is dead, forces action 0 (idle) through
// the game's own transition: whatever it was doing is over. Player::SetPos (23AB4DC) is that call plus the physics controller's update.
#ifndef N3_PLAYER_PUT_H
#define N3_PLAYER_PUT_H
#include <stdint.h>
#include <string.h>
static __attribute__((unused)) uint64_t N3PlayerNow(void) { return ((uint64_t (*)(int))GrFn(0x20A914))(0); }
// The player's direction in degrees, as the call above takes it.
static __attribute__((unused)) float N3PlayerYaw(uint64_t pl) { return ((float (*)(uint64_t))GrFn(0x356018))(pl) * 57.2957764f; }
// 1 = he rides or is attached to something (Player::SetPos goes another way then), 0 = no, -1 = the place was not found on this game version.
// Where the field is comes out of Player::SetPos: "cmp dword [rax + field], -1".
static const char kN3RidePat[] = "83 B8 ?? ?? ?? ?? FF F3 0F 11 4C 24 50 F3 0F 10 0D";
static __attribute__((unused)) int N3PlayerRideOff(void) {  // any thread; the first call searches the game's code
    static volatile int found;  // 0 not looked for, -1 not found
    int off = found;
    if (!off) {
        GrPat p; const uint8_t* at = 0; uint32_t v = 0;
        if (GrParse(kN3RidePat, &p) && GrScan(&p, &at) == 1) memcpy(&v, at + 2, 4);
        found = off = v && v < 0x20000 && !(v & 3) ? (int)v : -1;
    }
    return off;
}
static __attribute__((unused)) int N3PlayerRides(uint64_t pl) {
    const int off = N3PlayerRideOff();
    if (off < 0) return -1;
    return *(const volatile int32_t*)(pl + (uint32_t)off) != -1 && ((uint8_t (*)(void))GrFn(0x20CF24))();
}
static __attribute__((unused)) void N3PlayerPut(uint64_t pl, float x, float y, float z, float yaw) {
    __attribute__((aligned(16))) float p[4] = {x, y, z, 1.0f};
    ((void (*)(uint64_t, const float*, float))GrFn(0x1C27010))(pl, p, yaw);
    uint64_t comp = *(uint64_t*)(pl + 0x3B0), ph = *(uint64_t*)(comp + 0x28); if (!ph) ph = *(uint64_t*)(comp + 0x18);
    ((void (*)(uint64_t))(*(uint64_t*)(*(uint64_t*)ph + 0xD0)))(ph);
}
// Camera::Reset (238AB44 -> 3B3B1C): behind the player. 1 = done, 0 = not there or it faulted, -1 = its bytes differ.
static __attribute__((noinline, unused)) int N3CameraReset(void) {
    const uintptr_t r = Grva(0x3B3B1C);
    if (!r) return 0;
    __try {
        if (memcmp((const void*)(B + r), "\x48\x83\xEC\x28\x48\x8B\x0D", 7)) return -1;
        ((void (*)(void))(B + r))();
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
#endif

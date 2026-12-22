// st_gamerva.h - is the game's code unpacked yet (SteamStub decrypts it after we load)? See st_gamerva.cpp.
#pragma once
namespace stgame {
constexpr int kCheckSpots = 3;
// How many of the spots spread over the code hold their code now. Never cached.
int CodeSpots();
}  // namespace stgame

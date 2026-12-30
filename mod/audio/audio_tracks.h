// audio_tracks.h - Verified Nioh 3 boss BGM track hashes (Sound::PlayBossBGM).
#pragma once
#include <cstdint>

namespace audiomod {

struct BgmTrack {
    uint32_t hash;
    const char* name;
};

inline constexpr BgmTrack kBossTracks[] = {
    {0xE254478Au, "Yamagata Masakage / Yagyu Jubei"},
    {0xF9B6CA15u, "Takeda Shingen"},
    {0xD574C8EEu, "Ryomen Sukuna"},
    {0xCBA6398Au, "Hino-enma / Hattori Hanzo / Rodrigo"},
    {0xC15BD2EAu, "Otoroshi / Nuribotoke"},
    {0xC74A9C82u, "Ibaraki Doji / Kasha"},
    {0x2BA01E2Au, "Minamoto no Yoritomo"},
    {0x94F24407u, "Kusanagi"},
    {0x28D18D48u, "Takasugi Shinsaku"},
    {0xCFAB3684u, "Okita Soji"},
    {0x4B3119B3u, "Kumagai Naoyoshi"},
    {0x7D1C0CBEu, "Giant Toad"},
    {0x2114F8E4u, "Kanai Hanbei"},
    {0x193BB0E7u, "Honda Tadakatsu / Tachibana Muneshige"},
    {0x4C425903u, "Minamoto no Yoshitsune"},
    {0xB8413772u, "Amakusa Shiro"},
    {0xA23DF285u, "Joseph"},
    {0x6101FE28u, "Joseph (Peering into Blue Eyes)"},
    {0xEAA50D76u, "Yamahime"},
    {0xD8D34006u, "Tsuchigumo"},
};

inline constexpr int kBossTrackCount = (int)(sizeof(kBossTracks) / sizeof(kBossTracks[0]));

inline const char* FindTrackName(uint32_t hash) {
    for (int i = 0; i < kBossTrackCount; ++i) {
        if (kBossTracks[i].hash == hash) return kBossTracks[i].name;
    }
    return nullptr;
}

}  // namespace audiomod

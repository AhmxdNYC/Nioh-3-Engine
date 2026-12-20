// pso_key_calc.h - shader container keys (pure; moved out of perf/psoswap.cpp for the "pso" tool, audit #1 / #3).
// One copy for every user of a shader's identity: the Pso tool (PSO -> shader set tracking), Nioh3FpsShaders (ShaderSwap /
// ShaderHot file names) and EngineFix (VRS per-PSO capture). No Windows calls: game memory is read by the caller under __try.
//
// Key: the container digest (the 16 bytes after "DXBC", what RGP shows for FXC shaders), or "f" + FNV-1a-64 of the whole
// container when it is unsigned. A DXIL container also has a HASH-part digest (what RGP and dxc -dumpbin show for DXIL).
// File names: 32 hex digits (a digest) or f + 16 hex digits (FNV).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace psokey {

struct Key {
    uint64_t a = 0, b = 0;  // container digest bytes 0..7 / 8..15 (little-endian loads), or FNV-1a-64 in a with fnv = 1
    uint32_t fnv = 0;
    bool operator==(const Key& o) const { return a == o.a && b == o.b && fnv == o.fnv; }
};
struct KeyHash {
    size_t operator()(const Key& k) const { return (size_t)(k.a ^ (k.b * 0x9E3779B97F4A7C15ull) ^ k.fnv); }
};

struct BlobInfo {
    Key key;
    int stage = -1;        // D3D12_SHADER_VERSION_TYPE: 0 ps, 1 vs, 2 gs, 3 hs, 4 ds, 5 cs, 13 ms, 14 as
    bool dxil = false;     // the program part is DXIL (SM6) rather than SHEX/SHDR (SM4/5)
    uint32_t size = 0;     // container size
    bool hasHash = false;  // DXIL: a HASH part exists
    Key hkey;              // HASH-part digest
};

inline void KeyName(const Key& k, char out[40]) {
    if (k.fnv) {
        snprintf(out, 40, "f%016llx", (unsigned long long)k.a);
        return;
    }
    uint8_t d[16];
    memcpy(d, &k.a, 8);
    memcpy(d + 8, &k.b, 8);
    for (int i = 0; i < 16; ++i) snprintf(out + 2 * i, 3, "%02x", d[i]);
}

template <class Ch>
inline bool ParseKeyName(const Ch* s, size_t n, Key& k) {
    auto hex = [](Ch c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    if (n == 32) {
        uint8_t d[16];
        for (int i = 0; i < 16; ++i) {
            const int h = hex(s[2 * i]), l = hex(s[2 * i + 1]);
            if (h < 0 || l < 0) return false;
            d[i] = (uint8_t)(h * 16 + l);
        }
        memcpy(&k.a, d, 8);
        memcpy(&k.b, d + 8, 8);
        k.fnv = 0;
        return true;
    }
    if (n == 17 && (s[0] == 'f' || s[0] == 'F')) {
        uint64_t v = 0;
        for (int i = 1; i < 17; ++i) {
            const int h = hex(s[i]);
            if (h < 0) return false;
            v = v * 16 + (uint64_t)h;
        }
        k.a = v;
        k.b = 0;
        k.fnv = 1;
        return true;
    }
    return false;
}

inline const char* StageName(int s) {
    switch (s) {
        case 0: return "ps";
        case 1: return "vs";
        case 2: return "gs";
        case 3: return "hs";
        case 4: return "ds";
        case 5: return "cs";
        case 13: return "ms";
        case 14: return "as";
        default: return "??";
    }
}

// Parses a DXBC container (plain memory access; callers wrap it in __try when the memory is the game's).
inline bool ParseBlob(const uint8_t* p, size_t len, BlobInfo& out) {
    if (!p || len < 32 || memcmp(p, "DXBC", 4) != 0) return false;
    uint32_t size, parts;
    memcpy(&size, p + 24, 4);
    memcpy(&parts, p + 28, 4);
    if (size < 32 || size > len || size > (64u << 20) || parts == 0 || parts > 64 || 32 + 4ull * parts > size) return false;
    int stage = -1;
    bool dxil = false;
    bool hasHash = false;
    Key hkey;
    for (uint32_t i = 0; i < parts; ++i) {
        uint32_t off;
        memcpy(&off, p + 32 + 4 * i, 4);
        if (off > size - 12) return false;
        const uint8_t* part = p + off;
        if (!memcmp(part, "SHEX", 4) || !memcmp(part, "SHDR", 4) || !memcmp(part, "DXIL", 4)) {
            uint32_t ver;
            memcpy(&ver, part + 8, 4);
            stage = (int)(ver >> 16);
            dxil = !memcmp(part, "DXIL", 4);
        } else if (!memcmp(part, "HASH", 4) && off <= size - 28) {
            memcpy(&hkey.a, part + 12, 8);
            memcpy(&hkey.b, part + 20, 8);
            hkey.fnv = 0;
            hasHash = hkey.a || hkey.b;
        }
    }
    if (stage < 0) return false;
    out.hasHash = hasHash;
    out.hkey = hasHash ? hkey : Key{};
    out.stage = stage;
    out.dxil = dxil;
    out.size = size;
    memcpy(&out.key.a, p + 4, 8);
    memcpy(&out.key.b, p + 12, 8);
    out.key.fnv = 0;
    if (!out.key.a && !out.key.b) {  // unsigned container: hash the whole thing
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint32_t i = 0; i < size; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
        out.key.a = h;
        out.key.fnv = 1;
    }
    return true;
}

// Stream subobject types that carry a D3D12_SHADER_BYTECODE: VS PS DS HS GS CS (1..6), AS MS (24, 25).
inline bool StreamShaderType(uint32_t type) { return (type >= 1 && type <= 6) || type == 24 || type == 25; }

}  // namespace psokey

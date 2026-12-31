// mpcfile.cpp - see mpcfile.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "mpcfile.h"

namespace mpcfile {
namespace {

// ---- SHA-256 (FIPS 180-4) ----
struct Sha {
    uint32_t h[8];
    uint8_t buf[64];
    uint64_t len = 0;
    size_t nb = 0;
    static uint32_t R(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    Sha() {
        static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        memcpy(h, h0, sizeof h);
    }
    void Block(const uint8_t* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
            0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
            0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
            0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
            0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
            0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = hh + (R(e, 6) ^ R(e, 11) ^ R(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (R(a, 2) ^ R(a, 13) ^ R(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void Add(const uint8_t* p, size_t n) {
        len += n;
        while (n) {
            const size_t t = std::min(n, 64 - nb);
            memcpy(buf + nb, p, t);
            nb += t; p += t; n -= t;
            if (nb == 64) { Block(buf); nb = 0; }
        }
    }
    void Done(uint8_t out[32]) {
        const uint64_t bits = len * 8;
        const uint8_t one = 0x80, zero = 0;
        Add(&one, 1);
        while (nb != 56) Add(&zero, 1);
        uint8_t l[8];
        for (int i = 0; i < 8; ++i) l[i] = (uint8_t)(bits >> (56 - 8 * i));
        Add(l, 8);
        for (int i = 0; i < 8; ++i) { out[4 * i] = (uint8_t)(h[i] >> 24); out[4 * i + 1] = (uint8_t)(h[i] >> 16); out[4 * i + 2] = (uint8_t)(h[i] >> 8); out[4 * i + 3] = (uint8_t)h[i]; }
    }
};

const char* const kMpcSha = "3947f3d70264920e8cf0514139b715ce6552c6389b0e364ca9fb443cca4f0d73";   // gpu-culling-rewrite.md 6

}  // namespace

void Sha256(const void* data, size_t n, uint8_t out[32]) {
    Sha s;
    s.Add((const uint8_t*)data, n);
    s.Done(out);
}

bool Sha256File(const wchar_t* path, char out[65]) {
    out[0] = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    Sha s;
    std::vector<uint8_t> b(1 << 16);
    DWORD got = 0;
    bool ok = true;
    for (;;) {
        if (!ReadFile(f, b.data(), (DWORD)b.size(), &got, nullptr)) { ok = false; break; }
        if (!got) break;
        s.Add(b.data(), got);
    }
    CloseHandle(f);
    if (!ok) return false;
    uint8_t d[32];
    s.Done(d);
    for (int i = 0; i < 32; ++i) sprintf_s(out + 2 * i, 3, "%02x", d[i]);
    return true;
}

bool MpcFileOk(char* why, size_t n) {
    wchar_t exe[MAX_PATH] = {};
    const DWORD l = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!l || l >= MAX_PATH) { _snprintf_s(why, n, _TRUNCATE, "exe path unknown"); return false; }
    std::wstring p(exe);
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"shader_dx12\\0x29ee0902.file";
    char h[65];
    if (!Sha256File(p.c_str(), h)) { _snprintf_s(why, n, _TRUNCATE, "shader_dx12\\0x29ee0902.file not readable"); return false; }
    if (strcmp(h, kMpcSha) != 0) {
        _snprintf_s(why, n, _TRUNCATE, "shader_dx12\\0x29ee0902.file is not the proven mpc build (sha256 %.8s..., need %.8s...)", h, kMpcSha);
        return false;
    }
    _snprintf_s(why, n, _TRUNCATE, "shader_dx12\\0x29ee0902.file = mpc build (sha256 %.8s...)", h);
    return true;
}

}  // namespace mpcfile

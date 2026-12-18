// savecrypt.cpp - see savecrypt.h. Save cipher, checksum and header stamp (port of re/scripts_re/savecrypt.py).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include "savecrypt.h"

namespace savecrypt {
namespace {

const char* kSboxHex =
    "1c2f0353a30149daa6cde08a19a704d4061ada4908e2f6b29ee12249ce7b7e5e"
    "a0092a63af49ce707b3c2380fa1747f262626c5910cc299cb54658c74413e738"
    "d5af2783d4d5a09ee3763b8504d9d6986066d47853eaca0e8d565344e2efbda9"
    "9b100aa11393f0430b7c398a47dfd3c50e3431a6ae5ab8e7e63143c0aa0fe082"
    "124cd1df8ba5ac70c53d1b8e93174d794ece63c4330e1457f0d8195b9b6171f2"
    "2b337efd2c0bb62320b9d491199404a430138af1d005ec5eac4ad4d6a5177ff9"
    "e5f60029d7932d5e2cf181a3b7633957c233872da83f02cc08677460d8f0da67"
    "40648755bb7ff210c90314b58066cb91f61f795888bc95c2065fe90932ed9b85";
struct Key16 { uint8_t b[16]; };
Key16 K(const char* hex) { Key16 k{}; for (int i = 0; i < 16; ++i) { unsigned v = 0; sscanf_s(hex + i * 2, "%2x", &v); k.b[i] = (uint8_t)v; } return k; }
struct Tables {
    uint8_t sb[256];
    uint32_t t0[256], t1[256], t2[256], t3[256];
    static uint32_t Xt(uint32_t a) { a <<= 1; return a & 0x100 ? (a ^ 0x11b) & 0xff : a; }
    Tables() {
        for (int i = 0; i < 256; ++i) { unsigned v = 0; sscanf_s(kSboxHex + i * 2, "%2x", &v); sb[i] = (uint8_t)v; }
        for (int x = 0; x < 256; ++x) {
            uint32_t s = sb[x], s2 = Xt(s), s3 = s2 ^ s;
            t0[x] = (s2 << 24) | (s << 16) | (s << 8) | s3;
            t1[x] = (s3 << 24) | (s2 << 16) | (s << 8) | s;
            t2[x] = (s << 24) | (s3 << 16) | (s2 << 8) | s;
            t3[x] = (s << 24) | (s << 16) | (s3 << 8) | s2;
        }
    }
};
const Tables& T() { static Tables t; return t; }
uint32_t Be(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
void PutBe(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

}  // namespace

void Ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t* data, size_t n) {
    const Tables& tb = T();
    uint32_t k[44];
    for (int i = 0; i < 4; ++i) k[i] = Be(key + 4 * i);
    uint32_t rc = 1;
    for (int i = 4; i < 44; ++i) {
        uint32_t t = k[i - 1];
        if (i % 4 == 0) {
            t = (t << 8) | (t >> 24);
            t = ((uint32_t)tb.sb[t >> 24] << 24) | ((uint32_t)tb.sb[(t >> 16) & 255] << 16) | ((uint32_t)tb.sb[(t >> 8) & 255] << 8) | tb.sb[t & 255];
            t ^= rc << 24;
            rc = Tables::Xt(rc);
        }
        k[i] = k[i - 4] ^ t;
    }
    const uint32_t s0i = Be(iv), s1i = Be(iv + 4), s2i = Be(iv + 8);
    uint32_t c = Be(iv + 12);
    const uint8_t* sb = tb.sb;
    for (size_t off = 0; off < n; off += 16) {
        uint32_t s0 = s0i ^ k[0], s1 = s1i ^ k[1], s2 = s2i ^ k[2], s3 = c ^ k[3];
        for (int r = 1; r < 10; ++r) {
            const int b = 4 * r;
            uint32_t a0 = tb.t0[s0 >> 24] ^ tb.t1[(s1 >> 16) & 255] ^ tb.t2[(s2 >> 8) & 255] ^ tb.t3[s3 & 255] ^ k[b];
            uint32_t a1 = tb.t0[s1 >> 24] ^ tb.t1[(s2 >> 16) & 255] ^ tb.t2[(s3 >> 8) & 255] ^ tb.t3[s0 & 255] ^ k[b + 1];
            uint32_t a2 = tb.t0[s2 >> 24] ^ tb.t1[(s3 >> 16) & 255] ^ tb.t2[(s0 >> 8) & 255] ^ tb.t3[s1 & 255] ^ k[b + 2];
            uint32_t a3 = tb.t0[s3 >> 24] ^ tb.t1[(s0 >> 16) & 255] ^ tb.t2[(s1 >> 8) & 255] ^ tb.t3[s2 & 255] ^ k[b + 3];
            s0 = a0; s1 = a1; s2 = a2; s3 = a3;
        }
        uint8_t ks[16];
        PutBe(ks, (((uint32_t)sb[s0 >> 24] << 24) | ((uint32_t)sb[(s1 >> 16) & 255] << 16) | ((uint32_t)sb[(s2 >> 8) & 255] << 8) | sb[s3 & 255]) ^ k[40]);
        PutBe(ks + 4, (((uint32_t)sb[s1 >> 24] << 24) | ((uint32_t)sb[(s2 >> 16) & 255] << 16) | ((uint32_t)sb[(s3 >> 8) & 255] << 8) | sb[s0 & 255]) ^ k[41]);
        PutBe(ks + 8, (((uint32_t)sb[s2 >> 24] << 24) | ((uint32_t)sb[(s3 >> 16) & 255] << 16) | ((uint32_t)sb[(s0 >> 8) & 255] << 8) | sb[s1 & 255]) ^ k[42]);
        PutBe(ks + 12, (((uint32_t)sb[s3 >> 24] << 24) | ((uint32_t)sb[(s0 >> 16) & 255] << 16) | ((uint32_t)sb[(s1 >> 8) & 255] << 8) | sb[s2 & 255]) ^ k[43]);
        const size_t m = std::min<size_t>(16, n - off);
        for (size_t i = 0; i < m; ++i) data[off + i] ^= ks[i];
        ++c;
    }
}
const std::string& HdrStream() {
    static const std::string s = [] {
        std::string a(kHdr, 0), b(kHdr, 0);
        const Key16 k1 = K("35311fcdf8524ea279cc51924b5848fe"), i1 = K("1bdfdd5727cbce873aeac29ee05b2925");
        const Key16 k2 = K("0e8c95cd6329f6c253ecfa34d5b47f5e"), i2 = K("fd4c40a28ece198b7701bc0c14b757bd");
        Ctr(k1.b, i1.b, (uint8_t*)a.data(), kHdr);
        Ctr(k2.b, i2.b, (uint8_t*)b.data(), kHdr);
        for (size_t i = 0; i < kHdr; ++i) a[i] ^= b[i];
        return a;
    }();
    return s;
}
std::string HeaderPlain(const std::string& blob) {
    std::string h = blob.substr(0, std::min(blob.size(), kHdr));
    const std::string& s = HdrStream();
    for (size_t i = 0; i < h.size(); ++i) h[i] ^= s[i];
    return h;
}
std::string Decrypt(const std::string& blob) {
    std::string hdr = HeaderPlain(blob);
    if (hdr.size() < kHdr || (hdr.compare(0, 6, "RNNUSR") != 0 && hdr.compare(0, 6, "RNNSYS") != 0)) throw std::runtime_error("Bad magic after header decode");
    const Key16 ke = K("545b5ebdfd7843557c7d7c7274c74491"), ivd = K("57077871dfece8e48762c77e69f9045d");
    uint8_t c8[16], b8[16], a8[16], k98[16];
    memcpy(c8, hdr.data() + 0x49, 16); Ctr(ke.b, ivd.b, c8, 16);
    memcpy(b8, hdr.data() + 0x59, 16); Ctr(ke.b, ivd.b, b8, 16);
    memcpy(a8, hdr.data() + 0x69, 16); Ctr(c8, b8, a8, 16);
    memcpy(k98, hdr.data() + 0x79, 16); Ctr(c8, b8, k98, 16);
    std::string out = hdr + blob.substr(kHdr);
    uint8_t* body = (uint8_t*)out.data() + kHdr;
    Ctr(a8, k98, body, out.size() - kHdr);
    Ctr(c8, b8, body, out.size() - kHdr);
    return out;
}
uint32_t Checksum(const std::string& p) {
    const uint32_t seed = Rd<uint32_t>(p, 0x900190);
    uint64_t acc = 0;
    for (size_t blk = 0; blk < 9216; ++blk) {
        const size_t base = 0x190 + blk * 1024;
        uint64_t a = 0, b = 0;
        for (int k = 0; k < 32; ++k) {
            b += Rd<uint64_t>(p, base + (4 * k) * 8) + Rd<uint64_t>(p, base + (4 * k + 2) * 8);
            a += Rd<uint64_t>(p, base + (4 * k + 1) * 8) + Rd<uint64_t>(p, base + (4 * k + 3) * 8);
        }
        acc = (b + acc + a) ^ seed;
    }
    return (uint32_t)((acc / 0xFFFFFFFFull) + acc);
}

bool ValidateSave(const std::string& blob, const std::string& account, uint64_t* savedAt, std::string* error) {
    auto no = [&](const char* why) { if (error) *error = why; return false; };
    if (blob.size() != kBody + kHdr) return no("Unexpected user-save file size");
    const std::string h = HeaderPlain(blob);
    if (h.compare(0, 6, "RNNUSR") != 0) return no("Not a user save");
    if (Rd<uint64_t>(h, 0x10) != _strtoui64(account.c_str(), nullptr, 10)) return no("Header Steam account mismatch");
    if (Rd<uint32_t>(h, 0x1C) != kBody) return no("Invalid body size");
    std::string plain;
    try { plain = Decrypt(blob); } catch (const std::exception&) { return no("Decrypt failed"); }
    if (Rd<uint32_t>(plain, 0x158) != 0x25111400u) return no("Unsupported user-save version");
    if (Checksum(plain) != Rd<uint32_t>(plain, 0x900194)) return no("User-save checksum mismatch");
    if (savedAt) *savedAt = Rd<uint64_t>(h, 0x20);
    return true;
}
uint64_t SavedAt(const std::string& blob) { return Rd<uint64_t>(HeaderPlain(blob), 0x20); }
std::string Restamp(const std::string& blob, uint64_t floor) {
    std::string h = HeaderPlain(blob);
    if (h.size() < kHdr || Rd<uint64_t>(h, 0x20) > floor) return blob;
    const uint64_t v = floor + 1;
    memcpy(h.data() + 0x20, &v, 8);
    const std::string& s = HdrStream();
    for (size_t i = 0; i < kHdr; ++i) h[i] ^= s[i];
    return h + blob.substr(kHdr);
}
std::string DecryptForTest(const std::string& blob) { try { return Decrypt(blob); } catch (...) { return {}; } }
uint32_t ChecksumForTest(const std::string& plain) { return Checksum(plain); }

}  // namespace savecrypt

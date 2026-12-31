// savecrypt.cpp - see savecrypt.h. The cipher and the checksum themselves: common/save_crypt.h (one reader for every mod); here their C++ face, the checks
// before a switch and the header stamp.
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
#include "../common/save_crypt.h"

namespace savecrypt {
static_assert(kHdr == N3SV_HDR && kBody == N3SV_BODY, "one save format");

void Ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t* data, size_t n) { N3SvCtr(key, iv, data, n); }
const std::string& HdrStream() {
    static const std::string s = [] { std::string a(kHdr, 0); N3SvHeader((uint8_t*)a.data()); return a; }();
    return s;
}
std::string HeaderPlain(const std::string& blob) {
    std::string h = blob.substr(0, std::min(blob.size(), kHdr));
    const std::string& s = HdrStream();
    for (size_t i = 0; i < h.size(); ++i) h[i] ^= s[i];
    return h;
}
std::string Decrypt(const std::string& blob) {
    std::string out = blob;
    if (!N3SvOpen((uint8_t*)out.data(), out.size())) throw std::runtime_error("Bad magic after header decode");
    return out;
}
uint32_t Checksum(const std::string& p) { return p.size() < kHdr + kBody ? 0u : N3SvChecksum((const uint8_t*)p.data()); }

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

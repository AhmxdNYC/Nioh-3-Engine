// savecrypt.h - Nioh 3 SAVEDATA.BIN cipher layer of the native save library (savelib.h): AES-128-CTR with the game's custom
// S-box, the static header keystream, body decrypt, body checksum, user-save validation and the header saved-at stamp.
// Mirrors re/scripts_re/savecrypt.py byte for byte (same format, same checks). No file IO here.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace savecrypt {

constexpr size_t kHdr = 0x158, kBody = 0x900058;  // header bytes, user-save body bytes

// Little-endian read at off; 0 when out of range.
template <class V> V Rd(const std::string& d, size_t off) { V v{}; if (off + sizeof v <= d.size()) memcpy(&v, d.data() + off, sizeof v); return v; }

// CTR with 32-bit BE counter at iv[12:16]; data ^= keystream (enc == dec).
void Ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t* data, size_t n);
// Static keystream XORed over the first kHdr bytes of every save.
const std::string& HdrStream();
// First kHdr bytes of blob with the header keystream removed.
std::string HeaderPlain(const std::string& blob);
// Header-decoded + body-decoded copy (same size). Throws std::runtime_error on a bad magic.
std::string Decrypt(const std::string& blob);
// Body checksum of a decrypted save (stored at 0x900194, seed at 0x900190).
uint32_t Checksum(const std::string& plain);

bool ValidateSave(const std::string& blob, const std::string& account, uint64_t* savedAt, std::string* error);
uint64_t SavedAt(const std::string& blob);
// Header stamp raised to floor + 1 when it is not already newer (the body checksum does not cover it).
std::string Restamp(const std::string& blob, uint64_t floor);
std::string DecryptForTest(const std::string& blob);
uint32_t ChecksumForTest(const std::string& plain);

}  // namespace savecrypt

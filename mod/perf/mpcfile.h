// mpcfile.h - is the player's shader_dx12\0x29ee0902.file the `mpc` build that [Patches] MPCS needs? (by SHA-256; mpcskip.asm)
#pragma once
#include <cstddef>
#include <cstdint>

namespace mpcfile {

bool MpcFileOk(char* why, size_t n);  // why: one line for the log either way
bool Sha256File(const wchar_t* path, char out[65]);  // lower-case hex; false = not readable
void Sha256(const void* data, size_t n, uint8_t out[32]);

}  // namespace mpcfile

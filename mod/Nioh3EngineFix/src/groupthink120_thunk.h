// groupthink120_thunk.h - machine code of GroupTimer120 (see groupthink120.h). Pure builder: tests/groupthink120_test.cpp
// runs it inside a copy of the game's value code.
// Replaces `call 20E8F8` (Is30FpsMode) at 23D81A3, right after `mov ecx,1`. The game then does `lea edx,[rcx+1] ;
// test al,al ; cmovne ecx,edx` and stores ecx. The thunk returns ecx = GetAdd() and al = 0 (so the cmov keeps it).
// Every volatile register is dead there (20E8F8 is a call), so calling C++ is safe. rsp is 16-aligned at the call site:
//   sub rsp,28h ; mov rax,imm64 ; call rax ; add rsp,28h ; mov ecx,eax ; xor eax,eax ; ret
// Unwind data (UWOP_ALLOC_SMALL 28h after the 4-byte prolog) is registered with RtlAddFunctionTable.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace groupthink120_thunk {

constexpr size_t kCode = 0x00;
constexpr size_t kUnwind = 0x40;  // UNWIND_INFO (4-byte aligned)
constexpr size_t kEnd = 0x50;

struct Layout {
    size_t code = 0, codeEnd = 0, unwind = 0;
};

inline Layout Build(uint8_t* page, uintptr_t fn) {
    uint8_t* p = page + kCode;
    const uint8_t head[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8};  // sub rsp,28h ; mov rax,imm64
    memcpy(p, head, sizeof head);
    p += sizeof head;
    memcpy(p, &fn, 8);
    p += 8;
    const uint8_t tail[] = {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0x8B, 0xC8, 0x31, 0xC0, 0xC3};  // call rax; add; mov; xor; ret
    memcpy(p, tail, sizeof tail);
    p += sizeof tail;
    // UNWIND_INFO: version 1, flags 0, prolog 4, 1 code, no frame reg; code {offset 4, UWOP_ALLOC_SMALL (2), (28h-8)/8 = 4}
    const uint8_t uw[] = {0x01, 0x04, 0x01, 0x00, 0x04, 0x42, 0x00, 0x00};
    memcpy(page + kUnwind, uw, sizeof uw);
    Layout L;
    L.code = kCode;
    L.codeEnd = (size_t)(p - page);
    L.unwind = kUnwind;
    return L;
}

}  // namespace groupthink120_thunk

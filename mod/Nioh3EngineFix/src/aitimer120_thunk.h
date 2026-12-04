// aitimer120_thunk.h - machine code of AiTimer120 (see aitimer120.h). Pure builder, no game access: tests/aitimer120_test.cpp
// runs the emitted code against a fake game.
//
// Three leaf thunks in one page near the image. None of them moves rsp, so no unwind data is needed (a fault inside one
// unwinds like any leaf: return address at [rsp]).
//   Gated  (call site 27EB96, after the 120-mode gate passed; rcx = character): interval slot = 2 when the gate took its
//          half-rate path, else 1; then jmp to the original callee 27EC38 (the AI step-factor getter, which clobbers rax).
//          Half-rate path of the gate 27EC74 (byte-verified at install) = 120 mode ([[475A148]+1Dh] != 0) and
//          [[[char+3B0h]+50h]+1574h] == 1 (the 486BE0 test; its two null checks imply the gate's other two).
//   Every  (call site 27EC0F, the AI step that runs without the gate - every frame): interval slot = 1; jmp 27EC38.
//   Fps    (the 6 AI timer sites, call 46594 GetFps): eax = [[4759910]+614h] exactly as GetFps (null global: tail-jump to
//          GetFps, which takes its own fallback). If switched on and the interval slot is 2 and fps >= 2: eax = fps/2, odd fps
//          alternating floor/ceil, so the site's `k / fps` becomes `k * 2 / fps` = the real time since this character's last
//          AI step. Touches rax and flags only (GetFps itself is a leaf that touches rax only; the callers keep xmm1/xmm2/r9
//          live across the call).
//   Exit   (27EC26, the single epilogue of the AI step 27EB18 that every path - gated, ungated, gate failed, no AI - joins
//          after the step ran): the original `mov rbx,[rsp+40h]` (5 bytes) becomes a 5-byte call here: interval slot = 0,
//          then the same load (rsp is 8 lower inside the call: [rsp+48h]); touches rbx only, no flags. So a timer site this
//          thread reaches outside an AI step (another caller of 2732B8 / 27CC04) never reads the last step's interval.
//   IntA/IntB/IntC (AiStepReal, aistepreal_calc.h; only when Build gets a second slot): the three `cvttss2si` that turn
//          the AI step into whole 1/60 s units (27CCB7 r12d<-xmm12, 273317 r12d<-xmm6, 2757C2 esi<-xmm1 + the following
//          `test eax,eax`) become calls here: if the step-int slot is set (low dword = the carried whole units of this
//          character's step, written by AiStepReal; bit 32 = set) the register gets it, else the original truncation.
//          Touch only the destination register and flags (IntC ends with the original `test eax,eax`, so its flags are
//          the site's). Exit also clears the step-int slot, so a site reached outside an AI step is stock.
// The interval slot is a TlsAlloc slot read and written as gs:[1480h + 8*index] (TEB TlsSlots, index < 64), so a step on
// another thread never sees this thread's value. TlsAlloc zeroes the slot in every thread: 0 = not set = stock.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace aitimer120_thunk {

// data block at the start of the page
constexpr size_t kPMode = 0x00;    // qword: address of the game's mode-object pointer (475A148)
constexpr size_t kPFps = 0x08;     // qword: address of the game's frame-timing object pointer (4759910)
constexpr size_t kPGetFps = 0x10;  // qword: GetFps 46594
constexpr size_t kPStep = 0x18;    // qword: AI step-factor getter 27EC38
constexpr size_t kToggle = 0x20;   // dword: odd-fps floor/ceil alternation
constexpr size_t kCount = 0x24;    // dword: halved timer reads (not atomic; a counter for the log)
constexpr size_t kSwitch = 0x28;   // byte: 1 = fix on, 0 = stock (the thunks stay, Fps returns GetFps unchanged)
constexpr size_t kPReal = 0x30;    // qword: AiStepReal (C++), called by Real
constexpr size_t kGated = 0x40;
constexpr size_t kEvery = 0xC0;
constexpr size_t kFps = 0x100;
constexpr size_t kExit = 0x180;
constexpr size_t kIntA = 0x1A0;
constexpr size_t kIntB = 0x1C0;
constexpr size_t kIntC = 0x1E0;
constexpr size_t kReal = 0x200;
constexpr size_t kRealUnwind = 0x220;  // UNWIND_INFO of Real (4-byte aligned)
constexpr size_t kEnd = 0x230;

struct Layout {
    size_t gated = 0, every = 0, fps = 0, exit = 0, intA = 0, intB = 0, intC = 0, real = 0, realEnd = 0, realUnwind = 0, size = 0;
    bool ok = false;
};

namespace detail {
struct Em {
    uint8_t* page;
    size_t at;
    void B(std::initializer_list<uint8_t> x) {
        for (uint8_t v : x) page[at++] = v;
    }
    void D32(uint32_t v) {
        memcpy(page + at, &v, 4);
        at += 4;
    }
    // rip-relative disp32 to page offset `target`; `tail` = bytes of the instruction after the disp32 (an immediate)
    void Rip(size_t target, size_t tail = 0) {
        const int32_t d = (int32_t)((intptr_t)target - (intptr_t)(at + 4 + tail));
        D32((uint32_t)d);
    }
    size_t J8() {  // short jcc/jmp placeholder: returns the rel8 position
        page[at] = 0;
        return at++;
    }
    void Fix(size_t rel8At, size_t target) { page[rel8At] = (uint8_t)(int8_t)((intptr_t)target - (intptr_t)(rel8At + 1)); }
    void SetSlot(uint32_t slotOff, uint32_t v) {  // mov qword ptr gs:[slotOff], v
        B({0x65, 0x48, 0xC7, 0x04, 0x25});
        D32(slotOff);
        D32(v);
    }
    void JmpVia(size_t ptrOff) {  // jmp qword ptr [rip+ptr]
        B({0xFF, 0x25});
        Rip(ptrOff);
    }
};
}  // namespace detail

// TEB TlsSlots offset of a TlsAlloc index (x64), 0 when the index is an expansion slot (>= 64).
inline uint32_t SlotOffset(unsigned long tlsIndex) { return tlsIndex < 64 ? 0x1480u + 8u * (uint32_t)tlsIndex : 0u; }

// Writes data + code into page (>= kEnd bytes, executable). modeGlobal/fpsGlobal = addresses of the game's two global
// pointers; getFps / step = the original callees. intSlotOff = TEB offset of the step-int slot (0 = no AiStepReal thunks).
inline Layout Build(uint8_t* page, uintptr_t modeGlobal, uintptr_t fpsGlobal, uintptr_t getFps, uintptr_t step, uint32_t slotOff,
                    uint32_t intSlotOff = 0) {
    Layout L;
    if (!page || !slotOff) return L;
    memset(page, 0xCC, kEnd);
    memcpy(page + kPMode, &modeGlobal, 8);
    memcpy(page + kPFps, &fpsGlobal, 8);
    memcpy(page + kPGetFps, &getFps, 8);
    memcpy(page + kPStep, &step, 8);
    memset(page + kToggle, 0, 8);
    page[kSwitch] = 1;
    detail::Em e{page, kGated};
    // ---- Gated ----
    e.B({0x48, 0x8B, 0x81, 0xB0, 0x03, 0x00, 0x00});  // mov rax,[rcx+3B0h]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test rax,rax ; jz full
    const size_t f1 = e.J8();
    e.B({0x48, 0x8B, 0x40, 0x50});                    // mov rax,[rax+50h]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test ; jz full
    const size_t f2 = e.J8();
    e.B({0x83, 0xB8, 0x74, 0x15, 0x00, 0x00, 0x01});  // cmp dword [rax+1574h],1
    e.B({0x75});                                      // jne full
    const size_t f3 = e.J8();
    e.B({0x48, 0x8B, 0x05});                          // mov rax,[rip+pMode]
    e.Rip(kPMode);
    e.B({0x48, 0x8B, 0x00});                          // mov rax,[rax]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test ; jz full
    const size_t f4 = e.J8();
    e.B({0x80, 0x78, 0x1D, 0x00, 0x74});              // cmp byte [rax+1Dh],0 ; je full
    const size_t f5 = e.J8();
    e.SetSlot(slotOff, 2);
    e.JmpVia(kPStep);
    const size_t full = e.at;
    for (size_t f : {f1, f2, f3, f4, f5}) e.Fix(f, full);
    e.SetSlot(slotOff, 1);
    e.JmpVia(kPStep);
    if (e.at > kEvery) return L;
    // ---- Every ----
    e.at = kEvery;
    e.SetSlot(slotOff, 1);
    e.JmpVia(kPStep);
    if (e.at > kFps) return L;
    // ---- Fps ----
    e.at = kFps;
    e.B({0x48, 0x8B, 0x05});  // mov rax,[rip+pFps]
    e.Rip(kPFps);
    e.B({0x48, 0x8B, 0x00});  // mov rax,[rax]
    e.B({0x48, 0x85, 0xC0, 0x74});  // test ; jz stock
    const size_t s1 = e.J8();
    e.B({0x8B, 0x80, 0x14, 0x06, 0x00, 0x00});  // mov eax,[rax+614h]
    e.B({0x80, 0x3D});                          // cmp byte [rip+switch],0
    e.Rip(kSwitch, 1);
    e.B({0x00, 0x74});                          // je done
    const size_t d1 = e.J8();
    e.B({0x65, 0x48, 0x83, 0x3C, 0x25});        // cmp qword gs:[slot],2
    e.D32(slotOff);
    e.B({0x02, 0x75});                          // jne done
    const size_t d2 = e.J8();
    e.B({0x83, 0xF8, 0x02, 0x72});              // cmp eax,2 ; jb done
    const size_t d3 = e.J8();
    e.B({0x83, 0x35});                          // xor dword [rip+toggle],1
    e.Rip(kToggle, 1);
    e.B({0x01});
    e.B({0x03, 0x05});                          // add eax,[rip+toggle]
    e.Rip(kToggle);
    e.B({0xD1, 0xE8});                          // shr eax,1
    e.B({0xFF, 0x05});                          // inc dword [rip+count]
    e.Rip(kCount);
    const size_t done = e.at;
    for (size_t d : {d1, d2, d3}) e.Fix(d, done);
    e.B({0xC3});                                // ret
    e.Fix(s1, e.at);
    e.JmpVia(kPGetFps);                         // stock: GetFps (its own fallback)
    if (e.at > kExit) return L;
    // ---- Exit ----
    e.at = kExit;
    e.SetSlot(slotOff, 0);
    if (intSlotOff) e.SetSlot(intSlotOff, 0);
    e.B({0x48, 0x8B, 0x5C, 0x24, 0x48});        // mov rbx,[rsp+48h] (the replaced mov rbx,[rsp+40h], one return address down)
    e.B({0xC3});                                // ret
    if (e.at > kIntA) return L;
    if (intSlotOff) {
        // IntA / IntB: cmp qword gs:[int],0 ; je stock ; mov r12d,dword gs:[int] ; ret ; stock: cvttss2si r12d,xmmN ; ret
        const uint8_t src[2] = {0xE4, 0xE6};    // modrm r12d <- xmm12 (REX 45) / xmm6 (REX 44)
        const uint8_t rex[2] = {0x45, 0x44};
        const size_t at[2] = {kIntA, kIntB};
        for (int i = 0; i < 2; ++i) {
            e.at = at[i];
            e.B({0x65, 0x48, 0x83, 0x3C, 0x25});
            e.D32(intSlotOff);
            e.B({0x00, 0x74, 0x0A});
            e.B({0x65, 0x44, 0x8B, 0x24, 0x25});
            e.D32(intSlotOff);
            e.B({0xC3});
            e.B({0xF3, rex[i], 0x0F, 0x2C, src[i]});
            e.B({0xC3});
            if (e.at > at[i] + 0x20) return L;
        }
        // IntC: cmp ; je stock ; mov esi,dword gs:[int] ; jmp tail ; stock: cvttss2si esi,xmm1 ; tail: test eax,eax ; ret
        e.at = kIntC;
        e.B({0x65, 0x48, 0x83, 0x3C, 0x25});
        e.D32(intSlotOff);
        e.B({0x00, 0x74, 0x0A});
        e.B({0x65, 0x8B, 0x34, 0x25});
        e.D32(intSlotOff);
        e.B({0xEB, 0x04});
        e.B({0xF3, 0x0F, 0x2C, 0xF1});
        e.B({0x85, 0xC0, 0xC3});
        if (e.at > kReal) return L;
        // Real: the AI step-factor getter for AiStepReal. The game keeps r9 live across its call to 27EC38 (27EB96 / 27EC0F
        // -> r9 = [char+3B0h] used after it; the original getter never touches r9), but a C++ function may clobber every
        // volatile register, so Real saves r9 around the C++ call (push r9 ; sub rsp,20h ; call [pReal] ; add rsp,20h ;
        // pop r9 ; ret). Entry rsp = 8 mod 16 (the game's call), so the C++ call is 16-aligned. Unwind data at kRealUnwind
        // (RtlAddFunctionTable by the installer): prolog 6 bytes, codes {6: UWOP_ALLOC_SMALL (20h-8)/8 = 3}, {2: PUSH_NONVOL r9}.
        e.at = kReal;
        e.B({0x41, 0x51, 0x48, 0x83, 0xEC, 0x20, 0xFF, 0x15});
        e.Rip(kPReal);
        e.B({0x48, 0x83, 0xC4, 0x20, 0x41, 0x59, 0xC3});
        if (e.at > kRealUnwind) return L;
        L.realEnd = e.at;
        e.at = kRealUnwind;
        e.B({0x01, 0x06, 0x02, 0x00, 0x06, 0x32, 0x02, 0x90});
        L.real = kReal;
        L.realUnwind = kRealUnwind;
        L.intA = kIntA;
        L.intB = kIntB;
        L.intC = kIntC;
    }
    L.gated = kGated;
    L.every = kEvery;
    L.fps = kFps;
    L.exit = kExit;
    L.size = e.at;
    L.ok = true;
    return L;
}

}  // namespace aitimer120_thunk

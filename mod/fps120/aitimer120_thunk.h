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
//   Rate   (AiStepReal, GH #219, aistepreal_calc.h RealRate; only with a third slot): 273EBE `mov eax,ecx ; cdq ;
//          idiv r12d ; mov ecx,eax` (the per-step approach rate d / n, reached only when n > 0) becomes `call Rate ; nop3`:
//          if the step-real slot is set (low dword = float bits of the step's real length in 1/60 s units, written by
//          AiStepReal; bit 32 = set), that length is above 1.0 and more than 0.02 from n (r12d): ecx = cvttss2si(ecx /
//          length); else the original idiv. Touches rax, rdx, xmm0..xmm2 and flags (all dead there: the idiv already
//          clobbers rax/rdx, the next xmm use is after the call at 273F2A). Exit clears the step-real slot too.
// The interval and step-int slots are two qwords of this module's static TLS (C++ thread_local, see ThreadSlots), reached
// as [[gs:[58h] + 8*_tls_index] + offset] (TEB ThreadLocalStoragePointer -> this module's block), so a step on another
// thread never sees this thread's value. The loader allocates the block zeroed in every thread (threads running at
// module load included): 0 = not set = stock. No TlsAlloc index: a process whose 64 TEB TlsSlots are all taken by other
// DLLs (report 200: AITIMER120 'no thread-local slot below 64') installs the same way (#174992).
// Each slot access loads the block pointer into a register the thunk may clobber at that point: rax (Gated / Every, before
// the jump to the getter that clobbers rax; Fps, before it loads fps), rbx (Exit, before its rbx load), the destination
// register (IntA/IntB r12, IntC rsi, before it is written).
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
constexpr size_t kOne = 0x38;      // float 1.0 (Rate: lengths up to 1 unit keep the game's divide)
constexpr size_t kTol = 0x3C;      // float 0.02 (Rate: a length within this of n keeps the game's divide)
constexpr size_t kGated = 0x40;
constexpr size_t kEvery = 0x100;
constexpr size_t kFps = 0x140;
constexpr size_t kExit = 0x200;
constexpr size_t kIntA = 0x240;
constexpr size_t kIntB = 0x280;
constexpr size_t kIntC = 0x2C0;
constexpr size_t kReal = 0x300;
constexpr size_t kRealUnwind = 0x320;  // UNWIND_INFO of Real (4-byte aligned)
constexpr size_t kRate = 0x340;
constexpr size_t kEnd = 0x3C0;
// AiClock120 (GH #333): the behaviour-clock thunk, built by BuildClock after Build (same page, above kEnd)
constexpr size_t kClock = 0x3C0;
constexpr size_t kClockEnd = 0x400;

// Where the two per-thread slots live: arrDisp = 8 * _tls_index (this module's entry in the TEB TLS pointer array),
// interval / stepInt = byte offsets of the two qwords inside this module's TLS block. ok = false: not usable.
struct Slots {
    uint32_t arrDisp = 0, interval = 0, stepInt = 0;
    uint32_t stepReal = 0;  // GH #219: offset of the step-real qword (0 = none: no Rate thunk)
    uint32_t clock = 0;     // GH #333: offset of the behaviour-clock qword (0 = none: no Clock thunk)
    bool ok = false;
};

// Register numbers used by the emitter
constexpr uint8_t kRax = 0, kRbx = 3, kRsi = 6, kR12 = 12, kR15 = 15;

struct Layout {
    size_t gated = 0, every = 0, fps = 0, exit = 0, intA = 0, intB = 0, intC = 0, real = 0, realEnd = 0, realUnwind = 0, size = 0;
    size_t rate = 0;  // GH #219 Rate thunk (0 = not built)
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
    // [base + disp32] memory operand with ModRM.reg = reg (low 3 bits); SIB when base is rsp/r12
    void Mem(uint8_t reg, uint8_t base, uint32_t disp) {
        page[at++] = (uint8_t)(0x80 | ((reg & 7) << 3) | (base & 7));
        if ((base & 7) == 4) page[at++] = 0x24;
        D32(disp);
    }
    // r = this module's TLS block of the running thread: mov r,gs:[58h] ; mov r,[r + 8*_tls_index]. No flags.
    void TlsBase(uint8_t r, const Slots& s) {
        B({0x65, (uint8_t)(0x48 | (r >= 8 ? 0x04 : 0)), 0x8B, (uint8_t)(0x04 | ((r & 7) << 3)), 0x25, 0x58, 0x00, 0x00, 0x00});
        B({(uint8_t)(0x48 | (r >= 8 ? 0x05 : 0)), 0x8B});
        Mem(r, r, s.arrDisp);
    }
    void StoreQ(uint8_t base, uint32_t disp, uint32_t v) {  // mov qword [base+disp], imm32 (no flags)
        B({(uint8_t)(0x48 | (base >= 8 ? 0x01 : 0)), 0xC7});
        Mem(0, base, disp);
        D32(v);
    }
    void CmpQ(uint8_t base, uint32_t disp, uint8_t v) {  // cmp qword [base+disp], imm8
        B({(uint8_t)(0x48 | (base >= 8 ? 0x01 : 0)), 0x83});
        Mem(7, base, disp);
        B({v});
    }
    void LoadD(uint8_t dst, uint8_t base, uint32_t disp) {  // mov dst32, dword [base+disp]
        const uint8_t rex = (uint8_t)(0x40 | (dst >= 8 ? 0x04 : 0) | (base >= 8 ? 0x01 : 0));
        if (rex != 0x40) B({rex});
        B({0x8B});
        Mem(dst, base, disp);
    }
    void SetSlot(const Slots& s, uint32_t v) {  // rax = TLS block ; mov qword [rax+interval], v
        TlsBase(kRax, s);
        StoreQ(kRax, s.interval, v);
    }
    void JmpVia(size_t ptrOff) {  // jmp qword ptr [rip+ptr]
        B({0xFF, 0x25});
        Rip(ptrOff);
    }
};
}  // namespace detail

// Slots for the qword thread_local variables of the calling module (interval, stepInt, optional stepReal), from the running
// thread's TLS block: tlsIndex = the module's _tls_index, block = gs:[58h][tlsIndex]. Every thread's block has the same layout.
inline Slots ThreadSlots(unsigned long tlsIndex, uintptr_t block, const void* interval, const void* stepInt,
                         const void* stepReal = nullptr, const void* clock = nullptr) {
    Slots s;
    if (!block || tlsIndex >= 0x10000000u) return s;
    const uintptr_t a = (uintptr_t)interval, b = (uintptr_t)stepInt, c = (uintptr_t)stepReal, k = (uintptr_t)clock;
    if (a < block || b < block || a - block > 0x7FFFFFF0u || b - block > 0x7FFFFFF0u || a == b) return s;
    if (c && (c <= block || c - block > 0x7FFFFFF0u || c == a || c == b)) return s;
    if (k && (k <= block || k - block > 0x7FFFFFF0u || k == a || k == b || k == c)) return s;
    s.arrDisp = (uint32_t)tlsIndex * 8u;
    s.interval = (uint32_t)(a - block);
    s.stepInt = (uint32_t)(b - block);
    s.stepReal = c ? (uint32_t)(c - block) : 0u;
    s.clock = k ? (uint32_t)(k - block) : 0u;
    s.ok = true;
    return s;
}

namespace detail {
// data block: the four callee/global pointers, toggle + count zeroed, switch on; the rest of the page int3
inline void EmitData(uint8_t* page, uintptr_t modeGlobal, uintptr_t fpsGlobal, uintptr_t getFps, uintptr_t step) {
    memset(page, 0xCC, kEnd);
    memcpy(page + kPMode, &modeGlobal, 8);
    memcpy(page + kPFps, &fpsGlobal, 8);
    memcpy(page + kPGetFps, &getFps, 8);
    memcpy(page + kPStep, &step, 8);
    memset(page + kToggle, 0, 8);
    page[kSwitch] = 1;
    const float one = 1.0f, tol = 0.02f;
    memcpy(page + kOne, &one, 4);
    memcpy(page + kTol, &tol, 4);
}

// Gated at kGated; false when it overruns kEvery
inline bool EmitGated(Em& e, const Slots& slots) {
    e.at = kGated;
    e.B({0x48, 0x8B, 0x81, 0xB0, 0x03, 0x00, 0x00});  // mov rax,[rcx+3B0h]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test rax,rax ; jz full
    const size_t f1 = e.J8();
    e.B({0x48, 0x8B, 0x40, 0x50});                    // mov rax,[rax+50h]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test ; jz full
    const size_t f2 = e.J8();
    e.B({0x83, 0xB8, 0xA4, 0x15, 0x00, 0x00, 0x01});  // cmp dword [rax+15A4h],1 (DLC2 +0x30)
    e.B({0x75});                                      // jne full
    const size_t f3 = e.J8();
    e.B({0x48, 0x8B, 0x05});                          // mov rax,[rip+pMode]
    e.Rip(kPMode);
    e.B({0x48, 0x8B, 0x00});                          // mov rax,[rax]
    e.B({0x48, 0x85, 0xC0, 0x74});                    // test ; jz full
    const size_t f4 = e.J8();
    e.B({0x80, 0x78, 0x1D, 0x00, 0x74});              // cmp byte [rax+1Dh],0 ; je full
    const size_t f5 = e.J8();
    e.SetSlot(slots, 2);
    e.JmpVia(kPStep);
    const size_t full = e.at;
    for (size_t f : {f1, f2, f3, f4, f5}) e.Fix(f, full);
    e.SetSlot(slots, 1);
    e.JmpVia(kPStep);
    return e.at <= kEvery;
}

// Every at kEvery; false when it overruns kFps
inline bool EmitEvery(Em& e, const Slots& slots) {
    e.at = kEvery;
    e.SetSlot(slots, 1);
    e.JmpVia(kPStep);
    return e.at <= kFps;
}

// Fps at kFps; false when it overruns kExit
// switch off or interval slot != 2: eax = [[pFps]+614h] (null object: tail-jump to GetFps). Else halve (odd fps
// alternating floor/ceil), unless fps < 2.
inline bool EmitFps(Em& e, const Slots& slots) {
    e.at = kFps;
    e.B({0x80, 0x3D});                          // cmp byte [rip+switch],0
    e.Rip(kSwitch, 1);
    e.B({0x00, 0x74});                          // je plain
    const size_t p1 = e.J8();
    e.TlsBase(kRax, slots);
    e.CmpQ(kRax, slots.interval, 2);            // cmp qword [rax+interval],2
    e.B({0x75});                                // jne plain
    const size_t p2 = e.J8();
    e.B({0x48, 0x8B, 0x05});                    // mov rax,[rip+pFps]
    e.Rip(kPFps);
    e.B({0x48, 0x8B, 0x00});                    // mov rax,[rax]
    e.B({0x48, 0x85, 0xC0, 0x74});              // test ; jz stock
    const size_t s1 = e.J8();
    e.B({0x8B, 0x80, 0x1C, 0x06, 0x00, 0x00});  // mov eax,[rax+61Ch] (DLC2 +8)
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
    e.Fix(d3, e.at);
    e.B({0xC3});                                // done: ret
    const size_t plain = e.at;
    e.Fix(p1, plain);
    e.Fix(p2, plain);
    e.B({0x48, 0x8B, 0x05});                    // plain: mov rax,[rip+pFps]
    e.Rip(kPFps);
    e.B({0x48, 0x8B, 0x00});                    // mov rax,[rax]
    e.B({0x48, 0x85, 0xC0, 0x74});              // test ; jz stock
    const size_t s2 = e.J8();
    e.B({0x8B, 0x80, 0x1C, 0x06, 0x00, 0x00});  // mov eax,[rax+61Ch] (DLC2 +8)
    e.B({0xC3});                                // ret
    e.Fix(s1, e.at);
    e.Fix(s2, e.at);
    e.JmpVia(kPGetFps);                         // stock: GetFps (its own fallback)
    return e.at <= kExit;
}

// Exit at kExit (withInt: also clears the step-int slot); false when it overruns kIntA
inline bool EmitExit(Em& e, const Slots& slots, bool withInt) {
    e.at = kExit;
    e.TlsBase(kRbx, slots);                     // rbx is reloaded below: free here
    e.StoreQ(kRbx, slots.interval, 0);
    if (withInt) e.StoreQ(kRbx, slots.stepInt, 0);
    if (withInt && slots.stepReal) e.StoreQ(kRbx, slots.stepReal, 0);
    e.B({0x48, 0x8B, 0x5C, 0x24, 0x48});        // mov rbx,[rsp+48h] (the replaced mov rbx,[rsp+40h], one return address down)
    e.B({0xC3});                                // ret
    return e.at <= kIntA;
}

// IntA / IntB / IntC (AiStepReal); false when one overruns its block
inline bool EmitInts(Em& e, const Slots& slots) {
    // IntA (r12d <- xmm12) / IntB (r15d <- xmm6, DLC2): dst = TLS block ; cmp qword [dst+int],0 ; je stock ;
    // mov dst32,[dst+int] ; ret ; stock: cvttss2si dst32,xmmN ; ret
    const uint8_t dstReg[2] = {kR12, kR15};
    const uint8_t src[2] = {0xE4, 0xFE};    // modrm r12d <- xmm12 (REX 45) / r15d <- xmm6 (REX 44)
    const uint8_t rex[2] = {0x45, 0x44};
    const size_t at[2] = {kIntA, kIntB};
    for (int i = 0; i < 2; ++i) {
        e.at = at[i];
        e.TlsBase(dstReg[i], slots);
        e.CmpQ(dstReg[i], slots.stepInt, 0);
        e.B({0x74});
        const size_t st = e.J8();
        e.LoadD(dstReg[i], dstReg[i], slots.stepInt);
        e.B({0xC3});
        e.Fix(st, e.at);
        e.B({0xF3, rex[i], 0x0F, 0x2C, src[i]});
        e.B({0xC3});
        if (e.at > at[i] + 0x40) return false;
    }
    // IntC: rsi = TLS block ; cmp ; je stock ; mov esi,[rsi+int] ; jmp tail ; stock: cvttss2si esi,xmm1 ;
    //       tail: test eax,eax ; ret
    e.at = kIntC;
    e.TlsBase(kRsi, slots);
    e.CmpQ(kRsi, slots.stepInt, 0);
    e.B({0x74});
    const size_t sc = e.J8();
    e.LoadD(kRsi, kRsi, slots.stepInt);
    e.B({0xEB, 0x04});
    e.Fix(sc, e.at);
    e.B({0xF3, 0x0F, 0x2C, 0xF1});
    e.B({0x85, 0xC0, 0xC3});
    return e.at <= kReal;
}

// Real + its unwind data (AiStepReal); fills L.real / realEnd / realUnwind / intA..intC; false when it overruns kRealUnwind
inline bool EmitReal(Em& e, Layout& L) {
    // Real: the AI step-factor getter for AiStepReal. The game keeps r9 live across its call to 27EC38 (27EB96 / 27EC0F
    // -> r9 = [char+3B0h] used after it; the original getter never touches r9), but a C++ function may clobber every
    // volatile register, so Real saves r9 around the C++ call (push r9 ; sub rsp,20h ; call [pReal] ; add rsp,20h ;
    // pop r9 ; ret). Entry rsp = 8 mod 16 (the game's call), so the C++ call is 16-aligned. Unwind data at kRealUnwind
    // (RtlAddFunctionTable by the installer): prolog 6 bytes, codes {6: UWOP_ALLOC_SMALL (20h-8)/8 = 3}, {2: PUSH_NONVOL r9}.
    e.at = kReal;
    e.B({0x41, 0x51, 0x48, 0x83, 0xEC, 0x20, 0xFF, 0x15});
    e.Rip(kPReal);
    e.B({0x48, 0x83, 0xC4, 0x20, 0x41, 0x59, 0xC3});
    if (e.at > kRealUnwind) return false;
    L.realEnd = e.at;
    e.at = kRealUnwind;
    e.B({0x01, 0x06, 0x02, 0x00, 0x06, 0x32, 0x02, 0x90});
    L.real = kReal;
    L.realUnwind = kRealUnwind;
    L.intA = kIntA;
    L.intB = kIntB;
    L.intC = kIntC;
    return true;
}

// Rate at kRate (AiStepReal, GH #219; only with a step-real slot); fills L.rate; false when it overruns kEnd
inline bool EmitRate(Em& e, const Slots& slots, Layout& L) {
    // Rate (GH #219): rax = TLS block ; cmp qword [rax+real],0 ; je stock ; movss xmm0,[rax+real] ;
    // comiss xmm0,[rip+one] ; jbe stock (<= 1 unit or NaN) ; xmm1 = |(float)r12d - xmm0| (cvtsi2ss, subss,
    // xorps/subss, maxss) ; comiss xmm1,[rip+tol] ; jbe stock ; cvtsi2ss xmm1,ecx ; divss xmm1,xmm0 ;
    // cvttss2si ecx,xmm1 ; ret ; stock: mov eax,ecx ; cdq ; idiv r12d ; mov ecx,eax ; ret
    e.at = kRate;
    e.TlsBase(kRax, slots);
    e.CmpQ(kRax, slots.stepReal, 0);
    e.B({0x74});
    const size_t r1 = e.J8();
    e.B({0xF3, 0x0F, 0x10});
    e.Mem(0, kRax, slots.stepReal);
    e.B({0x0F, 0x2F, 0x05});
    e.Rip(kOne);
    e.B({0x76});
    const size_t r2 = e.J8();
    e.B({0xF3, 0x41, 0x0F, 0x2A, 0xCF});  // cvtsi2ss xmm1,r15d (DLC2: r12d->r15d)
    e.B({0xF3, 0x0F, 0x5C, 0xC8});        // subss xmm1,xmm0
    e.B({0x0F, 0x57, 0xD2});              // xorps xmm2,xmm2
    e.B({0xF3, 0x0F, 0x5C, 0xD1});        // subss xmm2,xmm1
    e.B({0xF3, 0x0F, 0x5F, 0xCA});        // maxss xmm1,xmm2
    e.B({0x0F, 0x2F, 0x0D});              // comiss xmm1,[rip+tol]
    e.Rip(kTol);
    e.B({0x76});                          // jbe stock
    const size_t r3 = e.J8();
    e.B({0xF3, 0x0F, 0x2A, 0xC9, 0xF3, 0x0F, 0x5E, 0xC8, 0xF3, 0x0F, 0x2C, 0xC9, 0xC3});
    e.Fix(r1, e.at);
    e.Fix(r2, e.at);
    e.Fix(r3, e.at);
    e.B({0x8B, 0xC1, 0x99, 0x41, 0xF7, 0xFF, 0x8B, 0xC8, 0xC3});  // idiv r15d (DLC2: r12d->r15d)
    if (e.at > kEnd) return false;
    L.rate = kRate;
    return true;
}
}  // namespace detail

// Writes data + code into page (>= kEnd bytes, executable). modeGlobal/fpsGlobal = addresses of the game's two global
// pointers; getFps / step = the original callees. slots = the two per-thread qwords; withInt = also the AiStepReal thunks.
inline Layout Build(uint8_t* page, uintptr_t modeGlobal, uintptr_t fpsGlobal, uintptr_t getFps, uintptr_t step, const Slots& slots,
                    bool withInt = false) {
    Layout L;
    if (!page || !slots.ok) return L;
    detail::EmitData(page, modeGlobal, fpsGlobal, getFps, step);
    detail::Em e{page, kGated};
    if (!detail::EmitGated(e, slots) || !detail::EmitEvery(e, slots) || !detail::EmitFps(e, slots) ||
        !detail::EmitExit(e, slots, withInt))
        return L;
    if (withInt && (!detail::EmitInts(e, slots) || !detail::EmitReal(e, L))) return L;
    if (withInt && slots.stepReal && !detail::EmitRate(e, slots, L)) return L;
    L.gated = kGated;
    L.every = kEvery;
    L.fps = kFps;
    L.exit = kExit;
    L.size = e.at;
    L.ok = true;
    return L;
}

// GH #333 AiClock120: the behaviour clock. The AI update (v2.02 27CC04, DLC2 2071xx) ends its per-step bookkeeping with
//   mov eax,[chr+8DCh/8F0h] ; add eax,[C+84h]   (or just mov eax,[C+84h] when the character is gone)
//   add [C+1AB8h/1AF8h],eax                     <- site (6 bytes, rdi = C)
// C+1AB8/1AF8 is the clock of the current behaviour (notes/boss-ai-pacing.md BA9f: frames in the behaviour, reset on every
// behaviour change; the move / strafe / wait behaviours end when it passes data constants such as 300 / 480 / 600 = 5 / 8 /
// 10 s). C+84h is 1 per AI step (2 at the 30 fps cap), [chr+8F0h] the frames the character spent frozen since its last step.
// So the clock counts AI steps, not time: at the 120 fps cap the half-rate gate runs a character's step only every 2nd frame,
// so the clock gains fps / 2 per second (54/s at 108 fps, 33/s at 66 fps) instead of 60 and every clock-ended behaviour lasts
// 120 / fps times as long. None of AiTimer120's six float timers, AiStepReal's three truncations or GroupTimer120 covers it.
// The site becomes `call Clock ; nop`. Clock (r11 = scratch: dead at the site on every build the pattern matches, the next
// reads are the calls that clobber it; flags dead: the comiss after the site sets them first):
//   r11 = TLS block ; if (qword [r11+clock] != 0) { eax += [r11+clock].lo - [rdi+84h] ; qword [r11+clock] = 0 }
//   add [rdi+disp],eax ; ret
// The clock slot is written by the step getter wrapper for every AI step (bit 32 = set, low dword = the whole 1/60 s units the
// half-rate step covered, carried per character), 0 for every other step, and consumed here, so a site reached outside an
// AI step keeps the game's add. False when the slot or disp is missing or the code overruns kClockEnd.
// The bytes around the clock site (the site = `add [rdi+disp32],eax`, kClockBack bytes into kClockBytes):
//   mov eax,[rax+8DCh] ; add eax,[rdi+84h] ; jmp +6 ; mov eax,[rdi+84h] ; add [rdi+1AB8h],eax ; movss xmm2,[rdi+192Ch] ;
//   mov r9b,r13b
// Only the three field displacements are masked (8DC/8F0, 1AB8/1AF8, 192C/195C on v2.02 / DLC2). The trailing movss and
// mov r9b prove that r11 and the flags are not read before the next instruction that rewrites them. Returns the clock
// field displacement, 0 = not this code.
constexpr size_t kClockBack = 0x14;
constexpr uint8_t kClockBytes[] = {0x8B, 0x80, 0xFF, 0xFF, 0x00, 0x00, 0x03, 0x87, 0x84, 0x00, 0x00, 0x00, 0xEB,
                                   0x06, 0x8B, 0x87, 0x84, 0x00, 0x00, 0x00, 0x01, 0x87, 0xFF, 0xFF, 0x00, 0x00,
                                   0xF3, 0x0F, 0x10, 0x97, 0xFF, 0xFF, 0x00, 0x00, 0x45, 0x8A, 0xCD};
constexpr bool kClockMask[] = {1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1,
                               1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1};
static_assert(sizeof kClockBytes == sizeof kClockMask, "clock mask");
inline uint32_t ClockSiteDisp(const uint8_t* site) {
    if (!site) return 0;
    const uint8_t* p = site - kClockBack;
    for (size_t i = 0; i < sizeof kClockBytes; ++i)
        if (kClockMask[i] && p[i] != kClockBytes[i]) return 0;
    uint32_t d;
    memcpy(&d, site + 2, 4);
    return d >= 0x1000 && d < 0x4000 ? d : 0;
}

inline bool BuildClock(uint8_t* page, const Slots& slots, uint32_t clockDisp, size_t* at = nullptr) {
    if (!page || !slots.ok || !slots.clock || clockDisp < 0x100 || clockDisp > 0x10000) return false;
    detail::Em e{page, kClock};
    memset(page + kClock, 0xCC, kClockEnd - kClock);
    constexpr uint8_t kR11 = 11;
    e.TlsBase(kR11, slots);                                   // mov r11,gs:[58h] ; mov r11,[r11+arr]
    e.CmpQ(kR11, slots.clock, 0);                             // cmp qword [r11+clock],0
    e.B({0x74});                                              // je stock
    const size_t st = e.J8();
    e.B({0x2B, 0x87, 0x84, 0x00, 0x00, 0x00});                // sub eax,[rdi+84h]
    e.B({0x41, 0x03});                                        // add eax,dword [r11+clock]
    e.Mem(0, kR11, slots.clock);
    e.StoreQ(kR11, slots.clock, 0);                           // mov qword [r11+clock],0 (consumed)
    e.Fix(st, e.at);
    e.B({0x01, 0x87});                                        // stock: add [rdi+disp],eax
    e.D32(clockDisp);
    e.B({0xC3});
    if (e.at > kClockEnd) return false;
    if (at) *at = kClock;
    return true;
}

}  // namespace aitimer120_thunk

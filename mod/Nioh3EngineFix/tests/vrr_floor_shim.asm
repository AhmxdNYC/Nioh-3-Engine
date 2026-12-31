; vrr_floor_shim.asm - calls caveFps with its register contract (rdi = G, r8d = tier, eax = G[620]). Test only.
OPTION CASEMAP:NONE
EXTERN caveFps:PROC
EXTERN caveHold:PROC
EXTERN caveTick:PROC
EXTERN caveTickGate:PROC
PUBLIC CallFps, CallFpsOvr, CallHold, CallTick, CallTickGate, TickClobber, StubGetter
EXTERN g_stubAl:DWORD
.code
; uint32_t CallFps(void* g, uint32_t tier) -> r8d after the cave: the game hands it to SetFrameMode right after P1
CallFps PROC FRAME
    push    rdi
    .pushreg rdi
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     rdi, rcx
    mov     r8d, edx
    mov     eax, edx
    call    caveFps
    mov     eax, r8d
    add     rsp, 20h
    pop     rdi
    ret
CallFps ENDP
; uint32_t CallFpsOvr(void* g, uint32_t tier, uint32_t g620) -> returns 0 (GH #155: the game's tier override in eax)
CallFpsOvr PROC FRAME
    push    rdi
    .pushreg rdi
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     rdi, rcx
    mov     eax, r8d
    mov     r8d, edx
    call    caveFps
    xor     eax, eax
    add     rsp, 20h
    pop     rdi
    ret
CallFpsOvr ENDP
; uint32_t CallHold(void* entry) -> ecx after caveHold (rbx = entry, the P10 contract); rax must survive
CallHold PROC FRAME
    push    rbx
    .pushreg rbx
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     rbx, rcx
    mov     eax, 0A5A5A5A5h
    call    caveHold
    cmp     eax, 0A5A5A5A5h
    jne     hBad
    mov     eax, ecx
    jmp     hOut
hBad:
    mov     eax, 0FFFFFFFFh
hOut:
    add     rsp, 20h
    pop     rbx
    ret
CallHold ENDP
; uint32_t CallTick() -> ebx after caveTick (T1 / T2 contract: esi = 1, r11d = 0; rdx, r8..r11 must survive), ~0 = a register changed
CallTick PROC FRAME
    push    rbx
    .pushreg rbx
    push    rsi
    .pushreg rsi
    sub     rsp, 28h
    .allocstack 28h
    .endprolog
    mov     esi, 1
    xor     r11d, r11d
    mov     edx, 11h
    mov     r8d, 22h
    mov     r9d, 33h
    mov     r10d, 44h
    mov     ebx, 77h
    mov     eax, dword ptr [g_stubAl]           ; what the game's getter call left in al
    call    caveTick
    mov     eax, ebx
    cmp     edx, 11h
    jne     tBad
    cmp     r8d, 22h
    jne     tBad
    cmp     r9d, 33h
    jne     tBad
    cmp     r10d, 44h
    jne     tBad
    test    r11d, r11d
    jne     tBad
    cmp     esi, 1
    je      tOut
tBad:
    mov     eax, 0FFFFFFFFh
tOut:
    add     rsp, 28h
    pop     rsi
    pop     rbx
    ret
CallTick ENDP
; uint32_t CallTickGate() -> al
CallTickGate PROC FRAME
    sub     rsp, 28h
    .allocstack 28h
    .endprolog
    call    caveTickGate
    movzx   eax, al
    add     rsp, 28h
    ret
CallTickGate ENDP
; the game's getter: a leaf that changes rax and rcx only
StubGetter PROC
    mov     eax, dword ptr [g_stubAl]
    xor     ecx, ecx
    ret
StubGetter ENDP
; a tick_fn that wipes every volatile register caveFps has to give back
TickClobber PROC
    mov     eax, 0DEADh
    mov     ecx, eax
    mov     edx, eax
    mov     r8d, eax
    mov     r9d, eax
    mov     r10d, eax
    mov     r11d, eax
    pxor    xmm0, xmm0
    pxor    xmm1, xmm1
    pxor    xmm2, xmm2
    pxor    xmm3, xmm3
    pxor    xmm4, xmm4
    pxor    xmm5, xmm5
    ret
TickClobber ENDP
END

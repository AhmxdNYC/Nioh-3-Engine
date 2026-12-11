; wkgate.asm - WK job-system wake gate (notes\job-system.md 2a), split out of caves.asm (#183411) so
; tests\wkgate_harness.cpp can link it alone. Site 40A4C `mov rcx,[r15+440h]` (7 B) -> call + nop2.
;
; Skips the SetEvent of the "wake one more worker" step when no queue of this pool holds work (the woken worker
; would find nothing). Skip path = the stock "no sleeper found" path: resumes at 40B10 with r8 = 0.
; Keep path executes the displaced instruction. Preserves every register and the flags.
;
; #183411 lost-wake fix (notes\wk-race-183255.md): a push (JobPushToOwner 3FAD8 / JobPushLocal 417A0) CAS-pushes the
; job onto w+418h[prio] (3FB6B) BEFORE it sets the bitmap bit in w+448h (3FB87), and the pop side clears a bit before
; it re-checks its head (40970..409B5). So "every bitmap 0" does not mean "no work": a job can sit in a list with its bit
; still clear. The old gate skipped on bitmaps alone and could drop the only wake (0.4-1.4 s all-idle stalls, #183249).
; Now, before skipping, the gate re-reads every worker's 128 list heads; a non-zero head qword is a queued job (empty =
; whole qword 0: JobWorkerPoll 40800 `test rcx,rcx` at 40930; a pushed head is (tag << 32) | self-relative index,
; index never 0). Any non-empty head -> keep the wake (counted in wk_rescued). The re-check runs only on the skip path.
; x86 keeps our loads in order and the pusher's head CAS precedes its bit CAS, so a push whose bit we missed has its
; head visible to the re-check unless it lands after it, which is the same race stock has.

OPTION CASEMAP:NONE

EXTERN ws_enable:DWORD, ws_ret:QWORD, ws_chk:QWORD

PUBLIC caveWakeGate, wk_enable, wk_skipped, wk_kept, wk_rescued

WK_HEADS EQU 128

.data
ALIGN 4
wk_enable  DD 0
wk_skipped DD 0
wk_kept    DD 0
wk_rescued DD 0         ; #183411 skips turned into keeps by the list-head re-check (bitmaps 0, a head non-empty)
.code
caveWakeGate PROC
    pushfq
    push    rax
    push    rdx
    push    r8
    push    r9
    ; WS (1.3.0): split the wake checks by the caller of JobWorkerPoll 40800. Its frame is 8 pushes + 68h, so its
    ; return address is at site rsp + 0A8h = [rsp + 0D8h] here (call 8 + pushfq + 4 pushes = 30h).
    cmp     dword ptr [ws_enable], 0
    je      wsNoSplit
    mov     rax, qword ptr [rsp+0D8h]
    mov     edx, 3
    cmp     rax, qword ptr [ws_ret]
    jne     @F
    xor     edx, edx
@@:
    cmp     rax, qword ptr [ws_ret+8]
    jne     @F
    mov     edx, 1
@@:
    cmp     rax, qword ptr [ws_ret+10h]
    jne     @F
    mov     edx, 2
@@:
    shl     edx, 6
    lea     rax, ws_chk
    lock inc qword ptr [rax+rdx]
wsNoSplit:
    cmp     dword ptr [wk_enable], 0
    je      wkKeep
    mov     rax, [r15+440h]
    mov     r8d, dword ptr [rax+28h]
    mov     rax, [rax+10h]
    test    r8d, r8d
    jle     wkKeepC
wkScan:
    mov     rdx, [rax+448h]
    test    rdx, rdx
    je      wkNext
    mov     r9d, dword ptr [rdx]
    or      r9d, dword ptr [rdx+4]
    or      r9d, dword ptr [rdx+8]
    or      r9d, dword ptr [rdx+0Ch]
    jne     wkKeepC
wkNext:
    add     rax, 458h
    dec     r8d
    jne     wkScan
    ; #183411 every bitmap read 0: re-check the list heads themselves before dropping the wake.
    mov     rax, [r15+440h]
    mov     r8d, dword ptr [rax+28h]
    mov     rax, [rax+10h]
wkHeadW:
    mov     rdx, [rax+418h]
    test    rdx, rdx
    je      wkHeadNextW
    mov     r9d, WK_HEADS
wkHead:
    cmp     qword ptr [rdx], 0
    jne     wkRescue
    add     rdx, 8
    dec     r9d
    jne     wkHead
wkHeadNextW:
    add     rax, 458h
    dec     r8d
    jne     wkHeadW
    lock inc dword ptr [wk_skipped]
    add     qword ptr [rsp+28h], 0BFh          ; return 40A51 -> 40B10
    mov     qword ptr [rsp+8], 0               ; saved r8 := 0 (its value on the stock path)
    pop     r9
    pop     r8
    pop     rdx
    pop     rax
    popfq
    ret
wkRescue:
    lock inc dword ptr [wk_rescued]
wkKeepC:
    lock inc dword ptr [wk_kept]
wkKeep:
    pop     r9
    pop     r8
    pop     rdx
    pop     rax
    popfq
    mov     rcx, [r15+440h]
    ret
caveWakeGate ENDP

END

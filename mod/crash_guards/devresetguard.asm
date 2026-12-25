; devresetguard.asm - DeviceResetGuard thunks ([General] DeviceResetGuard = 1; GitHub #215 / #216; devresetguard.h).
; Each game site becomes `call <near stub>` (+ NOP pad); the near stub is `jmp [rip+0]; dq thunk`.
;
;   drgRs   site 1350CB0 (7 bytes)  `mov byte [rdi+138h],0` after `call 226D140`; al = reset result, rdi = watcher,
;           rdx live (loaded at 1350CA9, tested at 1350CB7). rax/rcx/r8-r11 and the flags are dead after the site
;           (1350CB7 test, 1350CBC/1350CC6 reload rax/rcx). The watcher saved byte 139h at its [rsp+39h].
;   drgPre  site 1A746EE (6 bytes)  `call qword [rax+100h]` (rcx = renderer [r13+F8h], rax = its vtable): tail-jumps to
;           the game's method (which returns to our pad NOP, then 1A746F4), or returns at once while the device
;           [rcx+70h] has no command stream (+3C30h), or (after a failed reset, drg_down) no swapchain (+4278h).
;           Result unused (1A746F4 xor edx,edx).
;           Leaf code; r10 is volatile across the original call anyway.
;   drgRfbSwap  site 4A532E (7 bytes)  RenderFrameBegin `mov rcx,[rcx+4278h]` (rcx = global GfxDevice, non-null) before
;           4A5335 `mov rax,[rcx]` (#216 crash on a null swapchain). Null swapchain: return to 4A5359, the game's own
;           path when there is no device (4A532C je 4A5359, rcx = 0 there too). Otherwise return to the 2-byte pad.
;           Leaf code: only rcx and the flags change (4A5335 / 4A5359 read no flags).
;   drgRfbDev   site 4A5461 (7 bytes)  RenderFrameBegin `mov rbp,[rbx+70h]; test rbp,rbp` (rbx = renderer), followed by
;           4A5468 `je 4A56C4`, the game's own "no device" exit (al = r15b = 0: frame end + Present skipped). A device
;           with no command stream (+3C30h / cursor +3C40h null, #215 crash at 2526D1) or, after a failed reset
;           (drg_down), no swapchain is reported as "no device" (rbp = 0, ZF = 1). Leaf code: rbp and flags only.
;           These two run AFTER the display watcher in the same frame (3D1F20 -> 3254E38 listener -> 12399D0 ->
;           1350210 -> 226D140 comes before 3D2115 -> RenderFrameBegin), so they also catch the frame that failed.
;   drgPostA site 1A74A0B (7 bytes) `call qword [r8+88h]` (r8 = vtable of r15, rcx = r15, edx = 0), then 1A74A12 jmp.
;   drgPostB site 1A74A24 (6 bytes) `call qword [rax+88h]` (rax = vtable of r15, rcx = r15, edx = 0), then 1A74A2A
;           reloads rax. The post-frame submit-queue flush (3D2198 -> 3D2650 -> 3D2CE8 divides by the device's
;           resource table size GfxDevice+3C18h, 0 after the teardown: GH #227 crash at 3D2D09). r13 = engine (the loop
;           reads [r13+3B8h] just before). Tail-jumps to the method, or returns at once while the device [[r13+F8h]+70h]
;           has no command stream / cursor, or (after a failed reset, drg_down) no swapchain. Result unused.
;           Leaf code: r10 / r11 are volatile across the original call.

;   drgFlush site 2F00A82 (7 bytes) `lea rdx,[rcx+588h]` in 2F00A74 (tail-jumped from 2EEDDEC inside teardown 2EEC4C8)
;           when [rcx+580h] == 0. After a failed reset's first teardown (2F00BC4 -> 2F00F3A / 2F14364), [rcx+580h],
;           ring entries [rcx+5B0h] ([rcx+5A0h+10h]) and waiter [rcx+588h] are already 0 while ring head/tail are 0
;           (not -1), so retry 1 crashes at 2F13EA5 read 0x8 (GH #256). Skip 2F14328 when ring entries or waiter are
;           null by dropping the site call return and returning directly to 2EEC506 (2F00A74 has no stack frame).

EXTERN DrgResetResult:PROC

PUBLIC drgRs, drgRsOlder, drgPre, drgRfbSwap, drgRfbDev, drgPostA, drgPostB, drgFlush, drg_skipPre, drg_skipRfb, drg_skipPost, drg_skipFlush, drg_down

drgdata SEGMENT ALIGN(64) READ WRITE 'DATA'
drg_skipPre DQ 0        ; renderer pre-frame calls skipped (torn-down device)
drg_skipRfb DQ 0        ; RenderFrameBegin calls that took the game's own no-device / no-swapchain path (torn device)
drg_down    DD 0        ; 1 from a failed reset until a successful one (set by devresetguard.cpp)
            DD 0
drg_skipPost DQ 0       ; post-frame submit-queue flushes skipped (torn-down device, GH #227)
drg_skipFlush DQ 0      ; double-teardown ring flushes skipped on retry (GH #256)
drgdata ENDS

.code
drgRs PROC FRAME
    push    rdx
    .pushreg rdx
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     byte ptr [rbx+138h], 0                  ; the original instruction (DLC2: rdi->rbx)
    mov     rcx, rbx                                ; watcher
    movzx   edx, al                                 ; reset result
    movzx   r8d, byte ptr [rsp+69h]                 ; watcher's [rsp+39h] (its rsp = our entry rsp + 8 = rsp + 30h)
    mov     r9, r15                                 ; watcher's arg2 (renderer, preserved across 226D140; GH #257)
    call    DrgResetResult
    add     rsp, 20h
    pop     rdx
    ret
drgRs ENDP

; The same site on game 2.02: the watcher is in rdi there.
drgRsOlder PROC FRAME
    push    rdx
    .pushreg rdx
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     byte ptr [rdi+138h], 0                  ; the original instruction
    mov     rcx, rdi                                ; watcher
    movzx   edx, al                                 ; reset result
    movzx   r8d, byte ptr [rsp+69h]                 ; watcher's [rsp+39h] (its rsp = our entry rsp + 8 = rsp + 30h)
    mov     r9, r15                                 ; watcher's arg2 (renderer, preserved across 226D140; GH #257)
    call    DrgResetResult
    add     rsp, 20h
    pop     rdx
    ret
drgRsOlder ENDP

drgPre PROC
    mov     r10, qword ptr [rcx+70h]                ; GfxDevice
    test    r10, r10
    jz      pre_go                                  ; no device at all: stock (the game's own checks)
    cmp     qword ptr [r10+3C30h], 0
    je      pre_skip
    cmp     qword ptr [r10+3C40h], 0                ; stream cursor (GH #224)
    je      pre_skip
    cmp     dword ptr [drg_down], 0
    je      pre_go
    cmp     qword ptr [r10+4278h], 0
    je      pre_skip
pre_go:
    jmp     qword ptr [rax+100h]                    ; the original call (returns to our caller)
pre_skip:
    lock inc qword ptr [drg_skipPre]
    ret
drgPre ENDP

drgRfbSwap PROC
    mov     rcx, qword ptr [rcx+4278h]              ; the original instruction
    test    rcx, rcx
    jz      swap_skip
    ret                                             ; to the pad, then 4A5335
swap_skip:
    lock inc qword ptr [drg_skipRfb]
    add     qword ptr [rsp], 26h                    ; 4A5333 + 26h = 4A5359 (the game's own no-device path)
    ret
drgRfbSwap ENDP

drgRfbDev PROC
    mov     rbp, qword ptr [rbx+70h]                ; the original load
    test    rbp, rbp
    jz      dev_out                                 ; no device: ZF = 1, stock exit
    cmp     qword ptr [rbp+3C30h], 0
    je      dev_torn
    cmp     qword ptr [rbp+3C40h], 0
    je      dev_torn
    cmp     dword ptr [drg_down], 0
    je      dev_live
    cmp     qword ptr [rbp+4278h], 0
    je      dev_torn
dev_live:
    test    rbp, rbp                                ; ZF = 0 (as the original test)
dev_out:
    ret
dev_torn:
    lock inc qword ptr [drg_skipRfb]
    xor     ebp, ebp                                ; rbp = 0, ZF = 1: 4A5468 takes the game's no-device exit
    ret
drgRfbDev ENDP

; r10 = 1 when the device of engine r13 is torn down (same rule as drgPre), else 0. Uses r10 / r11 and the flags.
POST_TORN MACRO
    LOCAL torn, live, done
    mov     r10, qword ptr [r13+0F8h]               ; renderer
    test    r10, r10
    jz      live
    mov     r10, qword ptr [r10+70h]                ; GfxDevice
    test    r10, r10
    jz      live                                    ; no device at all: stock (the game's own checks)
    cmp     qword ptr [r10+3C30h], 0
    je      torn
    cmp     qword ptr [r10+3C40h], 0
    je      torn
    cmp     dword ptr [drg_down], 0
    je      live
    cmp     qword ptr [r10+4278h], 0
    je      torn
live:
    xor     r10d, r10d
    jmp     done
torn:
    mov     r10d, 1
done:
ENDM

drgPostA PROC
    POST_TORN
    test    r10d, r10d
    jnz     postA_skip
    jmp     qword ptr [r8+88h]                      ; the original call (returns to our caller's pad)
postA_skip:
    lock inc qword ptr [drg_skipPost]
    ret
drgPostA ENDP

drgPostB PROC
    POST_TORN
    test    r10d, r10d
    jnz     postB_skip
    jmp     qword ptr [rax+88h]                     ; the original call
postB_skip:
    lock inc qword ptr [drg_skipPost]
    ret
drgPostB ENDP

drgFlush PROC
    cmp     qword ptr [rcx+5B0h], 0                 ; ring entries ([rcx+5A0h+10h]): null after teardown 2F143CF
    je      flush_skip
    cmp     qword ptr [rcx+588h], 0                 ; waiter vtable ([rcx+588h]): null after teardown
    je      flush_skip
    lea     rdx, [rcx+588h]                         ; the original instruction
    ret                                             ; to the pad, then 2F00A89 `add rcx,5A0h; jmp 2F14328`
flush_skip:
    lock inc qword ptr [drg_skipFlush]
    add     rsp, 8                                  ; 2F00A74 has no stack frame (tail-jumped from 2EEDDEC)
    ret                                             ; return cleanly to 2EEC506
drgFlush ENDP

END

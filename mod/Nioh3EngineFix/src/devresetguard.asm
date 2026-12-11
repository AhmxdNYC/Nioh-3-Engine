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

EXTERN DrgResetResult:PROC

PUBLIC drgRs, drgPre, drg_skipPre, drg_down

drgdata SEGMENT ALIGN(64) READ WRITE 'DATA'
drg_skipPre DQ 0        ; renderer pre-frame calls skipped (torn-down device)
drg_down    DD 0        ; 1 from a failed reset until a successful one (set by devresetguard.cpp)
            DD 0
drgdata ENDS

.code
drgRs PROC FRAME
    push    rdx
    .pushreg rdx
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     byte ptr [rdi+138h], 0                  ; the original instruction
    mov     rcx, rdi                                ; watcher
    movzx   edx, al                                 ; reset result
    movzx   r8d, byte ptr [rsp+69h]                 ; watcher's [rsp+39h] (its rsp = our entry rsp + 8 = rsp + 30h)
    call    DrgResetResult
    add     rsp, 20h
    pop     rdx
    ret
drgRs ENDP

drgPre PROC
    mov     r10, qword ptr [rcx+70h]                ; GfxDevice
    test    r10, r10
    jz      pre_go                                  ; no device at all: stock (the game's own checks)
    cmp     qword ptr [r10+3C30h], 0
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

END

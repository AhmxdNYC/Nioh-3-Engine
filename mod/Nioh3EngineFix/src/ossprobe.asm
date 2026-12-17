; ossprobe.asm - timing thunks for ossprobe.cpp (#152382/#152387/#152396/#152446/#152416). Reached by "jmp" from a near stub that an
; E8 call site was retargeted to, so [rsp] = the call site's return address. Enter(id, regs, retSlot) runs with every
; argument register (rcx/rdx/r8/r9, r10/r11, xmm0-3) saved and restored; then the return address is dropped and the
; original callee is CALLed with the stack laid out exactly as the game's own call left it (stack args unchanged). After
; it returns, Exit(id) runs with rax/rdx/r10/r11/xmm0 preserved, and we jmp to the original return address.
; No unwind data: an exception unwinding through the callee would not find its caller (probe builds only, default off).

EXTERN ossprobe_Enter:PROC
EXTERN ossprobe_Exit:PROC

PUBLIC oss_callee
PUBLIC oss_ret
PUBLIC oss_thunk0
PUBLIC oss_thunk1
PUBLIC oss_thunk2
PUBLIC oss_thunk3
PUBLIC oss_wrap4
PUBLIC oss_wrap5
PUBLIC oss_thunk6
PUBLIC oss_thunk7
PUBLIC oss_thunk8
PUBLIC oss_thunk9
PUBLIC oss_thunk10
PUBLIC oss_thunk11
PUBLIC oss_thunk12
PUBLIC oss_thunk13

.data
ALIGN 8
oss_callee QWORD 14 dup (0)
oss_ret    QWORD 14 dup (0)

.code

OSSTHUNK MACRO id
oss_thunk&id& PROC
    sub     rsp, 98h                    ; entry rsp = C-8 (C = caller rsp, 16-aligned) -> C-0A0h
    mov     [rsp+20h], rcx
    mov     [rsp+28h], rdx
    mov     [rsp+30h], r8
    mov     [rsp+38h], r9
    mov     [rsp+40h], r10
    mov     [rsp+48h], r11
    movups  [rsp+50h], xmm0
    movups  [rsp+60h], xmm1
    movups  [rsp+70h], xmm2
    movups  [rsp+80h], xmm3
    mov     ecx, id
    lea     rdx, [rsp+20h]
    lea     r8, [rsp+98h]               ; the return-address slot; stack args at +28h..
    call    ossprobe_Enter
    mov     rcx, [rsp+20h]
    mov     rdx, [rsp+28h]
    mov     r8,  [rsp+30h]
    mov     r9,  [rsp+38h]
    mov     r10, [rsp+40h]
    mov     r11, [rsp+48h]
    movups  xmm0, [rsp+50h]
    movups  xmm1, [rsp+60h]
    movups  xmm2, [rsp+70h]
    movups  xmm3, [rsp+80h]
    add     rsp, 98h
    lea     rsp, [rsp+8]                ; drop the return address: rsp = C
    call    qword ptr [oss_callee + id*8]
    sub     rsp, 50h                    ; C-50h, 16-aligned
    mov     [rsp+20h], rax
    mov     [rsp+28h], rdx
    mov     [rsp+30h], r10
    mov     [rsp+38h], r11
    movups  [rsp+40h], xmm0
    mov     ecx, id
    call    ossprobe_Exit
    mov     rax, [rsp+20h]
    mov     rdx, [rsp+28h]
    mov     r10, [rsp+30h]
    mov     r11, [rsp+38h]
    movups  xmm0, [rsp+40h]
    add     rsp, 50h
    jmp     qword ptr [oss_ret + id*8]
oss_thunk&id& ENDP
ENDM

OSSTHUNK 0
OSSTHUNK 1
OSSTHUNK 2
OSSTHUNK 3
OSSTHUNK 6
OSSTHUNK 7
OSSTHUNK 8
OSSTHUNK 9
OSSTHUNK 10
OSSTHUNK 11
OSSTHUNK 12
OSSTHUNK 13

; Wrapper for a function entered through a vtable slot (any return address). Only for callees with <= 4 register
; arguments and no stack arguments: the callee gets a fresh frame (own shadow space), so we return normally.
OSSWRAP MACRO id
oss_wrap&id& PROC
    sub     rsp, 98h                    ; entry rsp = C-8 -> C-0A0h (16-aligned)
    mov     [rsp+20h], rcx
    mov     [rsp+28h], rdx
    mov     [rsp+30h], r8
    mov     [rsp+38h], r9
    movups  [rsp+50h], xmm0
    movups  [rsp+60h], xmm1
    movups  [rsp+70h], xmm2
    movups  [rsp+80h], xmm3
    mov     ecx, id
    lea     rdx, [rsp+20h]
    lea     r8, [rsp+98h]
    call    ossprobe_Enter
    mov     rcx, [rsp+20h]
    mov     rdx, [rsp+28h]
    mov     r8,  [rsp+30h]
    mov     r9,  [rsp+38h]
    movups  xmm0, [rsp+50h]
    movups  xmm1, [rsp+60h]
    movups  xmm2, [rsp+70h]
    movups  xmm3, [rsp+80h]
    call    qword ptr [oss_callee + id*8]   ; callee homes rcx..r9 into [rsp+0..18h] (ours), saved block at +20h.. untouched
    mov     [rsp+20h], rax
    mov     [rsp+28h], rdx
    movups  [rsp+50h], xmm0
    mov     ecx, id
    call    ossprobe_Exit
    mov     rax, [rsp+20h]
    mov     rdx, [rsp+28h]
    movups  xmm0, [rsp+50h]
    add     rsp, 98h
    ret
oss_wrap&id& ENDP
ENDM

OSSWRAP 4
OSSWRAP 5

END

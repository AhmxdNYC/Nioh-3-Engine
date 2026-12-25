; stagewait.asm - SJW: the places that clear the stage worker's flag (3.00.02: 63C9A7 with bl, 221D610 and 2222A4A with al; all are
; `xchg byte ptr [flag],reg` with reg = 0). Each is a call here: the same xchg, then a wake if somebody sleeps. See ..\shared\ef\stagewait.h.
OPTION CASEMAP:NONE

PUBLIC caveSjwWakeAL, caveSjwWakeBL
PUBLIC sjw_flag, sjw_wake, sjw_wakes, sjw_waiting

sjwdata SEGMENT ALIGN(64) READ WRITE 'DATA'
sjw_flag    DQ 0                ; the game's flag byte
sjw_wake    DQ 0                ; WakeByAddressAll
sjw_wakes   DQ 0
sjw_waiting DD 0                ; sleepers: raised before their last look at the flag, so a clear is never missed
sjwdata ENDS

.code

; The xchg is a full barrier: the clear is visible before the count is read. Every register stays, al / bl = the old flag like in the game;
; the CPU flags are dead at all three places.
SJWWAKE MACRO name, reg
ALIGN 16
name PROC
    push    r11
    mov     r11, QWORD PTR [sjw_flag]
    xchg    BYTE PTR [r11], reg
    pop     r11
    cmp     DWORD PTR [sjw_waiting], 0
    jne     sjwWakeSlow
    ret
name ENDP
ENDM
SJWWAKE caveSjwWakeAL, al
SJWWAKE caveSjwWakeBL, bl

; [rsp] = return address of the site, whose stack was aligned: 7 pushes and 80h align it again.
ALIGN 16
sjwWakeSlow PROC FRAME
    push    rax
    .pushreg rax
    push    rcx
    .pushreg rcx
    push    rdx
    .pushreg rdx
    push    r8
    .pushreg r8
    push    r9
    .pushreg r9
    push    r10
    .pushreg r10
    push    r11
    .pushreg r11
    sub     rsp, 80h
    .allocstack 80h
    .endprolog
    movups  XMMWORD PTR [rsp+20h], xmm0
    movups  XMMWORD PTR [rsp+30h], xmm1
    movups  XMMWORD PTR [rsp+40h], xmm2
    movups  XMMWORD PTR [rsp+50h], xmm3
    movups  XMMWORD PTR [rsp+60h], xmm4
    movups  XMMWORD PTR [rsp+70h], xmm5
    mov     rcx, QWORD PTR [sjw_flag]
    call    QWORD PTR [sjw_wake]
    lock inc QWORD PTR [sjw_wakes]
    movups  xmm5, XMMWORD PTR [rsp+70h]
    movups  xmm4, XMMWORD PTR [rsp+60h]
    movups  xmm3, XMMWORD PTR [rsp+50h]
    movups  xmm2, XMMWORD PTR [rsp+40h]
    movups  xmm1, XMMWORD PTR [rsp+30h]
    movups  xmm0, XMMWORD PTR [rsp+20h]
    add     rsp, 80h
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdx
    pop     rcx
    pop     rax
    ret
sjwWakeSlow ENDP

END

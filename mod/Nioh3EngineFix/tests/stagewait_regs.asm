; stagewait_regs.asm - RegsCall(uint64_t regs[20] rcx, void* fn rdx): loads rax rcx rdx r8-r11 rbx from regs, calls fn like the patched site does
; (stack aligned) and stores them and xmm0-xmm5 back.
OPTION CASEMAP:NONE
PUBLIC RegsCall
.code
RegsCall PROC FRAME
    push    rbx
    .pushreg rbx
    push    rsi
    .pushreg rsi
    push    rdi
    .pushreg rdi
    .endprolog
    mov     rsi, rcx
    mov     rdi, rdx
    movups  xmm0, XMMWORD PTR [rsi+40h]
    movups  xmm1, XMMWORD PTR [rsi+50h]
    movups  xmm2, XMMWORD PTR [rsi+60h]
    movups  xmm3, XMMWORD PTR [rsi+70h]
    movups  xmm4, XMMWORD PTR [rsi+80h]
    movups  xmm5, XMMWORD PTR [rsi+90h]
    mov     rax, [rsi]
    mov     rcx, [rsi+8]
    mov     rdx, [rsi+10h]
    mov     r8, [rsi+18h]
    mov     r9, [rsi+20h]
    mov     r10, [rsi+28h]
    mov     r11, [rsi+30h]
    mov     rbx, [rsi+38h]
    call    rdi
    mov     [rsi], rax
    mov     [rsi+8], rcx
    mov     [rsi+10h], rdx
    mov     [rsi+18h], r8
    mov     [rsi+20h], r9
    mov     [rsi+28h], r10
    mov     [rsi+30h], r11
    mov     [rsi+38h], rbx
    movups  XMMWORD PTR [rsi+40h], xmm0
    movups  XMMWORD PTR [rsi+50h], xmm1
    movups  XMMWORD PTR [rsi+60h], xmm2
    movups  XMMWORD PTR [rsi+70h], xmm3
    movups  XMMWORD PTR [rsi+80h], xmm4
    movups  XMMWORD PTR [rsi+90h], xmm5
    pop     rdi
    pop     rsi
    pop     rbx
    ret
RegsCall ENDP
END

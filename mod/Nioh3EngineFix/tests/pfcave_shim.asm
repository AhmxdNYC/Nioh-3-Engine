; pfcave_test shim (#188697): enters caveCP / caveSPF with the registers the game sets at D8180 / DB8BF and returns here
; through cp_resume / spf_resume. Returns rax (SPF: the g_CollisionWorld value the cave loads) or rcx (CP: [r10+150h]).
OPTION CASEMAP:NONE
EXTERN caveCP:PROC, caveSPF:PROC, cavePgr:PROC
EXTERN pgr_resume:QWORD, pgr_exit:QWORD
EXTERN cp_resume:QWORD, spf_resume:QWORD
PUBLIC RunCP, RunSPF, RunPGR
.code
; uint64_t RunCP(void* mgr rcx, uint64_t i rdx)
RunCP PROC FRAME
    push    r10
    .pushreg r10
    push    r13
    .pushreg r13
    push    rbx
    .pushreg rbx
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     r10, rcx
    mov     r13, rdx
    lea     rax, cpBack
    mov     [cp_resume], rax
    jmp     caveCP
cpBack:
    mov     rax, rcx
    add     rsp, 20h
    pop     rbx
    pop     r13
    pop     r10
    ret
RunCP ENDP
; int RunPGR(void* table rcx, void* handler rdx): 0 = left through the exit, 1 = the game's way with "equal", 2 = with "not equal"; +8 when rcx / rdx changed
RunPGR PROC FRAME
    push    rsi
    .pushreg rsi
    push    rdi
    .pushreg rdi
    sub     rsp, 28h
    .allocstack 28h
    .endprolog
    mov     rsi, rcx
    mov     rdi, rdx
    lea     rax, pgBack
    mov     [pgr_resume], rax
    lea     rax, pgOut
    mov     [pgr_exit], rax
    jmp     cavePgr
pgBack:
    mov     r9, rdx                                     ; as the game: two moves, then the jne that reads the compare
    mov     r10, rcx
    mov     eax, 1
    jne     pgNe
    jmp     pgSame
pgNe:
    mov     eax, 2
pgSame:
    cmp     r9, rdi
    jne     pgBad
    cmp     r10, rsi
    je      pgEnd
pgBad:
    or      eax, 8
    jmp     pgEnd
pgOut:
    xor     eax, eax
pgEnd:
    add     rsp, 28h
    pop     rdi
    pop     rsi
    ret
RunPGR ENDP
; uint64_t RunSPF(void* entry rcx, void* end rdx)
RunSPF PROC FRAME
    push    rbx
    .pushreg rbx
    push    r14
    .pushreg r14
    push    rsi
    .pushreg rsi
    sub     rsp, 20h
    .allocstack 20h
    .endprolog
    mov     rbx, rcx
    mov     r14, rdx
    lea     rax, spfBack
    mov     [spf_resume], rax
    jmp     caveSPF
spfBack:
    add     rsp, 20h
    pop     rsi
    pop     r14
    pop     rbx
    ret
RunSPF ENDP
END

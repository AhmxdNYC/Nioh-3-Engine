; pfcave_test shim (#188697): enters caveCP / caveSPF with the registers the game sets at D8180 / DB8BF and returns here
; through cp_resume / spf_resume. Returns rax (SPF: the g_CollisionWorld value the cave loads) or rcx (CP: [r10+150h]).
OPTION CASEMAP:NONE
EXTERN caveCP:PROC, caveSPF:PROC
EXTERN cp_resume:QWORD, spf_resume:QWORD
PUBLIC RunCP, RunSPF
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

; clothsolve.asm - CLS: the three places in the cloth solver (3.00.02 addresses). Each cave is reached by a jmp from inside a function of the
; game; the first two call C++ from a frame that is aligned and has free space for arguments. See ..\shared\ef\clothsolve.h.
OPTION CASEMAP:NONE

EXTERN ClsDistance:PROC, ClsBend:PROC
PUBLIC caveClsDistance, caveClsBend, caveClsBox
PUBLIC cls_enable, cls_distResume, cls_distExit, cls_bendResume, cls_bendExit, cls_boxResume, cls_boxExit

clsdata SEGMENT ALIGN(64) READ WRITE 'DATA'
cls_enable      DD 0
                DD 0
cls_distResume  DQ 0
cls_distExit    DQ 0
cls_bendResume  DQ 0
cls_bendExit    DQ 0
cls_boxResume   DQ 0
cls_boxExit     DQ 0
clsdata ENDS

.code

; 44D22 `mov r12d,edi / cmp [rbx+1B8h],edi` (9 bytes; jbe follows). rbx = body, rcx = [rsp+38h] = points, edi = 0,
; [rsp+30h] = kinds in use (4 bytes), [rbp-61h] = stiffness per kind (4 floats). The code after the loop uses rbx, rbp, edi and rcx only.
ALIGN 16
caveClsDistance PROC
    cmp     DWORD PTR [cls_enable], 0
    je      cdStock
    mov     rdx, rcx
    mov     rcx, rbx
    lea     r8, [rsp+30h]
    lea     r9, [rbp-61h]
    call    ClsDistance
    mov     rcx, QWORD PTR [rsp+38h]
    jmp     QWORD PTR [cls_distExit]
cdStock:
    mov     r12d, edi
    cmp     DWORD PTR [rbx+1B8h], edi
    jmp     QWORD PTR [cls_distResume]
caveClsDistance ENDP

; 453C7 `cmp [rdi+1BCh],ebx` (6 bytes; jbe follows). rdi = body, r14 = points, xmm9 = stiffness, xmm7 = the same for flag 8,
; xmm12 = tolerance, ebx = 0. The code after the loop is the function's epilogue.
ALIGN 16
caveClsBend PROC
    cmp     DWORD PTR [cls_enable], 0
    je      cbStock
    mov     rcx, rdi
    mov     rdx, r14
    movaps  xmm2, xmm9
    movaps  xmm3, xmm7
    movss   DWORD PTR [rsp+20h], xmm12
    call    ClsBend
    jmp     QWORD PTR [cls_bendExit]
cbStock:
    cmp     DWORD PTR [rdi+1BCh], ebx
    jmp     QWORD PTR [cls_bendResume]
caveClsBend ENDP

; 4030AA `lea rax,[rcx+8] / mov ecx,edx` (6 bytes), edx = number of points, not 0. In and out: smallest x y z in xmm6 xmm7 xmm8, largest in
; xmm3 xmm1 xmm0 and at [rbp-60h]. A number that is no number goes the game's way (min / max treat it differently).
ALIGN 16
caveClsBox PROC
    lea     rax, [rcx+8]
    mov     ecx, edx
    cmp     DWORD PTR [cls_enable], 0
    je      cxStock
    movups  xmm2, XMMWORD PTR [rbp-50h]             ; smallest so far (the start value)
    movups  xmm5, XMMWORD PTR [rbp-60h]             ; largest so far
    xorps   xmm6, xmm6                              ; collects "is no number"
cxLoop:
    movups  xmm4, XMMWORD PTR [rax-8]
    movaps  xmm7, xmm4
    movaps  xmm8, xmm4
    cmpunordps xmm8, xmm8
    orps    xmm6, xmm8
    minps   xmm7, xmm2                              ; point < smallest ? point : smallest
    movaps  xmm2, xmm7
    maxps   xmm4, xmm5
    movaps  xmm5, xmm4
    add     rax, 10h
    sub     ecx, 1
    jnz     cxLoop
    movmskps ecx, xmm6
    test    ecx, ecx
    jnz     cxAgain
    movaps  xmm6, xmm2
    movaps  xmm7, xmm2
    shufps  xmm7, xmm7, 55h
    movhlps xmm8, xmm2
    movlps  QWORD PTR [rbp-60h], xmm5
    movaps  xmm3, xmm5
    movaps  xmm1, xmm5
    shufps  xmm1, xmm1, 55h
    movhlps xmm0, xmm5
    movss   DWORD PTR [rbp-58h], xmm0
    jmp     QWORD PTR [cls_boxExit]
cxAgain:                                            ; nothing was written: start values again
    mov     ecx, edx
    shl     rcx, 4
    sub     rax, rcx
    mov     ecx, edx
    movss   xmm6, DWORD PTR [rbp-50h]
    movss   xmm7, DWORD PTR [rbp-4Ch]
    movss   xmm8, DWORD PTR [rbp-48h]
cxStock:
    jmp     QWORD PTR [cls_boxResume]
caveClsBox ENDP

END

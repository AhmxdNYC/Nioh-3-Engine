; kids_micro.asm - KIDS object-update micro-optimizations (2026-12-15, Gemini Angle B)
;   SFA   : ObjCountValidSlots 425B0 (428E0) register-built 8B slot record (zero SF stall)
;   SFB   : ObjUpdateEntryList CE1E0 (CE29E) inlined 4x4 SSE mul + vectorized transpose + origin-delta + next-bone prefetch
;   OPF1  : JobParallelForSplit 204584 (2046BF) K=1 obj hot-lines + K=2 handle prefetch
;   OPF2a : ObjMarkDirtyRecursive 2040A0 (2040FB) K=2/1 child part prefetch
;   OPF2b : ObjSetField3B0Propagate 1A7B38 (1A7B96) K=2/1 child vtbl/+3B0 prefetch
;   OPF3  : ObjUpdatePerObject 1A7BF0 (1ABB9C -> 3AF00) 3-stage K=3/2/1 submesh pointer pipeline
;   OPF4a : sub_13233B0 (13233DD) K=3/1 94%-cold-miss loop prefetch
;   OPF4b : ObjUpdateAttachedSubObjects 1A7408 (1A75CE) K=2/1 attached child prefetch
OPTION CASEMAP:NONE

PUBLIC caveSfa, caveSfbFull
PUBLIC caveOpf1, caveOpf2a, caveOpf2b, caveOpf3, caveOpf4a, caveOpf4b
PUBLIC caveObjn, objn_ret, objn_skip
PUBLIC sfa_exit, sfb_exit
PUBLIC opf1_ret, opf2a_ret, opf2b_ret, opf3_ret, opf4a_ret, opf4b_ret

kmdata SEGMENT ALIGN(64) READ WRITE 'DATA'
sfa_exit   DQ 0
sfb_exit   DQ 0
opf1_ret   DQ 0
opf2a_ret  DQ 0
opf2b_ret  DQ 0
opf3_ret   DQ 0
opf4a_ret  DQ 0
opf4b_ret  DQ 0
objn_ret   DQ 0
objn_skip  DQ 0
kmdata ENDS

.code

; ------------------------------------------------------------------------------
; SFA: site 428E0 (8 bytes), exit 42956 in ObjCountValidSlots 425B0.
; Forms 8B slot record in registers (eliminating 42940->42948 SF stall) while
; keeping both dword stack stores for 100% bit-exact parity.
; ------------------------------------------------------------------------------
ALIGN 16
caveSfa PROC
saLoop:
    mov     edx, dword ptr [r9+8]
    mov     rcx, qword ptr [rdi+10h]
    mov     r8d, dword ptr [rcx+rdx*4]
    and     r8d, 3FFFFFFFh
    cmp     r8d, 3FFFFFFFh
    je      saNext
    mov     ecx, dword ptr [r9]
    and     eax, 0FF00003Fh
    and     ecx, 3FFFFh
    mov     r8d, ebx
    mov     edx, r11d
    shl     edx, 12h
    or      edx, ecx
    mov     ecx, esi
    shl     ecx, 6
    or      eax, ecx
    mov     dword ptr [rsp+0ACh], edx
    mov     ecx, r11d
    shr     ecx, 0Eh
    and     eax, 0F0FFFFC0h
    and     ecx, 3Fh
    or      eax, ecx
    mov     dword ptr [rsp+0A8h], eax
    inc     ebx
    shl     rdx, 32
    mov     ecx, eax
    or      rcx, rdx
    mov     rdx, qword ptr [rdi+40h]
    mov     qword ptr [rdx+r8*8], rcx
saNext:
    add     r9, 0Ch
    sub     r10, 1
    jne     saLoop
    jmp     qword ptr [sfa_exit]
caveSfa ENDP

; ------------------------------------------------------------------------------
; SFB (Full-SSE): site CE29E (5 bytes: movaps xmm0,[rcx+rax+10h]), exit CE4F8
; in ObjUpdateEntryList CE1E0.
; Inlines CE5F0 (zero call/ret, zero 8-XMM stack spill), transposes 4x4 in XMM,
; applies vectorized origin-delta ([r8+0/4/8]*w + x/y/z) in exact IEEE-754 order
; (0-ULP bit-exact), writes 3 aligned movdqa rows to [r9-20h/-10h/+00h], and
; prefetches next bone's source matrices when rbx > 1.
; Dead: xmm0..xmm15, rax, rcx, rdx, rflags. Preserved: rbx, r8, r9, r10, r11, rbp, rsp, rsi, rdi.
; ------------------------------------------------------------------------------
ALIGN 16
caveSfbFull PROC
    lea     rax, [rcx+rax+10h]          ; rax = &A[0] (16B aligned)
    movups  xmm9,  xmmword ptr [rdx]    ; B0
    movups  xmm11, xmmword ptr [rdx+10h]; B1
    movups  xmm8,  xmmword ptr [rdx+20h]; B2
    movups  xmm10, xmmword ptr [rdx+30h]; B3

    ; Row 0 -> xmm0 = (A0.z*B2 + A0.x*B0) + (A0.w*B3 + A0.y*B1)
    movaps  xmm4, xmmword ptr [rax]
    movaps  xmm0, xmm4
    shufps  xmm0, xmm4, 0AAh
    mulps   xmm0, xmm8
    movaps  xmm5, xmm4
    shufps  xmm5, xmm4, 000h
    mulps   xmm5, xmm9
    addps   xmm0, xmm5
    movaps  xmm6, xmm4
    shufps  xmm6, xmm4, 0FFh
    mulps   xmm6, xmm10
    shufps  xmm4, xmm4, 055h
    mulps   xmm4, xmm11
    addps   xmm6, xmm4
    addps   xmm0, xmm6

    ; Row 1 -> xmm1
    movaps  xmm4, xmmword ptr [rax+10h]
    movaps  xmm1, xmm4
    shufps  xmm1, xmm4, 0AAh
    mulps   xmm1, xmm8
    movaps  xmm5, xmm4
    shufps  xmm5, xmm4, 000h
    mulps   xmm5, xmm9
    addps   xmm1, xmm5
    movaps  xmm6, xmm4
    shufps  xmm6, xmm4, 0FFh
    mulps   xmm6, xmm10
    shufps  xmm4, xmm4, 055h
    mulps   xmm4, xmm11
    addps   xmm6, xmm4
    addps   xmm1, xmm6

    ; Row 2 -> xmm2
    movaps  xmm4, xmmword ptr [rax+20h]
    movaps  xmm2, xmm4
    shufps  xmm2, xmm4, 0AAh
    mulps   xmm2, xmm8
    movaps  xmm5, xmm4
    shufps  xmm5, xmm4, 000h
    mulps   xmm5, xmm9
    addps   xmm2, xmm5
    movaps  xmm6, xmm4
    shufps  xmm6, xmm4, 0FFh
    mulps   xmm6, xmm10
    shufps  xmm4, xmm4, 055h
    mulps   xmm4, xmm11
    addps   xmm6, xmm4
    addps   xmm2, xmm6

    ; Row 3 -> xmm3
    movaps  xmm4, xmmword ptr [rax+30h]
    movaps  xmm3, xmm4
    shufps  xmm3, xmm4, 0AAh
    mulps   xmm3, xmm8
    movaps  xmm5, xmm4
    shufps  xmm5, xmm4, 000h
    mulps   xmm5, xmm9
    addps   xmm3, xmm5
    movaps  xmm6, xmm4
    shufps  xmm6, xmm4, 0FFh
    mulps   xmm6, xmm10
    shufps  xmm4, xmm4, 055h
    mulps   xmm4, xmm11
    addps   xmm6, xmm4
    addps   xmm3, xmm6

    ; Transpose 4x4 (V0..V3) -> rowX (xmm0), rowY (xmm4), rowZ (xmm2), rowW (xmm6)
    movaps   xmm4, xmm0
    unpcklps xmm4, xmm1                 ; [x0, x1, y0, y1]
    movaps   xmm5, xmm2
    unpcklps xmm5, xmm3                 ; [x2, x3, y2, y3]
    movaps   xmm6, xmm0
    unpckhps xmm6, xmm1                 ; [z0, z1, w0, w1]
    movaps   xmm7, xmm2
    unpckhps xmm7, xmm3                 ; [z2, z3, w2, w3]
    movaps   xmm0, xmm4
    movlhps  xmm0, xmm5                 ; rowX = [x0, x1, x2, x3]
    shufps   xmm4, xmm5, 0EEh           ; rowY = [y0, y1, y2, y3]
    movaps   xmm2, xmm6
    movlhps  xmm2, xmm7                 ; rowZ = [z0, z1, z2, z3]
    shufps   xmm6, xmm7, 0EEh           ; rowW = [w0, w1, w2, w3]

    ; Vectorized origin delta in exact IEEE-754 order: (o * w) + coord
    movss   xmm12, dword ptr [r8]
    shufps  xmm12, xmm12, 0
    movss   xmm13, dword ptr [r8+4]
    shufps  xmm13, xmm13, 0
    movss   xmm14, dword ptr [r8+8]
    shufps  xmm14, xmm14, 0
    mulps   xmm12, xmm6
    mulps   xmm13, xmm6
    mulps   xmm14, xmm6
    addps   xmm12, xmm0
    addps   xmm13, xmm4
    addps   xmm14, xmm2
    movdqa  xmmword ptr [r9-20h], xmm12
    movdqa  xmmword ptr [r9-10h], xmm13
    movdqa  xmmword ptr [r9],     xmm14

    ; Next-bone source matrix prefetch when rbx > 1
    cmp     rbx, 1
    jbe     sfbDone
    movsxd  rax, dword ptr [r10+14h]    ; next entry +8
    cmp     eax, dword ptr [r11+10h]
    jae     sfbDone                     ; rejects negative and >= count
    shl     rax, 6
    add     rax, qword ptr [r11+8]
    prefetcht0 [rax]
    movsxd  rcx, dword ptr [r10+0Ch]    ; next entry +0
    test    ecx, ecx
    js      sfbDone
    shl     rcx, 6
    add     rcx, qword ptr [r11+18h]
    prefetcht0 [rcx+10h]
sfbDone:
    jmp     qword ptr [sfb_exit]
caveSfbFull ENDP

; ------------------------------------------------------------------------------
; OPF1: site 2046BF (14 bytes) in JobParallelForSplit 204584, ret 2046CD.
; Dead: rax, rcx, rflags.
; Stack locals: [rbp-60h]=i, [rsp+44h]=count, [rsp+48h]=start, [rbp-80h]=arr.
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf1 PROC
    mov     eax, dword ptr [rbp-60h]
    inc     eax
    cmp     eax, dword ptr [rsp+44h]
    jae     opf1Done
    add     eax, dword ptr [rsp+48h]
    mov     rcx, qword ptr [rbp-80h]
    mov     rcx, qword ptr [rcx+rax*8]  ; h1 = arr[start + i + 1]
    test    rcx, rcx
    jz      opf1K2
    mov     rcx, qword ptr [rcx+28h]    ; obj1 = h1->obj
    test    rcx, rcx
    jz      opf1K2
    prefetcht0 [rcx]
    prefetcht0 [rcx+40h]
    prefetcht0 [rcx+120h]
    prefetcht0 [rcx+158h]
    prefetcht0 [rcx+240h]
    prefetcht0 [rcx+380h]
    prefetcht0 [rcx+440h]
    prefetcht0 [rcx+550h]
opf1K2:
    mov     eax, dword ptr [rbp-60h]
    add     eax, 2
    cmp     eax, dword ptr [rsp+44h]
    jae     opf1Done
    add     eax, dword ptr [rsp+48h]
    mov     rcx, qword ptr [rbp-80h]
    mov     rcx, qword ptr [rcx+rax*8]  ; h2 = arr[start + i + 2]
    test    rcx, rcx
    jz      opf1Done
    prefetcht0 [rcx+28h]
opf1Done:
    mov     rcx, qword ptr [r15+28h]
    mov     byte ptr [rsp+40h], dil
    jmp     qword ptr [opf1_ret]
caveOpf1 ENDP

; ------------------------------------------------------------------------------
; OPF2a: site 2040FB (11 bytes) in ObjMarkDirtyRecursive 2040A0, ret 204106.
; Dead: rax (reloaded), rcx (reloaded), rdx, rflags.
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf2a PROC
    mov     rax, qword ptr [rbx+240h]
    mov     edx, dword ptr [rbx+120h]
    lea     ecx, [edi+2]
    cmp     ecx, edx
    jae     opf2aK1
    mov     rcx, qword ptr [rax+rcx*8]
    test    rcx, rcx
    jz      opf2aK1
    prefetcht0 [rcx+28h]
opf2aK1:
    lea     ecx, [edi+1]
    cmp     ecx, edx
    jae     opf2aDone
    mov     rcx, qword ptr [rax+rcx*8]
    test    rcx, rcx
    jz      opf2aDone
    mov     rcx, qword ptr [rcx+28h]
    test    rcx, rcx
    jz      opf2aDone
    prefetcht0 [rcx+388h]
    prefetcht0 [rcx+120h]
opf2aDone:
    jmp     qword ptr [opf2a_ret]
caveOpf2a ENDP

; ------------------------------------------------------------------------------
; OPF2b: site 1A7B96 (6 bytes) in ObjSetField3B0Propagate 1A7B38, ret 1A7B9C.
; Dead: rax, rcx, rflags (set by final test rcx, rcx).
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf2b PROC
    cmp     rdi, 2
    jbe     opf2bK1
    mov     rax, qword ptr [rbx+10h]
    test    rax, rax
    jz      opf2bK1
    prefetcht0 [rax+28h]
opf2bK1:
    cmp     rdi, 1
    jbe     opf2bDone
    mov     rax, qword ptr [rbx+8]
    test    rax, rax
    jz      opf2bDone
    mov     rax, qword ptr [rax+28h]
    test    rax, rax
    jz      opf2bDone
    prefetcht0 [rax]
    prefetcht0 [rax+3B0h]
opf2bDone:
    mov     rcx, qword ptr [rbx]
    test    rcx, rcx
    jmp     qword ptr [opf2b_ret]
caveOpf2b ENDP

; ------------------------------------------------------------------------------
; OPF3: site 1ABB9C (11 bytes) in ObjUpdatePerObject 1A7BF0 before call 3AF00,
; ret 1ABBA7. 3-stage software-pipelined prefetch (K=3 -> p, K=2 -> q, K=1 -> [q+8]+8)
; targeting 53% of ObjEntryTableMatch 3AF00's serial DRAM misses.
; Dead: rax, rcx, rdx, r9, rflags. Live: rbx (bucket), r13d (submesh), [rbp+158h] (count).
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf3 PROC
    mov     rdx, qword ptr [rbp+rbx*8+2DC8h]
    test    rdx, rdx
    jz      opf3Done
    mov     rdx, qword ptr [rdx+8]
    test    rdx, rdx
    jz      opf3Done

    ; Stage K=3: prefetch p3
    lea     eax, [r13d+3]
    cmp     eax, dword ptr [rbp+158h]
    jae     opf3K2
    imul    rax, rax, 98h
    mov     rcx, qword ptr [rdx+rax+80h]
    test    rcx, rcx
    jz      opf3K2
    prefetcht0 [rcx]

opf3K2:
    ; Stage K=2: p2 is cached from K=3 -> verify type 0x20 and prefetch q2 = [p2+8]
    lea     eax, [r13d+2]
    cmp     eax, dword ptr [rbp+158h]
    jae     opf3K1
    imul    rax, rax, 98h
    mov     rcx, qword ptr [rdx+rax+80h]
    test    rcx, rcx
    jz      opf3K1
    mov     eax, dword ptr [rcx+4]
    and     al, 3Fh
    cmp     al, 20h
    jne     opf3K1
    mov     rcx, qword ptr [rcx+8]
    test    rcx, rcx
    jz      opf3K1
    prefetcht0 [rcx]

opf3K1:
    ; Stage K=1: q1 is cached from K=2 -> prefetch [q1+8]+8 (miss #3, 22% of 3AF00)
    lea     eax, [r13d+1]
    cmp     eax, dword ptr [rbp+158h]
    jae     opf3Done
    imul    rax, rax, 98h
    mov     rcx, qword ptr [rdx+rax+80h]
    test    rcx, rcx
    jz      opf3Done
    mov     eax, dword ptr [rcx+4]
    and     al, 3Fh
    cmp     al, 20h
    jne     opf3Done
    mov     rcx, qword ptr [rcx+8]
    test    rcx, rcx
    jz      opf3Done
    mov     rcx, qword ptr [rcx+8]
    test    rcx, rcx
    jz      opf3Done
    prefetcht0 [rcx+8]

opf3Done:
    movzx   eax, byte ptr [rbp+45h]
    lea     r9, [rbp+2D90h]
    jmp     qword ptr [opf3_ret]
caveOpf3 ENDP

; ------------------------------------------------------------------------------
; OPF4a: site 13233DD (9 bytes) in sub_13233B0 (94% cold-miss loop), ret 13233E6.
; Dead: rax, r8, rflags. Live: rbx (cur, stride 10h), rdi (end).
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf4a PROC
    lea     rax, [rbx+30h]
    cmp     rax, rdi
    jae     opf4aK1
    mov     r8, qword ptr [rbx+38h]
    test    r8, r8
    jz      opf4aK1
    prefetcht0 [r8+240h]
    prefetcht0 [r8+268h]
opf4aK1:
    lea     rax, [rbx+10h]
    cmp     rax, rdi
    jae     opf4aDone
    mov     r8, qword ptr [rbx+18h]
    test    r8, r8
    jz      opf4aDone
    mov     rax, qword ptr [r8+240h]
    test    rax, rax
    jz      opf4aDone
    prefetcht0 [rax+823h]
opf4aDone:
    mov     r8, qword ptr [rbx+8]
    mov     qword ptr [rsp+38h], r8
    jmp     qword ptr [opf4a_ret]
caveOpf4a ENDP

; ------------------------------------------------------------------------------
; OPF4b: site 1A75CE (6 bytes) in 1A7408 attached-child loop, ret 1A75D4.
; Dead: r8, r10, rflags (set by final test r8, r8).
; CRITICAL: eax = 1 is LIVE (used by sub rdi, rax) - DO NOT TOUCH eax!
; ------------------------------------------------------------------------------
ALIGN 16
caveOpf4b PROC
    cmp     rdi, 2
    jbe     opf4bK1
    mov     r8, qword ptr [rbx+10h]
    test    r8, r8
    jz      opf4bK1
    prefetcht0 [r8+28h]
opf4bK1:
    cmp     rdi, 1
    jbe     opf4bDone
    mov     r8, qword ptr [rbx+8]
    test    r8, r8
    jz      opf4bDone
    mov     r10, qword ptr [r8+28h]
    test    r10, r10
    jz      opf4bDone
    prefetcht0 [r10]
    prefetcht0 [r10+440h]
    prefetcht0 [r10+550h]
opf4bDone:
    mov     r8, qword ptr [rbx]
    test    r8, r8
    jmp     qword ptr [opf4b_ret]
caveOpf4b ENDP

; ------------------------------------------------------------------------------
; OBJN: site 131934 (9 bytes) in the per-object draw/update loop, ret 13193D.
;   stock: mov rdi,[rdi+rax*8+30h] ; mov rcx,[r9+58h]
;   The next use reads [rdi+rbx*4+14h] at 131957 (crash #260: RDI 0000FFFFEE29F247,
;   non-canonical). A null/low or non-canonical entry skips this item through the game's
;   own continue 1346A3 (same exit as the failed item check je at 13172C); every body
;   tail reloads r12 from [rbp+0C0h] before 1346A3, so the skip does too. Valid entries
;   run the stock two instructions. Dead at the site: rcx (overwritten by the stock
;   2nd instruction), rflags (next reader is test rcx,rcx at 131968).
; ------------------------------------------------------------------------------
ALIGN 16
caveObjn PROC
    mov     rdi, qword ptr [rdi+rax*8+30h]
    mov     rcx, 0FFFFh
    cmp     rdi, rcx
    jbe     objnSkip                    ; null or the low 64 KB (never a heap object)
    mov     rcx, 7FFFFFFEFFFFh
    cmp     rdi, rcx
    ja      objnSkip                    ; above user space: non-canonical or kernel
    mov     rcx, qword ptr [r9+58h]
    jmp     qword ptr [objn_ret]
objnSkip:
    mov     r12, qword ptr [rbp+0C0h]
    jmp     qword ptr [objn_skip]
caveObjn ENDP

END

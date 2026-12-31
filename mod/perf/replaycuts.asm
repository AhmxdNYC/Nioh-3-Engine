; replaycuts.asm - GCV, see ../shared/ef/replaycuts.h. RVAs are game 3.00.02.
OPTION CASEMAP:NONE
EXTERN GcvSlow:PROC
EXTERN GcvAlloc:PROC
PUBLIC caveGcvA, caveGcvB, caveGcvD, caveGcvAlloc, gcv_tab, gcv_hits

rcdata SEGMENT ALIGN(64) READ WRITE 'DATA'
gcv_tab    DQ 32 DUP (0)        ; 16 x {fence (0 = free, set once), highest completed value read from it}
gcv_hits   DQ 0                 ; answers without asking the graphics card (only written here, not locked: about right)
rcdata ENDS

.code
; Sites A, B: `mov rax, [rcx]; call [rax+40h]` (6 bytes, rcx = ID3D12Fence* = [ctx+20h]) -> `call cave` + nop. The game then loads
; stamp = [ring+30h][(u32)([ring+44h] + n - 1)], n = esi, and asks `completed >= stamp`. The cave loads the same stamp first: only
; this thread writes the ring. It may write what GetCompletedValue may write (rax, rcx, rdx, r8-r11, flags).
;   A 11AD18 (SynFlushComputeStateEx): ring rdi    B 11A83D (SynFlushComputeDescriptors), 11B63A: ring rbx
ALIGN 16
caveGcvA PROC
    mov     r8d, DWORD PTR [rdi+44h]
    lea     edx, [r8+rsi-1]
    mov     rax, QWORD PTR [rdi+30h]
    prefetcht0 BYTE PTR [rax+rdx*8+64]  ; the line of stamps the next calls need
    mov     rdx, QWORD PTR [rax+rdx*8]
    jmp     gcvCore
caveGcvA ENDP

ALIGN 16
caveGcvB PROC
    mov     r8d, DWORD PTR [rbx+44h]
    lea     edx, [r8+rsi-1]
    mov     rax, QWORD PTR [rbx+30h]
    prefetcht0 BYTE PTR [rax+rdx*8+64]
    mov     rdx, QWORD PTR [rax+rdx*8]
    jmp     gcvCore
caveGcvB ENDP

; Site D 11A754: the value goes to the upload ring's allocator 118C38, whose call at 11A782 goes to caveGcvAlloc. Stamp 0: any value
; read before will do, because GcvAlloc asks the card before it lets the allocation fail.
ALIGN 16
caveGcvD PROC
    xor     edx, edx
    jmp     gcvCore
caveGcvD ENDP

; rcx = fence, rdx = stamp -> rax = a completed value of that fence: the highest one read before if stamp <= it, else a new read.
; Fence values only grow, so `stamp <= old value` means `stamp <= value now`. Leaf, no stack.
ALIGN 16
gcvCore PROC
    lea     r9, gcv_tab
    lea     r10, [r9 + 16*16]
gcScan:
    mov     rax, QWORD PTR [r9]
    cmp     rax, rcx
    je      gcFound
    test    rax, rax
    jz      gcNew
    add     r9, 16
    cmp     r9, r10
    jb      gcScan
gcNew:
    xor     r8d, r8d
    jmp     GcvSlow
gcFound:
    mov     rax, QWORD PTR [r9+8]
    cmp     rax, rdx
    jb      gcOld
    inc     QWORD PTR [gcv_hits]
    ret
gcOld:
    mov     r8, r9
    jmp     GcvSlow
gcvCore ENDP

; 11A782 `call 118C38`(ring, size, stamp, completed, out*, needed*) with ctx in rdi -> GcvAlloc(the same six, ctx)
ALIGN 16
caveGcvAlloc PROC FRAME
    sub     rsp, 48h
    .allocstack 48h
    .endprolog
    mov     rax, QWORD PTR [rsp+48h+28h]
    mov     QWORD PTR [rsp+20h], rax
    mov     rax, QWORD PTR [rsp+48h+30h]
    mov     QWORD PTR [rsp+28h], rax
    mov     QWORD PTR [rsp+30h], rdi
    call    GcvAlloc
    add     rsp, 48h
    ret
caveGcvAlloc ENDP
END

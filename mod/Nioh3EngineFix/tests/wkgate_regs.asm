; wkgate_regs.asm - calls caveWakeGate the way site 40A4C does (#183411 tests). rcx = stand-in for the game's r15.
; Keep path returns right after the call (eax = 1); the skip path adds 0BFh to the return address (40A51 -> 40B10),
; so the skip landing sits exactly 0BFh bytes after it (eax = 2). wk_out_rcx / wk_out_r8 get rcx and r8 after the gate.
OPTION CASEMAP:NONE
EXTERN caveWakeGate:PROC
PUBLIC RunGate, wk_out_rcx, wk_out_r8
.data
ALIGN 8
wk_out_rcx DQ 0
wk_out_r8  DQ 0
.code
RunGate PROC
    push    r15
    push    rbx
    sub     rsp, 8
    mov     r15, rcx
    mov     r8, 1234h
    xor     ecx, ecx
    call    caveWakeGate
retpt:
    mov     eax, 1
    jmp     done
    db      (0BFh - ($ - retpt)) DUP (0CCh)
    mov     eax, 2
done:
    mov     qword ptr [wk_out_rcx], rcx
    mov     qword ptr [wk_out_r8], r8
    add     rsp, 8
    pop     rbx
    pop     r15
    ret
RunGate ENDP
END

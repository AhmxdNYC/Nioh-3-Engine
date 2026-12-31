PUBLIC caveRs, rs_target, rs_seq
EXTERN RsNote:PROC

pmdata SEGMENT ALIGN(64) READ WRITE 'DATA'
rs_target   DQ 0            ; RS: DisplayResetRebuildSwapchain 226D140 (the original callee, set by dllmain)
rs_seq      DQ 0            ; RS: display resets seen
pmdata ENDS

.code
; caveRs (GitHub #215/#216, [Debug] ResetLog): DisplaySettingsWatcher 1350210, site 1350CA4 `call 226D140`
; (DisplayResetRebuildSwapchain(rcx, rdx, r8): three register args, no stack args). Calls the original with the same
; rcx/rdx/r8, then RsNote(al) logs the result (the game discards it: 1350CA9 reloads rdx and stores a constant).
; rax is returned unchanged; nonvolatile GPRs and xmm6-15 are preserved (RsNote is a normal C function); volatile
; registers and flags are dead after a call by the ABI, and 1350CA9.. writes them before any read. Log only.
caveRs PROC FRAME
    sub     rsp, 28h                                ; 20h home space + the saved result; rsp 16-aligned at the calls
    .allocstack 28h
    .endprolog
    call    qword ptr [rs_target]                   ; the original DisplayResetRebuildSwapchain
    mov     qword ptr [rsp+20h], rax
    lock inc qword ptr [rs_seq]
    movzx   ecx, al
    call    RsNote
    mov     rax, qword ptr [rsp+20h]
    add     rsp, 28h
    ret
caveRs ENDP

END

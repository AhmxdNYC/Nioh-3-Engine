; shortdeath.asm - ShortDeath (shortdeath.cpp): replaces `comiss xmm0,[120.0]` in the wait of the player's defeat screen.
; xmm0 = the time waited so far, kept. Flags as the stock compare leaves them, with the limit death_fn returns. The game's
; `movss [rbx+t],xmm0; jb` follows; it uses no other volatile register before setting it again.
PUBLIC caveDeathWait, death_fn

.data
ALIGN 8
death_fn        dq 0            ; float(float elapsed), set before caveDeathWait is reachable

.code
caveDeathWait PROC FRAME
    sub     rsp, 38h
    .allocstack 38h
    .endprolog
    movss   dword ptr [rsp+28h], xmm0
    call    qword ptr [death_fn]
    movaps  xmm1, xmm0
    movss   xmm0, dword ptr [rsp+28h]
    add     rsp, 38h
    comiss  xmm0, xmm1
    ret
caveDeathWait ENDP

END

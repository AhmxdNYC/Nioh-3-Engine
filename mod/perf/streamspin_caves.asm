; streamspin_caves.asm - Batch 2 streaming & cache spin-lock fixes (ml64).
; Four strictly independent groups (all default 0 in Nioh3EngineFix.ini):
;   MLM: [App]MuscleLoadManager (0x1FF320) unthrottled spin at 0x1FFD0D -> Sleep(1) on zero-erase pass (no lock held).
;   TSQ: RequestLoadJob (0x1343CB0) & TrySyncJob (0x1343D00) self-requeue storm -> Sleep(1) on no-progress pass;
;        TSQt skips redundant JobWakeOneInPool(ResourceLoad) and avoids overlapping LWs (0x1343D35..0x1343D3D).
;   TSM: [App]TrySyncManager (0x1FEE28) zero-sleep loop at 0x1FF0D2 / 0x1FF12E -> only set did_any_work when [item+0xC]
;        changes or an item is erased, so zero-progress passes fall through to 0x1FF18C Sleep(1) / LWb.
;   UTM: KTGLGraph.Cache.UpdateTileMapping (0x126630) ABOVE_NORMAL spin when fence ring full -> snapshot [rdi+0x6b8]
;        before 0x290900; after ReleaseSRWLockExclusive([rdi+0xcc0]), if unchanged & still pending, Sleep(1).

OPTION CASEMAP:NONE

PUBLIC caveMlm, mlm_enable, mlm_pSleep, mlm_loop, mlm_exit, mlm_sleeps, mlm_prog
PUBLIC caveTsqReq, caveTsqSync, tsq_enable, tsq_pSleep, tsq_needsSync
PUBLIC tsq_reqRec, tsq_reqExit, tsq_syncRec, tsq_syncExit
PUBLIC tsq_reqSleeps, tsq_reqProg, tsq_syncSleeps, tsq_syncProg
PUBLIC caveTsmStep, caveTsmCheck, tsm_enable, tsm_stepRes, tsm_chkFall, tsm_chkSkip
PUBLIC tsm_prog, tsm_noProg, tsm_erased, tsm_urgYield
PUBLIC caveUtm, utm_enable, utm_fn, utm_pRelSrw, utm_pSleep, utm_loop, utm_exit, utm_sleeps, utm_prog

ssdata SEGMENT ALIGN(64) READ WRITE 'DATA'

; ---- MLM ([App]MuscleLoadManager) ----
mlm_enable      DD 0
                DD 0
mlm_pSleep      DQ 0            ; KERNEL32!Sleep
mlm_loop        DQ 0            ; Nioh3+0x1FFB62
mlm_exit        DQ 0            ; Nioh3+0x1FFD13
mlm_lastBeg     DQ 0            ; previous pass [r14+0x218]
mlm_lastEnd     DQ 0            ; previous pass [r14+0x220]
mlm_sleeps      DQ 0            ; Sleep(1) calls on zero-erase passes
mlm_prog        DQ 0            ; passes where vector changed (no sleep)

ALIGN 64
; ---- TSQ (RequestLoadJob + TrySyncJob) ----
tsq_enable      DD 0
                DD 0
tsq_pSleep      DQ 0            ; KERNEL32!Sleep
tsq_needsSync   DQ 0            ; Nioh3+0x1FF1E4 (NeedsTrySync)
tsq_reqRec      DQ 0            ; Nioh3+0x1343CEC (RequestLoadJob recycle)
tsq_reqExit     DQ 0            ; Nioh3+0x1343CF8 (RequestLoadJob return 0)
tsq_syncRec     DQ 0            ; Nioh3+0x1343D2D (TrySyncJob recycle -> flows into LWs if LW=1)
tsq_syncExit    DQ 0            ; Nioh3+0x1343D75 (TrySyncJob return 0)
ALIGN 64
tsq_reqSleeps   DQ 0            ; RequestLoadJob zero-progress Sleep(1) calls
tsq_reqProg     DQ 0            ; RequestLoadJob progress/done passes
tsq_syncSleeps  DQ 0            ; TrySyncJob zero-progress Sleep(1) + wake-skip passes
tsq_syncProg    DQ 0            ; TrySyncJob progress/done passes

ALIGN 64
; ---- TSM ([App]TrySyncManager) ----
tsm_enable      DD 0
                DD 0
tsm_stepRes     DQ 0            ; Nioh3+0x1FF0EB (after inline TrySync step)
tsm_chkFall     DQ 0            ; Nioh3+0x1FF133 (fallthrough to queue check / Sleep(1))
tsm_chkSkip     DQ 0            ; Nioh3+0x1FF192 (skip Sleep(1))
tsm_prog        DQ 0            ; inline steps where [item+0xC] changed
tsm_noProg      DQ 0            ; inline steps where [item+0xC] did NOT change
tsm_erased      DQ 0            ; passes where >=1 item was erased from [r14+0x230]
tsm_urgYield    DQ 0            ; urgent-item zero-progress passes allowed to reach Sleep(1)

ALIGN 64
; ---- UTM (KTGLGraph.Cache.UpdateTileMapping) ----
utm_enable      DD 0
                DD 0
utm_fn          DQ 0            ; Nioh3+0x290900
utm_pRelSrw     DQ 0            ; KERNEL32!ReleaseSRWLockExclusive
utm_pSleep      DQ 0            ; KERNEL32!Sleep
utm_loop        DQ 0            ; Nioh3+0x126660
utm_exit        DQ 0            ; Nioh3+0x1266B4
utm_sleeps      DQ 0            ; Sleep(1) calls on zero-progress (ring-full) passes
utm_prog        DQ 0            ; passes where [rdi+0x6b8] advanced

ssdata ENDS

.code

; ---- MLM: site 0x1FFD0D `jne 0x1ffb62` (6 B) -> jmp caveMlm + nop.
; Entered right after both mutexes ([r14+0x48] and [r14+0x188]) are unlocked and `cmp byte [r14+0x24c],0` ran.
; rcx = [r14+0x218] (begin), r15 = [r14+0x220] (end), rsp is 16-aligned in 0x1FF320 body; all volatile regs dead at targets.
caveMlm PROC
    je      mlmExit
    cmp     dword ptr [mlm_enable], 0
    je      mlmLoop
    cmp     r15, qword ptr [mlm_lastEnd]
    jne     mlmChanged
    cmp     rcx, qword ptr [mlm_lastBeg]
    jne     mlmChanged
    lock inc qword ptr [mlm_sleeps]
    sub     rsp, 20h
    mov     ecx, 1
    call    qword ptr [mlm_pSleep]
    add     rsp, 20h
    jmp     qword ptr [mlm_loop]
mlmChanged:
    mov     qword ptr [mlm_lastEnd], r15
    mov     qword ptr [mlm_lastBeg], rcx
    lock inc qword ptr [mlm_prog]
mlmLoop:
    jmp     qword ptr [mlm_loop]
mlmExit:
    mov     qword ptr [mlm_lastEnd], 0
    mov     qword ptr [mlm_lastBeg], 0
    jmp     qword ptr [mlm_exit]
caveMlm ENDP

; ---- TSQr: site 0x1343CDD in RequestLoadJob::Execute (0x1343CB0) `mov rax,[rcx]; call [rax+8]` (6 B) -> jmp caveTsqReq + nop.
; rbx = job, rcx = item ([rbx+0x38]), rdx = ctx ([rbx+0x48]), rsp is 16-aligned (push rbx; sub rsp,20h).
caveTsqReq PROC
    push    rsi
    sub     rsp, 28h
    mov     esi, dword ptr [rcx + 8]
    mov     rax, qword ptr [rcx]
    call    qword ptr [rax + 8]
    mov     eax, dword ptr [rbx + 24h]
    and     al, 0Fh
    cmp     al, 1
    je      tsqReqOut
    cmp     dword ptr [tsq_enable], 0
    je      tsqReqGoRec
    mov     rcx, qword ptr [rbx + 38h]
    test    rcx, rcx
    jz      tsqReqMadeProg
    cmp     dword ptr [rcx + 8], esi
    jne     tsqReqMadeProg
    mov     rax, qword ptr [rcx]
    call    qword ptr [rax + 50h]
    test    al, al
    jnz     tsqReqMadeProg
    mov     rcx, qword ptr [rbx + 38h]
    mov     rax, qword ptr [rcx]
    call    qword ptr [rax + 58h]
    test    al, al
    jnz     tsqReqMadeProg
    lock inc qword ptr [tsq_reqSleeps]
    mov     ecx, 1
    call    qword ptr [tsq_pSleep]
    jmp     tsqReqGoRec
tsqReqMadeProg:
    lock inc qword ptr [tsq_reqProg]
tsqReqGoRec:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [tsq_reqRec]
tsqReqOut:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [tsq_reqExit]
caveTsqReq ENDP

; ---- TSQt: site 0x1343D1E in TrySyncJob::Execute (0x1343D00) `mov rax,[rcx]; call [rax+10h]` (6 B) -> jmp caveTsqSync + nop.
; Disjoint from LWs (0x1343D35..0x1343D3D). Progress/done passes flow through 0x1343D2D -> LWs -> JobWakeOneInPool;
; zero-progress still-pending passes Sleep(1), set RecycleToSelf, skip redundant JobWakeOneInPool & spurious LW SetEvent.
caveTsqSync PROC
    push    rsi
    sub     rsp, 28h
    mov     esi, dword ptr [rcx + 0Ch]
    mov     rax, qword ptr [rcx]
    call    qword ptr [rax + 10h]
    mov     eax, dword ptr [rbx + 24h]
    and     al, 0Fh
    cmp     al, 1
    je      tsqSyncOut
    cmp     dword ptr [tsq_enable], 0
    je      tsqSyncGoRec
    mov     rcx, qword ptr [rbx + 38h]
    test    rcx, rcx
    jz      tsqSyncMadeProg
    cmp     dword ptr [rcx + 0Ch], esi
    jne     tsqSyncMadeProg
    call    qword ptr [tsq_needsSync]
    test    al, al
    jz      tsqSyncMadeProg
    lock inc qword ptr [tsq_syncSleeps]
    mov     ecx, 1
    call    qword ptr [tsq_pSleep]
    mov     eax, 1
    xchg    dword ptr [rbx + 34h], eax
    or      dword ptr [rbx + 24h], 1
    jmp     tsqSyncOut
tsqSyncMadeProg:
    lock inc qword ptr [tsq_syncProg]
tsqSyncGoRec:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [tsq_syncRec]
tsqSyncOut:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [tsq_syncExit]
caveTsqSync ENDP

; ---- TSMa: site 0x1FF0D2 in [App]TrySyncManager (0x1FEE28) `mov rax,[rcx]; call [rax+10h]` (6 B) -> jmp caveTsmStep + nop.
; Only sets [rbp+67h] = r13b (1) if [item+0xC] actually changed; preserves sil urgent-item loop-break semantics.
caveTsmStep PROC
    sub     rsp, 30h
    mov     eax, dword ptr [rcx + 0Ch]
    mov     dword ptr [rsp + 20h], eax
    mov     rax, qword ptr [rcx]
    call    qword ptr [rax + 10h]
    mov     rax, qword ptr [rbx]
    movzx   esi, sil
    cmp     dword ptr [tsm_enable], 0
    je      tsmStepStock
    mov     ecx, dword ptr [rsp + 20h]
    cmp     dword ptr [rax + 0Ch], ecx
    je      tsmStepNoProg
    mov     byte ptr [rbp + 67h], r13b
    lock inc qword ptr [tsm_prog]
    jmp     tsmStepUrg
tsmStepStock:
    mov     byte ptr [rbp + 67h], r13b
    jmp     tsmStepUrg
tsmStepNoProg:
    lock inc qword ptr [tsm_noProg]
tsmStepUrg:
    cmp     byte ptr [rax + 57h], 0
    cmovne  esi, r13d
    add     rsp, 30h
    jmp     qword ptr [tsm_stepRes]
caveTsmStep ENDP

; ---- TSMb: site 0x1FF12E in [App]TrySyncManager `test sil,sil; jne 0x1ff192` (5 B) -> jmp caveTsmCheck.
; rbx = old_end ([r14+0x238] before erase), [r12+8] = new_end; marks [rbp+67h]=1 if any item was erased, and only lets
; sil skip Sleep(1) when actual progress or erase occurred so stalled urgent items also reach 0x1FF18C Sleep(1) / LWb.
caveTsmCheck PROC
    cmp     dword ptr [tsm_enable], 0
    je      tsmChkStock
    cmp     rbx, qword ptr [r12 + 8]
    je      tsmChkNoErase
    mov     byte ptr [rbp + 67h], r13b
    lock inc qword ptr [tsm_erased]
tsmChkNoErase:
    test    sil, sil
    jz      tsmChkFall
    cmp     byte ptr [rbp + 67h], 0
    jne     tsmChkSkip
    lock inc qword ptr [tsm_urgYield]
    jmp     qword ptr [tsm_chkFall]
tsmChkStock:
    test    sil, sil
    jnz     tsmChkSkip
tsmChkFall:
    jmp     qword ptr [tsm_chkFall]
tsmChkSkip:
    jmp     qword ptr [tsm_chkSkip]
caveTsmCheck ENDP

; ---- UTM: site 0x126689 in KTGLGraph.Cache.UpdateTileMapping (0x126630) `call 0x290900` (5 B) -> jmp caveUtm.
; Snapshots [rdi+0x6b8] before 0x290900; releases [rdi+0xcc0] SRWLockExclusive; if still pending ([rdi+0x6b8] != [rdi+0x6b4])
; AND [rdi+0x6b8] did not advance (128-entry fence ring full), calls Sleep(1) with NO lock held before looping to 0x126660.
caveUtm PROC
    push    rsi
    sub     rsp, 28h
    mov     esi, dword ptr [rdi + 6B8h]
    call    qword ptr [utm_fn]
    movzx   eax, byte ptr [rdi + 0CC8h]
    lea     rcx, [rdi + 0CC0h]
    test    al, al
    jnz     utmStopRel
    call    qword ptr [utm_pRelSrw]
    mov     eax, dword ptr [rdi + 6B4h]
    mov     edx, dword ptr [rdi + 6B8h]
    cmp     edx, eax
    je      utmDone
    cmp     dword ptr [utm_enable], 0
    je      utmLoop
    cmp     edx, esi
    jne     utmMadeProg
    lock inc qword ptr [utm_sleeps]
    mov     ecx, 1
    call    qword ptr [utm_pSleep]
    jmp     utmLoop
utmMadeProg:
    lock inc qword ptr [utm_prog]
utmLoop:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [utm_loop]
utmStopRel:
    call    qword ptr [utm_pRelSrw]
utmDone:
    add     rsp, 28h
    pop     rsi
    jmp     qword ptr [utm_exit]
caveUtm ENDP

END

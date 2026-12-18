; extraperf.asm - caves of the "Extra performance" options (1.7.59; extraperf.h, notes\extra-performance-settings.md).
;   caveGiScale  GIS1-4 (18745A / 187464 / 187471 / 18747F in GiRenderScalesApply 1872C4): `call GiScaleLookup 187A50`
;                (ecx = which, result xmm0). Calls the original, then xmm0 = max(xmm0 * ep_giMul, ep_giMin). At level 0
;                ep_giMul = 1.0 and ep_giMin = 0.0 (the scales are > 0): the original value. Clobbers what the original
;                clobbers (rax rcx + volatile); the caller keeps nothing in rdx / r8-r11 / xmm1-5 across these calls.
;   caveMeshLod  EPL1 233A49 (GameUpdateTick): `call ApplyMeshletLodScales 2353C0` (rcx = object, rdx = ctx, void). Calls the
;                original, then ExtraPerfLodC(object) scales the 8 floats it wrote at +0xA108. rbx is saved; the caller
;                reloads rcx / rdx after the call and does not read rax.
;   caveFxSim    EPF1 4A5B76: `movss dword ptr [g_ViewGpuEffectSimFraction], xmm1` (8 bytes -> E8 rel32 + 3-byte nop).
;   caveFxDraw   EPF2 4A5B7E: `movss dword ptr [g_ViewGpuEffectDrawFraction], xmm2`.
;                Both store xmm * ep_fxMul to the global (address decoded from the original instruction at install) and
;                leave every register and the flags as they were (xmm1 / xmm2 saved whole, rax saved; lea, not sub/add, moves rsp).
OPTION CASEMAP:NONE

EXTERN ExtraPerfLodC:PROC
EXTERN ExtraPerfResC:PROC
EXTERN ep_resOrig:QWORD
EXTERN ep_giOrig:QWORD
EXTERN ep_lodOrig:QWORD
EXTERN ep_pSimFrac:QWORD
EXTERN ep_pDrawFrac:QWORD
EXTERN ep_giMul:DWORD
EXTERN ep_giMin:DWORD
EXTERN ep_fxMul:DWORD
EXTERN ep_giLastIn:DWORD
EXTERN ep_giLastOut:DWORD
EXTERN ep_drawOrig:QWORD
EXTERN ep_placeOrig:QWORD
EXTERN ep_rdMul:DWORD
EXTERN ep_charFall:QWORD
EXTERN ep_charTake:QWORD
EXTERN ExtraPerfPropC:PROC
EXTERN ep_pamMul:DWORD
EXTERN ep_pamCalls:QWORD
EXTERN ep_pamAllCalls:QWORD
EXTERN ep_pamSpawned:QWORD
EXTERN ep_vfxGpuBase:QWORD
EXTERN ep_vfxPeakGrp:DWORD
EXTERN ep_vfxPeakPart:DWORD
EXTERN ep_fxKeep16:DWORD
PUBLIC caveParticleSpawn
PUBLIC caveFxKeepA, caveFxKeepB, caveFxKeepC, caveFxKeepD
PUBLIC caveGiScale, caveMeshLod, caveFxSim, caveFxDraw, caveRenderDims
PUBLIC caveDrawLimit, cavePlaceDist, caveCharLod, cavePropDist

; Two cave shapes repeat (rewrite M5 F12; same bytes as the hand-written copies):
; FXSTORE_CAVE: replaces `movss [global], xr`; stores xr * ep_fxMul to [pdst] and leaves every register and the flags as
;   they were (xr saved whole, rax saved; lea, not sub/add, moves rsp: the replaced movss sets no flags).
FXSTORE_CAVE MACRO name, xr, pdst
name PROC
    lea     rsp, [rsp-28h]
    movups  xmmword ptr [rsp], xr
    mov     qword ptr [rsp+10h], rax
    mulss   xr, dword ptr [ep_fxMul]
    mov     rax, qword ptr [pdst]
    movss   dword ptr [rax], xr
    mov     rax, qword ptr [rsp+10h]
    movups  xr, xmmword ptr [rsp]
    lea     rsp, [rsp+28h]
    ret
name ENDP
ENDM
; CALLMUL_CAVE: replaces `call orig` whose result is xmm0; returns the original xmm0 * [mul].
CALLMUL_CAVE MACRO name, orig, mul
name PROC
    sub     rsp, 28h
    call    qword ptr [orig]
    mulss   xmm0, dword ptr [mul]
    add     rsp, 28h
    ret
name ENDP
ENDM

.data
ALIGN 4
pamOne REAL4 1.0

.code
caveGiScale PROC
    sub     rsp, 28h                    ; entry 8 mod 16 -> 0 mod 16, 20h shadow space
    call    qword ptr [ep_giOrig]
    movss   dword ptr [ep_giLastIn], xmm0     ; read-back for the stats line
    mulss   xmm0, dword ptr [ep_giMul]
    maxss   xmm0, dword ptr [ep_giMin]
    movss   dword ptr [ep_giLastOut], xmm0
    add     rsp, 28h
    ret
caveGiScale ENDP

caveMeshLod PROC
    push    rbx                         ; entry 8 mod 16 -> 0 mod 16
    sub     rsp, 20h
    mov     rbx, rcx
    call    qword ptr [ep_lodOrig]
    mov     rcx, rbx
    call    ExtraPerfLodC
    add     rsp, 20h
    pop     rbx
    ret
caveMeshLod ENDP

FXSTORE_CAVE caveFxSim, xmm1, ep_pSimFrac      ; EPF1 g_ViewGpuEffectSimFraction

caveFxDraw PROC
    lea     rsp, [rsp-38h]              ; lea: flags untouched (the replaced movss sets none)
    movups  xmmword ptr [rsp], xmm2
    mov     qword ptr [rsp+10h], rax
    mov     qword ptr [rsp+18h], rcx
    mov     qword ptr [rsp+20h], rdx
    pushfq
    mulss   xmm2, dword ptr [ep_fxMul]
    mov     rax, qword ptr [ep_pDrawFrac]
    movss   dword ptr [rax], xmm2
    ; Latch per-view GPU particle counts before ViewRenderSetupEffectParams zeroes them (zero extra hooks)
    mov     rax, qword ptr [ep_vfxGpuBase]
    test    rax, rax
    jz      fxDrawDone
    mov     ecx, dword ptr [rax]        ; 0x45BA554 type-10 groups
    add     ecx, dword ptr [rax+0Ch]    ; 0x45BA560 particle groups
    add     ecx, dword ptr [rax+10h]    ; 0x45BA564 type-11 groups
    cmp     ecx, dword ptr [ep_vfxPeakGrp]
    jbe     fxPartChk
    mov     dword ptr [ep_vfxPeakGrp], ecx
fxPartChk:
    mov     edx, dword ptr [rax+14h]    ; 0x45BA568 GPU particles drawn
    cmp     edx, dword ptr [ep_vfxPeakPart]
    jbe     fxDrawDone
    mov     dword ptr [ep_vfxPeakPart], edx
fxDrawDone:
    popfq
    mov     rdx, qword ptr [rsp+20h]
    mov     rcx, qword ptr [rsp+18h]
    mov     rax, qword ptr [rsp+10h]
    movups  xmm2, xmmword ptr [rsp]
    lea     rsp, [rsp+38h]
    ret
caveFxDraw ENDP

; #151195 ParticleAmount. PAM1 C7023 in EmitterEmit C6FCC (emitter rdi, spawn count xmm7, dt xmm10): replaces
;   movaps xmm6, xmm7 / addss xmm6, [rdi+74h]   (8 bytes -> E8 rel32 + 3-byte nop; returns to C702B cvttss2si r14d, xmm6)
; Every CPU emitter tick (rate * dt, fixed or curve count) and every script burst (dt = 0) passes here, so one multiply thins
; every effect evenly: the fractional accumulator [rdi+74h] carries the rest, so 0.5 emits every second particle of a
; 1-per-tick emitter instead of none. A burst (dt = 0) that asked for >= 1 particle keeps >= 1, so no effect vanishes.
; Scratch: xmm0 (C7030 overwrites it) and the flags (C7041 test r14d sets them before any read). xmm7 = the scaled count on
; return (the sub-frame spacing dt / count and the continuous path at C7317 read it, both want the scaled count).
caveParticleSpawn PROC
    ; Always-on VFX telemetry: count every CPU emission even at stock 100% (preserve rax; flags & xmm0 are scratch)
    push    rax
    inc     qword ptr [ep_pamAllCalls]
    cvttss2si eax, xmm7
    test    eax, eax
    jle     pamCountDone
    cdqe
    add     qword ptr [ep_pamSpawned], rax
pamCountDone:
    pop     rax
    movss   xmm0, dword ptr [ep_pamMul]
    comiss  xmm0, dword ptr [pamOne]
    jae     pamDone                     ; 100 %: the original instructions only
    inc     qword ptr [ep_pamCalls]     ; stats (racy add on purpose: a count, not a lock)
    movaps  xmm6, xmm7                  ; original count
    mulss   xmm7, xmm0
    xorps   xmm0, xmm0
    ucomiss xmm10, xmm0
    jne     pamDone                     ; dt != 0: a rate tick, the accumulator keeps the fraction
    jp      pamDone
    comiss  xmm6, dword ptr [pamOne]
    jb      pamDone                     ; burst of < 1: as scaled
    maxss   xmm7, dword ptr [pamOne]    ; burst of >= 1 keeps at least 1 particle
pamDone:
    movaps  xmm6, xmm7
    addss   xmm6, dword ptr [rdi+74h]
    ret
caveParticleSpawn ENDP

; #67206 XRES: XRS1-4 `call RenderDimsGet 5AC428` (rcx = out {u32 w, u32 h}, returns rax = out). Calls the original, then
; ExtraPerfResC(out) scales w / h by ep_resMul (1.0 = untouched).
caveRenderDims PROC
    ; #67915: the game keeps live values in volatile registers across this call (FsrConfigApply 2998D48 keeps its config
    ; pointer in r10 and writes [r10+20B8] right after; RenderDimsGet itself only touches rax/rcx/rdx/r8/r9). ExtraPerfResC
    ; is C code and clobbers r10/r11/xmm, which crashed Preset 4 at boot (write to 0x20F8 = r10 0x40 + 20B8). So every
    ; volatile register except rax is saved around the whole cave; rax = out on return like the original.
    push    rcx
    push    rdx
    push    r8
    push    r9
    push    r10
    push    r11                         ; entry 8 mod 16 - 48 -> 8 mod 16
    sub     rsp, 98h                    ; -> 0 mod 16: 20h shadow + 6 xmm (60h) + rax slot (80h) + pad
    movups  xmmword ptr [rsp+20h], xmm0
    movups  xmmword ptr [rsp+30h], xmm1
    movups  xmmword ptr [rsp+40h], xmm2
    movups  xmmword ptr [rsp+50h], xmm3
    movups  xmmword ptr [rsp+60h], xmm4
    movups  xmmword ptr [rsp+70h], xmm5
    mov     rcx, qword ptr [rsp+98h+28h] ; the caller's rcx (out), untouched so far - reload for clarity
    call    qword ptr [ep_resOrig]
    mov     qword ptr [rsp+80h], rax
    mov     rcx, rax
    call    ExtraPerfResC
    movups  xmm0, xmmword ptr [rsp+20h]
    movups  xmm1, xmmword ptr [rsp+30h]
    movups  xmm2, xmmword ptr [rsp+40h]
    movups  xmm3, xmmword ptr [rsp+50h]
    movups  xmm4, xmmword ptr [rsp+60h]
    movups  xmm5, xmmword ptr [rsp+70h]
    mov     rax, qword ptr [rsp+80h]
    add     rsp, 98h
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdx
    pop     rcx
    ret
caveRenderDims ENDP

; #67225 RenderDistance. Both call caves return the original xmm0 multiplied by ep_rdMul (1.0 = stock).
; Callers of GetDrawDistanceLimit / GetPlaceableDrawDistance consume xmm0 as a distance and keep nothing else.
CALLMUL_CAVE caveDrawLimit, ep_drawOrig, ep_rdMul     ; RDD1-5 GetDrawDistanceLimit
CALLMUL_CAVE cavePlaceDist, ep_placeOrig, ep_rdMul    ; RDP1-10 GetPlaceableDrawDistance

; Replaces `comiss xmm6, xmm8; ja rel8` (6 bytes). xmm8 is the character draw-distance limit; xmm6 is the camera
; distance. Scale the limit, then take the original branch. Continuations are absolute so another build's rel8 still
; lands on the right instruction. jmp does not clobber the comiss flags.
caveCharLod PROC
    mulss   xmm8, dword ptr [ep_rdMul]
    comiss  xmm6, xmm8
    ja      rdCharTake
    jmp     qword ptr [ep_charFall]
rdCharTake:
    jmp     qword ptr [ep_charTake]
caveCharLod ENDP

; Replaces the property-record memcpy inside PropTableReadParamsBatch16. rcx/rdx/r8 are the memcpy args; [rsi] is the
; property hash (the site's cmp [rsi], eax). ExtraPerfPropC copies, then scales the destination for the distance keys.
cavePropDist PROC
    sub     rsp, 28h
    mov     r9d, dword ptr [rsi]
    call    ExtraPerfPropC
    add     rsp, 28h
    ret
cavePropDist ENDP

; XPRT even thinning (EPK1-4). The engine's per-view GPU effect budget (fraction < 1) counts the eligible groups, keeps
; floor(count x fraction), then walks the effect pools in list order and drops EVERY group once the running total reaches
; the budget (`cmp budget, running / jb skip`): the first pools keep everything, the later ones lose all their groups, so
; whole effects vanish. Each EPK site replaces `test flag,flag / je +5 / cmp budget,running / jb skip` (10 bytes ->
; E8 rel32 + 5-byte nop) with a per-group decision that thins every pool evenly instead:
;   - flag clear (pool not cullable / fraction 1): keep, as the game does;
;   - ep_fxKeep16 >= 10000h (XPRTMode = 1, the old budget): the original compare;
;   - the pool's last group (remaining counter == 1): always kept, so every effect keeps at least one group;
;   - else keep when hash(group address) <= ep_fxKeep16 (fraction x 65536): a stable per-slot decision (no flicker from
;     list order), about the chosen share of every pool.
; Skip = return to the original jb target: [rsp] (site + 5) += 5 + disp8. Clobbers only the flags (the code after
; both targets sets them before reading); rax is saved.
FXKEEP_CAVE MACRO name, flag, budget, running, remain, delta
name PROC
    test    flag, flag
    jz      @F                          ; not a culled pool: keep
    cmp     dword ptr [ep_fxKeep16], 10000h
    jae     name&_stock
    cmp     remain, 1
    je      @F                          ; last group of the pool: always kept
    push    rax
    mov     rax, rbx
    shr     rax, 4
    imul    eax, eax, -1640531535       ; 9E3779B1h (Fibonacci hash of the slot address)
    shr     eax, 16
    cmp     dword ptr [ep_fxKeep16], eax
    pop     rax                         ; pop keeps the flags
    jae     @F                          ; hash <= keep: kept
name&_skip:
    add     qword ptr [rsp], delta
@@:
    ret
name&_stock:
    cmp     budget, running
    jb      name&_skip
    ret
name ENDP
ENDM

FXKEEP_CAVE caveFxKeepA, sil, r12d, r14d, rdi, 33h   ; EPK1 74E5E (sim pass): test sil / cmp r12d,r14d / jb +2Eh
FXKEEP_CAVE caveFxKeepB, bpl, r12d, esi, rdi, 32h    ; EPK2 386232 (draw pass): test bpl / cmp r12d,esi / jb +2Dh
FXKEEP_CAVE caveFxKeepC, bpl, r12d, r14d, rsi, 33h   ; EPK3 321E4D0 (sim pass, 2nd copy): cmp r12d,r14d / jb +2Eh
FXKEEP_CAVE caveFxKeepD, bpl, r15d, r14d, rsi, 33h   ; EPK4 321E853 (draw pass, 2nd copy): cmp r15d,r14d / jb +2Eh

END

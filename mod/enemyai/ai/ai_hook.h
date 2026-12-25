// ai_hook.h - how the overhaul hooks the game. Included by ai_host.h; tests/ai/run_sliders_test.c.
#pragma once
// ---- hooks: shared/hookchain.h (another mod may hook the same place before or after us), claimed in Core's ledger first ----
// site: the address in this game; stock[nstock]: the bytes expected there; nhead (5..16): whole instructions without a relative operand.
static int AiHookAt(void** slot, uint64_t site, const uint8_t* stock, int nstock, int nhead, void* detour, const char* what) {
    uint8_t* s = (uint8_t*)site; uint8_t* stub = 0; uintptr_t prev = 0, fd = 0; int chained = 0, rc = HC_FOREIGN; const Nioh3CoreApi* c = N3ToolCore();
    *slot = 0; if (site < B + HOOK_MIN_RVA) { Log("%s: not found on this game version, stays stock", what); return 0; }
    { const int same = !memcmp(s, stock, (size_t)nhead); const unsigned jl = same ? 0 : HcForeignJump(s, s, &fd); int ok = same || jl;
      for (int i = (int)jl > nhead ? (int)jl : nhead; ok && i < nstock; ++i) ok = s[i] == stock[i] || (jl && s[i] == 0x90);   // an earlier hook (the [BossAI] ones too) may pad the head it replaced
      if (!ok) { Log("%s: the game code there is not what it should be, stays stock", what); return 0; } }
    if (c && !c->hook_claim(site, (uint32_t)nhead, AI_TAG)) { const char* o = c->hook_owner(site); Log("%s: this place belongs to %s, stays stock", what, o ? o : "another mod"); return 0; }
    if ((stub = HcNearPage(s, 0x1000)) != 0) {
        HookChainCtx x = {s, stub + 32, nhead, slot}; const uint64_t d = (uint64_t)detour;
        stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &d, 8);   // jmp [rip+0] -> detour
        rc = HcChainHead(s, stock, (unsigned)nhead, (uintptr_t)stub, HookChainBack, &x, &chained, &prev);
    } else rc = HC_RANGE;
    if (rc != HC_OK) { *slot = 0; if (stub) VirtualFree(stub, 0, MEM_RELEASE); Log("%s: hook refused (%d), stays stock", what, rc); return 0; }
    Log("%s: hooked at exe+%llX%s", what, (unsigned long long)(site - B), chained ? " (behind another mod's hook)" : ""); return 1;
}
#define AI_HOOK(slot, site, stock, nhead, detour, what) AiHookAt((void**)&(slot), (uint64_t)(site), (stock), (int)sizeof(stock), (nhead), (void*)(detour), (what))
// one call instruction (E8 rel32) in the game: make it call detour; *slot = what it called
static void AiCallPublish(void* ctx, uintptr_t prev) { *(void* volatile*)ctx = (void*)prev; MemoryBarrier(); }
static int AiHookCall(void** slot, uint8_t* site, void* detour, const char* what) {
    const Nioh3CoreApi* c = N3ToolCore(); uint8_t* stub = 0; uintptr_t prev = 0; int rc = HC_RANGE; const uint64_t d = (uint64_t)detour;
    if (site[0] != 0xE8) { Log("%s: no call there, stays stock", what); return 0; }
    if (c && !c->hook_claim((uint64_t)site, 5, AI_TAG)) { Log("%s: this place belongs to another mod, stays stock", what); return 0; }
    if ((stub = HcNearPage(site, 0x1000)) != 0) { stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &d, 8);
        FlushInstructionCache(GetCurrentProcess(), stub, 14); rc = HcChainCall(site, (uintptr_t)stub, AiCallPublish, slot, &prev); }
    if (rc != HC_OK) { Log("%s: hook refused (%d), stays stock", what, rc); if (stub) VirtualFree(stub, 0, MEM_RELEASE); return 0; }
    return 1;
}

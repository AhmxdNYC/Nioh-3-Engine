// forms_hits.inc - seal hits from game data, end on hit (bosslog.cpp 7101-8299).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// human #135146 / TASK #135148: [Spirit] SealHitsData (default 1): the core's hit count is read from the seal's loaded action data at bind
// (seal_data_hits.h; same memory path as Training auto_moves_game.h AmLoadImg: action object P = [[[chr+0x3B0]+8]+0xE8], file descriptor
// X = [P+0x30], X +0x88 action objects / +0x90 row pointers / u16 +0x98 count, object +0x40 hitbox row pointer array, u16 +0x48 first,
// +0x4A count). 1 = a certain data count is used before (and over) a learned one; 2 = logged only; 0 = off. Read only.
std::atomic<int> g_sealHitsData{1};
std::atomic<int> g_sealLiveEnd{1};  // TASK #146322: [Spirit] SealLiveEnd (default 1, 0 = the count rules): the form ends from the seal's live next-move state (SdhLiveDone); hit / helper counts only log
std::atomic<int> g_sealEndFrame{1};  // TASK #140119: [Spirit] SealEndFrame (default 1, 0 = off): data-mapped forms end on the seal's action frame (SdhEndFrameOf)
SdhResult g_sdhLastRead; bool g_sdhLastReadOk = false;  
SdhLiveTab g_sdhLive;  // TASK #146322: per-action table of the last file read
bool g_sdhDumpAll = false;  int g_sdhKindN = 0; uint16_t g_sdhKindId[64]; uint8_t g_sdhKind[64]; uint16_t g_sdhKindEnd[64];  // TASK #138533: last damaging row end frame, SC_FAST_NO_END = not certain  // TASK #137616: last file read, per action can-hit  // TASK #137616: SealDataHits logs every action of the file (Fast summon trace)  // TASK #135803: shape of the last SealDataHits read (bind copies it)
SdhDurTable g_sealDurs;  // TASK #135613: per-core attack duration (bind -> live end) of full forms this session, game thread only
SdhDurTable g_sealLastHit;  // TASK #136328: per-core last hit close (bind -> close) of full forms this session, game thread only
// TASK #144038 (human #144019 'speed up after last hit not working'): the last hit closes BEFORE the after-hit speed-up starts, so a sped
// form still gives a true full-form last hit. Regression #143747 put this learn under the sped-session guard with the duration: after one
// slow first form (live 01:11:57 92E03 976 ms) every sped form closed at ~780 ms, was judged short and never turned back early. Only a burst
// that closed after the speed-up (played sped) is not learned. lastCloseSess = s after the press.
bool SealLastHitUnsped(double sess, double lastCloseSess) {
    return g_afterHitSpedSess.load() != sess || lastCloseSess <= g_afterHitT0.load() - sess + 0.001;
}
void SealLastHitNote(uint32_t sid, double lastCloseSess, double boundSess, const char* why) {
    if (!sid || lastCloseSess <= 0 || boundSess < 0 || lastCloseSess <= boundSess) return;
    const int ms = (int)((lastCloseSess - boundSess) * 1000.0), was = g_sealLastHit.Get(sid);
    Log("SealExitAfterShot core %X: full-form last hit closed %d ms after bind (%s, x1 %d ms, was %d)", sid, ms, why, g_sealLastHit.Note(sid, ms, g_sealMul.load()), was);
}
int SealDataHits(uint64_t seal, uint32_t sid, char* desc, size_t cap) {
    desc[0] = 0; g_sdhLastReadOk = false;
    uint64_t ai = 0, ctrl = 0, P = 0, X = 0, A = 0, RP = 0; uint32_t curId = 0; uint16_t n = 0;
    if (!Rd(seal + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P, curId)) { snprintf(desc, cap, "no action object"); return -1; }
    if (!Rd(P + 0x30, X) || !X || !Rd(X + 0x88, A) || !A || !Rd(X + 0x90, RP) || !RP || !Rd(X + 0x98, n) || !n || n > 2048) {
        snprintf(desc, cap, "descriptor %llX unreadable (n %u)", (unsigned long long)X, n); return -1;
    }
    std::vector<uint64_t> rp(n);
    if (!Copy(rp.data(), RP, 8u * n)) { snprintf(desc, cap, "row pointers unreadable"); return -1; }
    uint64_t stride = 0, r0 = 0;
    if (Rd(A + 0x20, r0) && r0 == rp[0]) {
        if (n == 1) stride = 0xF0;
        else for (uint64_t sd = 8; sd <= 0x800 && !stride; sd += 8) { uint64_t r1 = 0; if (Rd(A + sd + 0x20, r1) && r1 == rp[1]) stride = sd; }
    }
    if (!stride) { snprintf(desc, cap, "action objects do not match the row pointers"); return -1; }
    std::vector<SdhAction> acts(n);
    std::vector<std::vector<uint8_t>> rows(n);
    for (int k = 0; k < n; ++k) {
        const uint64_t o = A + (uint64_t)k * stride; uint8_t row[SDH_ROW]; uint64_t rk = 0, h = 0; uint16_t fc[2] = {0, 0};
        if (!Rd(o + 0x20, rk) || rk != rp[k] || !Copy(row, rp[k], SDH_ROW)) { snprintf(desc, cap, "action %d unreadable", k); return -1; }
        SdhAction& a = acts[k];
        a.id = SdhU16(row, 0xC); a.next = SdhU16(row, 0xE0);
        for (int e = 0; e < SDH_EVENTS; ++e) { a.ev[e] = SdhU16(row, 0x40 + 6 * e); a.evFrame[e] = SdhU16(row, 0x42 + 6 * e); }
        Rd(o + 0x40, h); Copy(fc, o + 0x48, 4);
        const int cnt = fc[1] > SDH_MAXROWS ? SDH_MAXROWS : fc[1];
        if (h) rows[k].resize((size_t)cnt * SDH_HB);
        for (int i = 0; i < cnt && h; ++i) {
            uint64_t q = 0;
            if (!Rd(h + 8u * (uint64_t)(fc[0] + i), q) || !q || !Copy(rows[k].data() + (size_t)i * SDH_HB, q, SDH_HB)) { snprintf(desc, cap, "action %X hitbox row %d unreadable", a.id, i); return -1; }
            ++a.nhb;
        }
        a.hb = rows[k].empty() ? nullptr : rows[k].data();
    }
    if (g_sdhDumpAll) {  // TASK #137616: one line per action: id, finish link, damaging timed bursts, first start / last end, untimed, events
        for (int k = 0; k < n; ++k) {
            const SdhAction& a = acts[k]; int ut = 0, w = 0; uint16_t le = 0;
            const int b = SdhActionBursts(a, &ut, &w, &le);
            char ev[160]; int o = 0; ev[0] = 0;
            for (int e = 0; e < SDH_EVENTS && o < 150; ++e) if (a.ev[e] && a.ev[e] != 0xFFFF) o += snprintf(ev + o, sizeof ev - o, " %u@f%u", a.ev[e], a.evFrame[e]);
            Log("FastSummon file chr %llX action[%d] %X -> %X: rows %d, bursts %d (first f%u, last ends f%u), untimed %d, events%s%s", (unsigned long long)seal, k,
                a.id, a.next, a.nhb, b, b ? SdhActionFirstStart(a) : 0, le, ut, ev, a.id == (uint16_t)curId ? " <- current" : "");
            // TASK #146620 (human #146616/#146622, Doji 5129B: data window C53 f356..366, live seal hit ~f156..166, action left at f315):
            // the raw hitbox rows and the frame words of the current action's row, to prove which frame base the game tests them against.
            if (a.id == (uint16_t)curId) {
                uint8_t ar[SDH_ROW];
                if (Copy(ar, rp[k], SDH_ROW))
                    Log("SealRowDump core %X act %X row words +24=%d +26=%d +E8=%d +EA=%d +EC=%d (move end, <0 = clip end; notes/move-end-146620.md) +EE=%d +100=%d +102=%d", sid, a.id, (int16_t)SdhU16(ar, 0x24),
                        (int16_t)SdhU16(ar, 0x26), (int16_t)SdhU16(ar, 0xE8), (int16_t)SdhU16(ar, 0xEA), (int16_t)SdhU16(ar, 0xEC), (int16_t)SdhU16(ar, 0xEE), (int16_t)SdhU16(ar, 0x100), (int16_t)SdhU16(ar, 0x102));
                for (int i = 0; i < a.nhb; ++i) {
                    const uint8_t* r = a.hb + (size_t)i * SDH_HB;
                    Log("SealRowDump core %X act %X hitbox %d: start %u end %u len %u power %u element %u group %u", sid, a.id, i, SdhU16(r, 8), SdhU16(r, 0xA),
                        SdhU16(r, 0xC), SdhU16(r, 0x10), SdhU16(r, 0x12), r[0xA5]);
                }
            }
        }
    }
    g_sdhKindN = 0;  // TASK #137616: can this action hit (damaging row timed / untimed, or a spawn event 20000+)
    for (int k = 0; k < n && g_sdhKindN < 64; ++k) {
        int ut = 0, w = 0; uint16_t le = 0; bool sp = false;
        const int b = SdhActionBursts(acts[k], &ut, &w, &le);
        for (int e = 0; e < SDH_EVENTS; ++e) sp |= acts[k].ev[e] >= 20000 && acts[k].ev[e] != 0xFFFF;
        g_sdhKindEnd[g_sdhKindN] = (uint16_t)(b > 0 && !ut && !sp && le > 0 ? le : SC_FAST_NO_END);  // TASK #138533
        g_sdhKindId[g_sdhKindN] = acts[k].id; g_sdhKind[g_sdhKindN++] = (uint8_t)(b || ut || sp ? SC_FAST_ACT_HIT : SC_FAST_ACT_NOHIT);
    }
    // TASK #141728: spawned objects (sub-table 7, 336-byte rows) and components (sub-table 8, 80-byte rows) of the same descriptor, the
    // pointer-array + u16 count form Nioh3Training auto_moves_game.h AmLoadImg reads (X +0x1A0 / +0x1A8, +0x1B0 / +0x1B8, found live on
    // Yamagata 2026-11-20). Each array must be contiguous at its record size; anything else leaves the objects out (every spawn may hit).
    {
        uint64_t a7 = 0, a8 = 0; uint16_t c7 = 0, c8 = 0; bool ok = false;
        std::vector<uint8_t> o7, o8;
        if (Rd(X + 0x1A0, a7) && a7 && Rd(X + 0x1A8, c7) && c7 && c7 <= 4096 && Rd(X + 0x1B0, a8) && Rd(X + 0x1B8, c8) && c8 <= 8192 && (!c8 || a8)) {
            o7.resize((size_t)c7 * SDH_OBJ); o8.resize((size_t)c8 * SDH_OBJC); ok = true;
            uint64_t b7 = 0, b8 = 0;
            for (int i = 0; ok && i < c7; ++i) { uint64_t q = 0; ok = Rd(a7 + 8u * (uint64_t)i, q) && q && (i ? q == b7 + (uint64_t)i * SDH_OBJ : (b7 = q, true)) && Copy(o7.data() + (size_t)i * SDH_OBJ, q, SDH_OBJ); }
            for (int i = 0; ok && i < c8; ++i) { uint64_t q = 0; ok = Rd(a8 + 8u * (uint64_t)i, q) && q && (i ? q == b8 + (uint64_t)i * SDH_OBJC : (b8 = q, true)) && Copy(o8.data() + (size_t)i * SDH_OBJC, q, SDH_OBJC); }
        }
        if (ok) { std::vector<uint8_t> memo(c7, 0); SdhMarkSpawnHits(acts.data(), (int)n, o7.data(), c7, c8 ? o8.data() : nullptr, c8, memo.data()); }
        else if (c7) {
            static uint64_t objLogX = 0;
            if (objLogX != X) { objLogX = X; Log("SealHitsData file %llX: spawned objects unreadable (%u objects, %u components) - every spawn counts as a hit source", (unsigned long long)X, c7, c8); }
        }
    }
    {   // TASK #146322: per action of this file (the seal's own, not chained): can it hit, its last source frame, untimed rows, finish link
        SdhLiveTab lt; std::vector<SdhAction> one(acts);
        for (int k = 0; k < n && lt.n < SDH_LT_MAX; ++k) {
            const uint16_t nx = one[k].next; one[k].next = 0xFFFF;
            const SdhResult s1 = SdhCount(one.data(), (int)n, acts[k].id); one[k].next = nx;
            const int i = lt.n++;
            lt.id[i] = acts[k].id; lt.next[i] = acts[k].next; lt.hit[i] = s1.srcIdx == 0; lt.srcEnd[i] = s1.srcEnd; lt.untimed[i] = s1.srcUntimed;
            lt.rowEnd[i] = acts[k].id != SDH_IDLE_ACT ? SdhActionLastRowEnd(acts[k]) : 0;  // TASK #148301
            if (lt.rowEnd[i] > lt.srcEnd[i]) Log("SealLiveTab file %llX act %X: last hitbox row ends f%u, damaging sources f%u", (unsigned long long)X, acts[k].id, lt.rowEnd[i], lt.srcEnd[i]);
        }
        g_sdhLive = lt;
    }
    const SdhResult r = SdhCount(acts.data(), (int)n, (uint16_t)curId);
    g_sdhLastRead = r; g_sdhLastReadOk = r.chain > 0;  // TASK #135803
    char d[200]; SdhDescribe(r, d, sizeof d);
    snprintf(desc, cap, "bound in %X, file %llX %u actions: %s", curId, (unsigned long long)X, n, d);
    (void)sid;
    return r.certain() ? r.bursts : 0;
}
std::atomic<int> g_sehMode{0};
uint64_t g_sehKid[8] = {};
double g_sehKidT[8] = {};
struct PressHitSource { uint64_t actor; double at; };
std::vector<PressHitSource> g_pressHitSources;
double g_hitSourceSnapshot = -100;
struct RetiredFormSeal { uint64_t actor, root; uint32_t key; };
std::vector<RetiredFormSeal> g_retiredFormSeals;
bool FormSealExited(uint64_t actor) {
    if (!actor) return false;
    for (auto it=g_retiredFormSeals.begin();it!=g_retiredFormSeals.end();) {
        uint32_t key=0; uint64_t root=0;
        const int present=FormHideSealPresent(ActorTableGlobal(),it->actor);
        const bool reused=(Rd(it->actor,key) && key!=it->key) || (Rd(it->actor+0x20,root) && root!=it->root);
        if (present==0 || reused) it=g_retiredFormSeals.erase(it);
        else { if(it->actor==actor)return true; ++it; }
    }
    return false;
}
void RetireFormSeals(uint64_t seal) {
    std::vector<uint64_t> actors{seal};
    if(g_hitSourceSnapshot==g_pressSnap.t) for(const auto& entry:g_pressHitSources) actors.push_back(entry.actor);
    for(uint64_t actor:actors) {
        if(!actor || actor==FkPlayer() || FormSealExited(actor))continue;
        uint32_t key=0;uint64_t root=0;
        if(Rd(actor,key)&&Rd(actor+0x20,root))g_retiredFormSeals.push_back({actor,root,key});
    }
}
uint64_t PressPrimarySeal(double* at) {
    if (g_hitSourceSnapshot != g_pressSnap.t || g_pressSnap.t <= 0) return 0;
    const uint32_t wanted = g_pickT.load() >= g_pressSnap.t - 1.5 ? g_pickCore.load() : 0;
    const PressHitSource* first = nullptr;
    for (const auto& entry : g_pressHitSources) {
        if (entry.at < g_pressSnap.t || AliveAtPress(entry.actor) || FormSealExited(entry.actor)) continue;
        if (!first) first = &entry;
        uint32_t key = 0;
        if (wanted && Rd(entry.actor, key) && (key >> 4) == wanted) { *at = entry.at; return entry.actor; }
    }
    // GH #127: a pressed core read from the equipped Yang slots (game tables) is certain: no blind first-spawn fallback then (that is how
    // an unrelated actor near the player became the form). A core only learned from an earlier use may be stale (new equip): keep the fallback.
    if (wanted && g_equippedReady.load()) return 0;
    if (first) { *at = first->at; return first->actor; }
    return 0;
}
void SealEndOnHitNoteSpawn(uint64_t chr) {  // 65A8A8 spawn path (FormKeySealNote), any chr near the player
    if (!chr) return;  // human #60327: natural mode counts bursts too
    if (g_hitSourceSnapshot != g_pressSnap.t) {
        g_pressHitSources.clear(); g_hitSourceSnapshot = g_pressSnap.t;
    }
    if (g_pressSnap.t > 0 && Now() >= g_pressSnap.t) {
        auto found = std::find_if(g_pressHitSources.begin(), g_pressHitSources.end(),
            [chr](const PressHitSource& s) { return s.actor == chr; });
        if (found == g_pressHitSources.end()) {
            g_retiredFormSeals.erase(std::remove_if(g_retiredFormSeals.begin(),g_retiredFormSeals.end(),
                [chr](const RetiredFormSeal& r){return r.actor==chr;}),g_retiredFormSeals.end());
            PressGhostForget(chr); g_pressHitSources.push_back({chr, Now()}); }
    }
    static int n = 0;
    // pc2 #57781: a chr address the game reuses (LEFT's helper EE49E, from the 6th form on) gets its time refreshed; a stale time made
    // the burst test skip its colliders, so burst 1 (28 colliders) was never counted and the ghost exit never fired
    for (int i = 0; i < 8; ++i) if (g_sehKid[i] == chr) { g_sehKidT[i] = Now(); return; }
    g_sehKid[n % 8] = chr; g_sehKidT[n % 8] = Now(); ++n;
}
// human #61056 (pc live read #61061): [Spirit] SealHitAtkOnly=1 (default) - only ATTACK colliders count as a hit: pool objects with an attack
// data pointer [o+B0] != 0. The bottom core 56359 keeps 5 body colliders ([o+B0]=0, [o+1E8]=-1) alive from the bind to its despawn (4.06 s),
// so its burst never closed and the form ran into the idle pose; its real hits are one extra collider at 0.64 / 0.97 / 1.69 s. Counts learned
// with the old rule are kept apart: [SealHitsA] / [SealLastHitA] are learned fresh (first use of each core plays in full once).
std::atomic<int> g_sehAtk{1};
// #82127: old aggregate/appearance counts must never seed the corrected observer.
// regression #143031: version 5 since 7fd8d140 counts projectile/effect hits via the owner chain; counts learned in v4 missed them, so
// they are too low and learn only lowers them (a form would end mid-attack). Version 4 sections are left unread; each core relearns once.
const wchar_t* SecHits() { return g_sehAtk.load() > 0 ? L"SealHitsA5" : L"SealHits5"; }
// per-core learned ints: key = the core id in hex, in the mod ini section `sec`
int CoreIniGet(const wchar_t* sec, uint32_t id, int def) {
    wchar_t k[16]; swprintf_s(k, L"%X", id);
    return (int)GetPrivateProfileIntW(sec, k, def, IniPath());
}
void CoreIniSet(const wchar_t* sec, uint32_t id, int v) {
    wchar_t k[16], w[16]; swprintf_s(k, L"%X", id); swprintf_s(w, L"%d", v);
    WritePrivateProfileStringW(sec, k, w, IniPath());
}
// TASK #142009: lowest burst count of COMPLETE forms (idle edge / own despawn) only; caps the tail-watch raise (SdhTailRaise).
const wchar_t* SecHitsFull() { return g_sehAtk.load() > 0 ? L"SealHitsFullA5" : L"SealHitsFull5"; }
int SealFullMinFor(uint32_t id) { return CoreIniGet(SecHitsFull(), id, 0); }
void SealFullMinNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullMinFor(id), v0 = SdhFullMinNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFull(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form minimum %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFull(), why);
}
// TASK #142146: highest complete count ([SealHitsFullMax*]); with [SealHitsFull*] it tells a constant core from a variable one (SdhCountAgreed).
const wchar_t* SecHitsFullMax() { return g_sehAtk.load() > 0 ? L"SealHitsFullMaxA5" : L"SealHitsFullMax5"; }
int SealFullMaxFor(uint32_t id) { return CoreIniGet(SecHitsFullMax(), id, 0); }
void SealFullMaxNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullMaxFor(id), v0 = SdhFullMaxNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFullMax(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form maximum %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFullMax(), why);
}
// TASK #142184: lowest complete count from ALL complete sources (idle edge, own despawn, tail up to the despawn), the pair of
// [SealHitsFullMax*] for SdhCountAgreed. [SealHitsFull*] (idle edge / own despawn only) stays the cap of the tail raise.
const wchar_t* SecHitsFullLow() { return g_sehAtk.load() > 0 ? L"SealHitsFullLowA5" : L"SealHitsFullLow5"; }
int SealFullLowFor(uint32_t id) { return CoreIniGet(SecHitsFullLow(), id, 0); }
void SealFullLowNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullLowFor(id), v0 = SdhFullMinNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFullLow(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form lowest %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFullLow(), why);
}
int SealHitsFor(uint32_t id) { return CoreIniGet(SecHits(), id, 0); }
// #108189: who owned the core's LAST burst in a natural (unfired) form: 1 = only helper actors, 0 = the seal took part, -1 = not learned.
// SealExitOnHelperMs fires only for 1, so a core is played in full once, and a core whose count is merely unknown is never cut.
const wchar_t* SecHelperLast() { return g_sehAtk.load() > 0 ? L"SealHelperLastA5" : L"SealHelperLast5"; }
int SealHelperLastFor(uint32_t id) { return CoreIniGet(SecHelperLast(), id, -1); }
// #108262: the flag is read from the ini once per form at seal bind (like SealHitsFor) and kept here; the per-tick check reads the cache.
// Packed (core id << 8) | (flag + 1); 0 = empty. SealHelperLastLearn updates it so a flag learned this form is seen without a re-read.
std::atomic<uint64_t> g_helperLastCache{0};
int SealHelperLastBind(uint32_t id) {
    const int v = SealHelperLastFor(id);
    g_helperLastCache.store(((uint64_t)id << 8) | (uint64_t)(v + 1));
    return v;
}
int SealHelperLastCached(uint32_t id) {
    const uint64_t c = g_helperLastCache.load();
    return c && (uint32_t)(c >> 8) == id ? (int)(c & 0xFF) - 1 : SealHelperLastBind(id);
}
void SealHelperLastLearn(uint32_t id, int owner, const char* why) {  // owner: 1 helper only, 2 seal took part (0 = no burst, nothing learned)
    if (!id || !owner) return;
    const int v = owner == 1 ? 1 : 0, had = SealHelperLastFor(id);
    g_helperLastCache.store(((uint64_t)id << 8) | (uint64_t)(v + 1));
    if (had == v) return;
    CoreIniSet(SecHelperLast(), id, v);
    Log("SealEndOnHit learn core %X: last burst owned by %s (was %d) -> [%ls] (%s)", id, v ? "a helper only" : "the seal", had, SecHelperLast(), why);
}
// TASK #146170 (human #146168, #145059 "people de transform after throwing the final hitbox whatever it is", projectile may stay active):
// how many distinct thrown helpers (actors the yokai's attack spawns after the form began) open hit bursts in one complete form. Kasha 78A8D
// throws one cart that then hits 4 times on its own (owner order HHHH, one actor); the hit-count guard of TASK #140119 held the form until the
// cart's 4th hit (5.76 s). Once every helper the form throws is out, the form has thrown its final hitbox: the helper exit may fire.
// 0 = not learned (the count guard decides, as before). Learned only from a form that saw the core's whole hit count.
const wchar_t* SecHelperSpawns() { return g_sehAtk.load() > 0 ? L"SealHelperSpawnsA5" : L"SealHelperSpawns5"; }
int SealHelperSpawnsFor(uint32_t id) { return CoreIniGet(SecHelperSpawns(), id, 0); }
void SealHelperSpawnsLearn(uint32_t id, int helpers, const char* order, const char* why) {
    if (!id || helpers <= 0 || !order || !*order || strchr(order, 'S')) return;  // only a form whose every burst came from helpers alone
    const int had = SealHelperSpawnsFor(id);
    if (helpers <= had) return;  // keep the largest: waiting for one helper too many is the safe side
    CoreIniSet(SecHelperSpawns(), id, helpers);
    Log("SealEndOnHit learn core %X: %d thrown helper(s) open its hit bursts (was %d, owner order %s) -> [%ls] (%s)", id, helpers, had, order, SecHelperSpawns(), why);
}
// pc #57269 (human #57262): [Spirit] SealExitFx=1 - exit transition instead of the sped-up tail: at the last-hit close the dark appear
// effects the seal yokai shows when it first spawns (Ibaraki 5129B spawn hit: 63056 63047 6304A 6304D 63050 63053 6307E 63027, from its motion
// timeline 2C72D0 -> 2C6CE0 -> EffectCreate 4CE90C) are spawned on the player through the same wrapper 2C6CE0 the way the Ki pulse 844313 does
// it (P = 0x58 block from 48E97C: +0 bone id, +10 offset, +20 rotation, +30 scale; rcx = effect manager [45B9E38], [rsp+20] = owner chr),
// then after SealExitFxMs the seal is despawned (681E9C) under it and the player restored inside. SealExitFxId = comma list (hex),
// SealExitFxBone = attach bone id (default 0), SealExitFxOwner 0 = player, 1 = seal. SealSpeed still applies; the tail speedup is skipped.
std::atomic<int> g_sxfOn{0};
uint32_t g_sxfIds[12] = {};
int g_sxfN = 0, g_sxfBone = 0, g_sxfOwner = 0, g_sxfMs = 150;
void SealExitFxLoad() {
    g_sxfOn.store(IniInt(L"Spirit", L"SealExitFx", 0));
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"Spirit", L"SealExitFxId", L"63056,63047,6304A,6304D,63050,63053,6307E,63027", b, 256, IniPath());
    g_sxfN = 0;
    for (wchar_t* q = b; *q && g_sxfN < 12;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_sxfIds[g_sxfN++] = (uint32_t)v;
        q = e;
    }
    g_sxfBone = IniInt(L"Spirit", L"SealExitFxBone", 0);
    g_sxfOwner = IniInt(L"Spirit", L"SealExitFxOwner", 0);
    g_sxfMs = IniInt(L"Spirit", L"SealExitFxMs", 150);
    GetPrivateProfileStringW(L"Spirit", L"SealExitFxCore", L"all", b, 256, IniPath());
    g_sxcAll = _wcsnicmp(b, L"all", 3) == 0;
    g_sxcN = 0;
    for (wchar_t* q = b; *q && g_sxcN < 8;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_sxcCore[g_sxcN++] = (uint32_t)v;
        q = e;
    }
    g_ghostFadeMs = IniInt(L"Spirit", L"SealGhostFadeMs", 250);  // human #58173: the yokai fades out in the exit smoke
    g_formMaxSec.store(IniInt(L"Spirit", L"FormMaxSec", 25));
    g_formNeedUseMs.store(IniInt(L"Spirit", L"FormNeedUseMs", 2200)); g_formHelperMs.store(IniInt(L"Spirit", L"FormHelperMs", 1500)); g_noSpawnEndMs.store(IniInt(L"Spirit", L"SealNoSpawnEndMs", 400)); g_formPreload.store(IniInt(L"Spirit", L"FormPreloadCores", 1));  // #136368
    g_orbSpawnMs.store(IniInt(L"Spirit", L"SealOrbSpawnMs", 1800));
    g_formNeedSealActMs.store(IniInt(L"Spirit", L"FormNeedSealActMs", 0)); g_fs0FreshSec.store(IniInt(L"Spirit", L"FormCaptureFreshMs", 1000) / 1000.0); g_sealEndMinMs.store(IniInt(L"Spirit", L"SealEndMinMs", 700)); g_sealCancelEndMs.store(IniInt(L"Spirit", L"SealCancelEndMs", 600));
}
int SealExitFxSpawn(uint64_t owner) {  // game thread; returns effects created
    static int bytesOk = -1;
    if (bytesOk < 0) {
        static const uint8_t w1[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40};
        static const uint8_t w2[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x21, 0x00, 0x48, 0x8B};
        uint8_t b1[sizeof(w1)] = {}, b2[sizeof(w2)] = {};
        bytesOk = Copy(b1, GameAt(Grva(kFxSpawnFn)), sizeof(b1)) && !memcmp(b1, w1, sizeof(w1)) && Copy(b2, GameAt(Grva(kFxParamInitFn)), sizeof(b2)) && !memcmp(b2, w2, sizeof(w2));
        if (!bytesOk) { Log("SealExitFx: 2C6CE0/48E97C bytes not found in this update - off"); PSkip_Off("SoulCores", "SealExitFx", "SealExitFx"); }  // #163749
    }
    if (!bytesOk || !owner) return 0;
    uint64_t mgr = 0;
    if (!Rd(GameAt(Grva(kFxMgrGlobal)), mgr) || !mgr) return 0;
    int made = 0;
    for (int i = 0; i < g_sxfN; ++i) {
        alignas(16) uint8_t P[0x60] = {};
        alignas(16) uint8_t out[0x20] = {};
        __try {
            ((void (*)(void*))(GameAt(Grva(kFxParamInitFn))))(P);
            *(int32_t*)P = g_sxfBone;
            ((void* (*)(uint64_t, void*, uint32_t, void*, uint64_t, uint64_t))(GameAt(Grva(kFxSpawnFn))))(mgr, out, g_sxfIds[i], P, owner, 0);
            ++made;
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SealExitFx: effect %X faulted", g_sxfIds[i]); }
    }
    return made;
}
// pc2 #57781 (human #57731): [Spirit] SealExitReplay=1 - a SealExitFxCore core (LEFT 5129B) ends its ghost exit with the same big black
// fog its transform starts with. That fog is not one of the seal's own appear effects on a player bone (#4297/#57334: those look like
// sparks on the feet): the landing object of the seal orb places effect 62557 in WORLD space (2A06B4 -> 29EF38 -> EffectCreate 4CE90C with
// r9 = a 4x4 world matrix and no P block), plus the seal's appear effects once the yokai spawns. So every EffectCreate of the form's start
// (press .. seal bind + SealExitReplayTailMs, at most SealExitReplayMaxMs) is recorded with its exact arguments: world-matrix calls keep the
// matrix (moved by how far the player is from where they stood then), bone-attached calls keep their P block and get their owner remapped
// (player -> player, the seal -> the seal, anything else -> skipped). At the ghost exit they are replayed with the same spacing.
// SealExitReplayBone=0 (default, pc #57943): only the world-space fx (62557 big smoke, one-shot) are replayed - the bone-attached ones
// loop on the player and never end. SealExitReplaySkip = hex ids never recorded (default 3E8, the per-hit spark), SealExitReplayIds = if set, only these ids are recorded.
struct FxRec { double t; uint32_t id; uint8_t world; uint64_t d, owner, a7; float pl[4]; alignas(16) uint8_t blk[0x60]; uint64_t replayTarget = 0; };
constexpr int kFxRecMax = 24;
FxRec g_fxRec[kFxRecMax];
int g_fxRecN = 0;
SRWLOCK g_fxRecLock = SRWLOCK_INIT;
std::atomic<int> g_fxrOn{0};
std::atomic<double> g_fxrT0{0}, g_fxrUntil{0};
int g_fxrTailMs = 300, g_fxrMaxMs = 2500;
uint32_t g_fxrSkip[12] = {0x3E8}, g_fxrOnly[12] = {};
int g_fxrSkipN = 1, g_fxrOnlyN = 0;
int g_fxrBone = 0;
// human #58053: SealExitSmokeCenter=1 puts the big smoke (SealExitSmokeCenterIds, default 62557) on the player's x/z at the form start and
// at the exit; SealExitRevealMs = how long after the exit smoke the player shows up (like the start: smoke first, then the yokai).
int g_fxrCenter = 1;
std::atomic<int> g_revealMs{200};  // human #58117: atomics, the Soul core tuning menu page writes them live (UI thread)
// human #58081 debug: SealExitSmokeFwd = units in front of the player (along the smoke matrix z row) for the centred smoke, start + exit;
// SealExitSmokeRepeatMs > 0 = the exit smoke is spawned once more that long after the first (looks ~2x longer).
// human #58117: SealExitSmokeSide = units to the side (perpendicular to that z row, (fz,-fx)); all three live from the Soul core tuning page.
std::atomic<float> g_fxrFwd{0.f}, g_fxrSide{0.f}; std::atomic<int> g_fxrRepeatMs{0};
void FxFwd(float* m, float px, float pz) {
    const float fx = m[8], fz = m[10], l = sqrtf(fx * fx + fz * fz), fw = g_fxrFwd.load(), sd = g_fxrSide.load();
    m[12] = px; m[14] = pz;
    if ((fw != 0.f || sd != 0.f) && l > 1e-3f && std::isfinite(l)) { m[12] += (fx * fw + fz * sd) / l; m[14] += (fz * fw - fx * sd) / l; }
}
uint32_t g_fxrCtr[12] = {};
int g_fxrCtrN = 0;
bool FxCenterId(uint32_t id) { for (int i = 0; i < g_fxrCtrN; ++i) if (g_fxrCtr[i] == id) return g_fxrCenter > 0; return false; }
FxRec g_coverTpl = {};  // human #58146: the last game-made big smoke (under g_fxRecLock)
bool g_coverTplOk = false;
// human #61152: one global template made the next core's exit smoke the size of the last big one (LEFT big yokai -> bottom core got the
// big smoke). Each core keeps its own: the game smoke seen since this form's press is bound to the core at SealEndOnHit bind; the exit
// fallback only uses the smoke of the same core (none recorded for it -> no template smoke, as on a fresh session).
double g_coverTplT = 0;  // under g_fxRecLock
struct CoreTpl { uint32_t sid; FxRec r; };
CoreTpl g_coreTpl[16]; int g_coreTplN = 0;  // under g_fxRecLock
std::atomic<uint32_t> g_formSid{0};
// human #61200: the START smoke (at the press, core not known yet) also used the one global template -> bottom core after LEFT got the big
// smoke. Keep one template per d-pad slot (1 LEFT, 2 DOWN), filled at bind from this form's own game smoke; empty -> the game's own smoke.
FxRec g_slotTpl[3]; bool g_slotTplOk[3] = {};  // under g_fxRecLock
void CoreTplBind(uint32_t sid, double press) {
    g_formSid.store(sid);
    AcquireSRWLockExclusive(&g_fxRecLock);
    if (g_coverTplOk && g_coverTplT >= press - 0.5) {
        int i = 0;
        while (i < g_coreTplN && g_coreTpl[i].sid != sid) ++i;
        if (i == g_coreTplN) i = g_coreTplN < 16 ? g_coreTplN++ : 15;
        g_coreTpl[i].sid = sid; g_coreTpl[i].r = g_coverTpl;
        const int sl = g_pressSlot.load();
        if (sl >= 1 && sl <= 2) { g_slotTpl[sl] = g_coverTpl; g_slotTplOk[sl] = true; }
    }
    ReleaseSRWLockExclusive(&g_fxRecLock);
}
std::atomic<int> g_frz[2] = {}; int g_frzMs = 600;
FxRec g_frzRec[2]; bool g_frzOk[2] = {}; double g_frzNext[2] = {};  // game thread
std::atomic<int> g_coverMade{0};  // our cover smoke is up for the press at g_coverT
// the template moved onto the player (height over the player kept, x/z = player + SealExitSmokeFwd/Side)
bool CoverAt(FxRec& r, const float* p, uint32_t sid = 0) {
    AcquireSRWLockShared(&g_fxRecLock);
    bool ok = false;
    if (!sid) { ok = g_coverTplOk; if (ok) r = g_coverTpl; }
    else if (sid >= 0xFFFFFFF0u) { const int sl = (int)(sid - 0xFFFFFFF0u); ok = sl >= 1 && sl <= 2 && g_slotTplOk[sl]; if (ok) r = g_slotTpl[sl]; }
    else for (int i = 0; i < g_coreTplN && !ok; ++i) if (g_coreTpl[i].sid == sid) { ok = true; r = g_coreTpl[i].r; }
    ReleaseSRWLockShared(&g_fxRecLock);
    if (!ok) return false;
    float* m = (float*)r.blk;
    m[13] = p[1] + (m[13] - r.pl[1]);
    FxFwd(m, p[0], p[2]);
    memcpy(r.pl, p, sizeof(r.pl));
    r.owner = 0; r.a7 = 0; r.d = 0;  // replayed world smoke: owner 0 (pc2 #58074)
    return true;
}
thread_local bool t_fxReplaying = false;
thread_local bool t_coldCover = false;  // native first-use smoke: observe, but never learn the player's scale as a core template
struct FxPlay { double at; FxRec r; };
FxPlay g_fxPlay[kFxRecMax];
int g_fxPlayN = 0;  // game thread only
int HexList(const wchar_t* key, const wchar_t* def, uint32_t* out, int cap) {
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"Spirit", key, def, b, 256, IniPath());
    int n = 0;
    for (wchar_t* q = b; *q && n < cap;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) out[n++] = (uint32_t)v;
        q = e;
    }
    return n;
}
std::atomic<int> g_cameraFollowVertical{1};
std::atomic<int> g_cameraOnYokai{1};
std::atomic<float> g_cameraSizeMax{3.f};
void SealExitReplayLoad() {
    g_cameraFollowVertical.store(IniInt(L"SoulCore", L"CameraFollowVertical", 1) != 0);
    g_cameraOnYokai.store(IniInt(L"SoulCore", L"CameraOnYokai", 1) != 0);
    g_cameraSizeMax.store((std::clamp)(IniInt(L"SoulCore", L"CameraSizeMaxPct", 300), 100, 600) / 100.f);
    g_fxrOn.store(IniInt(L"Spirit", L"SealExitReplay", 1));
    g_fxrTailMs = IniInt(L"Spirit", L"SealExitReplayTailMs", 300);
    g_fxrMaxMs = IniInt(L"Spirit", L"SealExitReplayMaxMs", 2500);
    g_fxrSkipN = HexList(L"SealExitReplaySkip", L"3E8", g_fxrSkip, 12);
    g_fxrOnlyN = HexList(L"SealExitReplayIds", L"", g_fxrOnly, 12);
    g_fxrBone = IniInt(L"Spirit", L"SealExitReplayBone", 0);
    g_fxrCenter = IniInt(L"Spirit", L"SealExitSmokeCenter", 1);
    g_fxrCtrN = HexList(L"SealExitSmokeCenterIds", L"62557", g_fxrCtr, 12);
    g_revealMs = IniInt(L"Spirit", L"SealExitRevealMs", 100);  // human #60522 200->100
    g_fxrFwd = (float)IniInt(L"Spirit", L"SealExitSmokeFwd", 100);  // human #58200: 100 = the cloud's visual centre on the player
    g_fxrSide = (float)IniInt(L"Spirit", L"SealExitSmokeSide", 0);  // human #58117
    g_fxrRepeatMs = IniInt(L"Spirit", L"SealExitSmokeRepeatMs", 0);
    g_coverOn = IniInt(L"Spirit", L"SealCoverSmoke", 1);  // human #58146
    g_sealShowMs = IniInt(L"Spirit", L"SealShowMs", 400);  // human #58205: after the player's fade-out
    g_plOutAtMs = IniInt(L"Spirit", L"SealPlayerOutAtMs", 150);
    g_plOutMs = IniInt(L"Spirit", L"SealPlayerOutMs", 250);
    g_showFadeMs = IniInt(L"Spirit", L"SealShowFadeMs", 250);
    g_ghostHideMs = IniInt(L"Spirit", L"SealExitYokaiHideMs", 0);
    g_exitSmokeAtMs = IniInt(L"Spirit", L"SealExitSmokeAtMs", 1450);  // human #58173
    g_exitLeadMs = IniInt(L"Spirit", L"SealExitLeadMs", 600);  // human #60302
    g_lastHitGraceMs = IniInt(L"Spirit", L"SealLastHitGraceMs", 50);  // human #60327, #60522 150->50
    const int lastHitMs = IniInt(L"Spirit", L"SealExitAtLastHitMs", 0);
    g_exitAtLastHitMs = lastHitMs == -9999 ? -9999 : (std::clamp)(lastHitMs, -500, 1000);
    { const int h = IniInt(L"Spirit", L"SealExitOnHelperMs", 0); g_exitOnHelperMs = h < 0 ? -1 : (std::min)(h, 5000); }
    g_exitEndPct = (std::clamp)(IniInt(L"Spirit", L"SealExitEndPct", 100), 0, 100);  // TASK #135613
    { const int st = IniInt(L"Spirit", L"SealExitSettleMs", 200); g_exitSettleMs = st < 0 ? -1 : (std::min)(st, 3000); }  // TASK #135803
    g_exitZero = IniInt(L"Spirit", L"SealExitZero", 1) > 0 ? 1 : 0;  // TASK #141441
    { const int a = IniInt(L"Spirit", L"SealExitAfterShotMs", 0); g_exitAfterShotMs = a < 0 ? -1 : (std::min)(a, 3000); }  // TASK #136113
    g_plFadeMs = IniInt(L"Spirit", L"SealPlayerFadeMs", 250);
    g_frzMs = IniInt(L"Spirit", L"SmokeFreezeMs", 600);
    if (g_frzMs < 100) g_frzMs = 100;
}
// human #58481: EffectCreate's own early-out: if ([g_fxTbl]+30 lookup(id))->flags & 0x800000 the game writes *out = 0 and spawns nothing.
// Resolved from the EffectCreate body (bytes checked; off if the update changed them). Muted entries are unmuted by the tick ~80 ms later.
struct FxMuteE { uint64_t e; double t; };
FxMuteE g_fxMute[16];
int g_fxMuteN = 0;
SRWLOCK g_fxMuteLock = SRWLOCK_INIT;
std::atomic<uint64_t> g_fxMuteAll{0};
std::atomic<LONG> g_fxMuteAllV{0};
std::atomic<double> g_fxMuteAllT{0};
bool FxMute(uint32_t id) {
    static int ok = -1;
    static uint64_t tblCell = 0, lookup = 0, allCell = 0;
    if (ok < 0) {
        ok = 0;
        const uint64_t f = Site("EffectCreate");
        // v2.02: +5D (44 39 2D disp32, 7B) / +94 (je +0x11). DLC2: +5C (39 3D disp32, 6B) / +91 (je +0x12).
        static const uint8_t w1[] = {0x8B, 0xD3, 0x48, 0x8B, 0x49, 0x30, 0xE8};
        static const uint8_t w2[] = {0x48, 0x85, 0xC0, 0x74};
        static const uint8_t w3[] = {0xF7, 0x40, 0x0C, 0x00, 0x00, 0x80, 0x00};
        for (uint32_t off2 : {0x94u, 0x91u}) {
            uint8_t b[0x40] = {};
            if (f && Copy(b, f + off2, sizeof(b)) && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D && !memcmp(b + 7, w1, sizeof(w1)) &&
                !memcmp(b + 18, w2, sizeof(w2)) && (b[22] == 0x11 || b[22] == 0x12) && !memcmp(b + 23, w3, sizeof(w3))) {
                int32_t r1 = 0, r2 = 0, r0 = 0;
                memcpy(&r1, b + 3, 4); memcpy(&r2, b + 14, 4);
                tblCell = f + off2 + 7 + r1; lookup = f + off2 + 18 + r2;
                uint8_t c[7] = {};
                if (Copy(c, f + 0x5D, 7) && c[0] == 0x44 && c[1] == 0x39 && c[2] == 0x2D) {
                    memcpy(&r0, c + 3, 4); allCell = f + 0x5D + 7 + r0; ok = 1;
                } else if (Copy(c, f + 0x5C, 6) && c[0] == 0x39 && c[1] == 0x3D) {
                    memcpy(&r0, c + 2, 4); allCell = f + 0x5C + 6 + r0; ok = 1;
                }
                break;
            }
        }
        Log("FormStyleFx: effect mute %s (table %llX lookup %llX)", ok ? "ready" : "bytes not found in this update - falls back to detach", tblCell - g_base, lookup - g_base);
        if (!ok) PSkip_Off("SoulCores", "FormStyleFx effect mute", "FormStyleFxHide");  // #163749
    }
    if (!ok) return false;
    uint64_t t = 0;
    if (!Rd(tblCell, t) || !t || !Rd(t + 0x30, t) || !t) return false;
    // d4608146 never muted: the retail game keeps this global at 1 (= skip the disabled check). Drop it to 0 for the same ~80 ms; the
    // tick puts the game's value back (only effects the data marks disabled are affected meanwhile).
    {
        const LONG prev = InterlockedExchange((volatile LONG*)allCell, 0);
        if (prev) { g_fxMuteAllV = prev; g_fxMuteAll = allCell; }
        g_fxMuteAllT = Now();
    }
    uint64_t e = 0;
    __try { e = ((uint64_t(*)(uint64_t, uint32_t))lookup)(t, id); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!e) return false;
    volatile LONG* fl = (volatile LONG*)(e + 0xC);
    if (InterlockedOr(fl, 0x800000) & 0x800000) return true;  // already off (game or another of ours)
    AcquireSRWLockExclusive(&g_fxMuteLock);
    if (g_fxMuteN < 16) g_fxMute[g_fxMuteN++] = {e, Now()};
    else InterlockedAnd(fl, ~0x800000);
    ReleaseSRWLockExclusive(&g_fxMuteLock);
    return true;
}
void FxMuteTick() {  // game thread: give the effects back once this spawn is past
    const double now = Now();
    if (const uint64_t a = g_fxMuteAll.load(); a && now - g_fxMuteAllT.load() > 0.08) {
        InterlockedExchange((volatile LONG*)a, g_fxMuteAllV.load()); g_fxMuteAll.store(0);
    }
    if (!g_fxMuteN) return;
    AcquireSRWLockExclusive(&g_fxMuteLock);
    int k = 0;
    for (int i = 0; i < g_fxMuteN; ++i)
        if (now - g_fxMute[i].t > 0.08) InterlockedAnd((volatile LONG*)(g_fxMute[i].e + 0xC), ~0x800000);
        else g_fxMute[k++] = g_fxMute[i];
    g_fxMuteN = k;
    ReleaseSRWLockExclusive(&g_fxMuteLock);
}
// EffectCreate 4CE90C(mgr, out, id, r9 = world matrix | shared default, P block, owner, p7); any thread
bool ExitSmokeId(uint32_t id);
// TASK #137013 (human #137006): Fast summon has no smoke. While a Fast summon press is live (FastPress, 10 s), every smoke effect
// (the exit/cover smoke ids ExitSmokeId + SealExitFxId, no per-core list) on the player or on that press's yokai is not spawned (the
// game's own "effect disabled" flag, FxMute) or moved below the floor. Other effects (attacks) stay. [Spirit] FastSummonSmoke=1 keeps it.
// TASK #141218: effects attached to the player (the arm effect of the summon gesture) always stay; only seal / yokai / unowned smoke goes.
bool FxMute(uint32_t id);
bool FastChr(uint64_t a) {
    const int n = g_fastN.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kFastMax; ++i) if (a && g_fastChr[i].load(std::memory_order_relaxed) == a) return true;
    return false;
}
bool FastSmokeHide(uint32_t id, uint64_t owner, uint64_t d, const uint64_t* sp) {
    if (g_fastSmoke.load(std::memory_order_relaxed) || !FastPress()) return false;
    bool smoke = ExitSmokeId(id);
    for (int i = 0; i < g_sxfN && !smoke; ++i) smoke = g_sxfIds[i] == id;
    const uint64_t pl = FkPlayer();
    const int ms = (int)((Now() - g_pickT.load()) * 1000.0);
    // live 11-26 (3B1AB): the big summon smoke 62557 is made on the seal's own object (not the player, not the yokai) +110 ms after the
    // press, so any smoke id in the first 2 s of the press counts as this summon's; later only the player's / the yokai's own.
    const bool ours = !owner || owner == pl || FastChr(owner) || (ms >= 0 && ms < 2000);
    // TASK #141218 (human #141215 'u removed the smoke but also removed the piece effect that's on players arm I liked'): an effect the
    // game attaches to the PLAYER is the player's own summon effect (live 05:3x: 62548 owner player at +55/+413 ms = the arm effect, the
    // only player-owned id this filter muted), never the summon smoke (62557 sits on the seal object). Owner rule, no id list: keep it.
    const bool onPlayer = owner && owner == pl;
    if (!smoke || !ours || onPlayer) {
        if (onPlayer && smoke) Log("FastSummon fx %X owner player +%d ms: kept (player's own effect, TASK #141218)", id, ms);
        else if (g_fastFxLog.fetch_add(1) < 40) Log("FastSummon fx %X owner %llX (%s) +%d ms: kept", id, (unsigned long long)owner,
            owner == pl ? "player" : FastChr(owner) ? "yokai" : owner ? "other" : "none", ms);
        return false;
    }
    const bool world = d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
    const bool muted = FxMute(id);
    if (!muted && world) ((float*)d)[13] -= 100000.f;
    Log("FastSummon smoke %X owner %s +%d ms: %s", id, owner == pl ? "player" : FastChr(owner) ? "yokai" : owner ? "other" : "none", ms, muted ? "not spawned" : world ? "moved away" : "kept (no handle)");
    return muted || world;
}
void HkFxRec(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    (void)a; (void)b;
    if (t_coldCover && (uint32_t)c == 0x62557) {
        const uint64_t p = StackArg(sp, 5);
        const bool world = !p && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
        float m[16] = {};
        const bool read = world && Copy(m, d, sizeof(m));
        if (read) {
            Log("FormCore first-press native-fx id=%X shape=world scale=%.4f,%.4f,%.4f pos=%.1f,%.1f,%.1f owner=%llX",
                (uint32_t)c, sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]),
                sqrtf(m[4]*m[4]+m[5]*m[5]+m[6]*m[6]), sqrtf(m[8]*m[8]+m[9]*m[9]+m[10]*m[10]),
                m[12], m[13], m[14], (unsigned long long)StackArg(sp, 6));
        } else {
            int32_t bone = -1;
            const bool boneRead = p && Copy(&bone, p, sizeof(bone));
            Log("FormCore first-press native-fx id=%X shape=%s bone=%d boneRead=%d scale=unavailable native-descriptor-scale=1 owner=%llX",
                (uint32_t)c, p ? "bone" : "unknown", bone, boneRead ? 1 : 0, (unsigned long long)StackArg(sp, 6));
        }
    }
    if (!t_fxReplaying && FastSmokeHide((uint32_t)c, StackArg(sp, 6), d, sp)) return;  // TASK #137013
    if (t_fxReplaying || g_fxrOn.load(std::memory_order_relaxed) <= 0) return;
    if (g_fbStyleFx.load(std::memory_order_relaxed) && g_fbActive.load(std::memory_order_relaxed) &&
        Now() - g_fbStyleT.load(std::memory_order_relaxed) < g_fbStyleFxMs.load(std::memory_order_relaxed) / 1000.0) {  // human #58422
        const uint64_t pl = FkPlayer();
        if (pl && (StackArg(sp, 6) == pl || (uint32_t)c == 0x3E8)) {  // 3E8 = the style-switch flash, spawned on a weapon/sub-object too (#58494 log)
            const bool world = d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
            // human #58481: moving / detaching (78fe5da3) still showed the flash -> use the game's own "effect disabled" early-out
            // (EffectCreate: table entry flag 0x800000 -> *out = 0, nothing spawned). The flag is set just for this call, cleared ~80 ms later.
            const bool muted = FxMute((uint32_t)c);
            if (!muted) {
                if (world) ((float*)d)[13] -= 100000.f;
                else if (StackArg(sp, 5)) ((uint64_t*)sp)[5] = 0;
            }
            Log("FormStyleFx: effect %X on the player during the form %s", (uint32_t)c, muted ? "not spawned (muted)" : world ? "moved away" : "detached to the origin");
            return;
        }
        Log("FormStyleFx: effect %X in the switch window, owner %llX (not the player) - kept", (uint32_t)c, StackArg(sp, 6));
    }
    if (FxCenterId((uint32_t)c) && !StackArg(sp, 5) && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000) {
        // human #58146: every game-made big smoke is the template of our cover smoke (its matrix and height over the player)
        const uint64_t pl = FkPlayer();
        FxRec t = {};
        if (pl && Copy(t.blk, d, 0x40) && Copy(t.pl, pl + 0x110, 16)) {
            t.world = 1; t.id = (uint32_t)c;
            AcquireSRWLockExclusive(&g_fxRecLock); g_coverTpl = t; g_coverTplOk = true; g_coverTplT = Now(); ReleaseSRWLockExclusive(&g_fxRecLock);
        }
        const double ct = g_coverT.load(std::memory_order_relaxed);
        if (ct > 0 && Now() - ct < 2.0 && g_coverMade.load()) {  // ours is already up for this press: the game's own goes far below the floor
            ((float*)d)[13] -= 100000.f;
            Log("SealCover: game smoke %X moved away (ours is up, %.3f s after the press)", (uint32_t)c, Now() - ct);
            return;
        }
    }
    const double t0 = g_fxrT0.load(std::memory_order_relaxed);
    if (t0 <= 0) return;
    const double now = Now();
    const double until = g_fxrUntil.load(std::memory_order_relaxed);
    if (now - t0 > g_fxrMaxMs / 1000.0 || (until > 0 && now > until)) return;
    const uint32_t id = (uint32_t)c;
    if (FxCenterId(id) && !StackArg(sp, 5) && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000 && g_fh4.owner) {
        float pc[4] = {};  // human #58053: the form-start smoke on the player's centre (x/z), height kept
        if (Copy(pc, g_fh4.owner + 0x110, 16) && std::isfinite(pc[0]) && std::isfinite(pc[2])) { FxFwd((float*)d, pc[0], pc[2]); const float* q = (const float*)d; Log("SmokeCenter start fx %X at %.0f %.0f %.0f rows x %.2f %.2f %.2f z %.2f %.2f %.2f", id, q[12], q[13], q[14], q[0], q[1], q[2], q[8], q[9], q[10]); }
    }
    for (int i = 0; i < g_fxrSkipN; ++i) if (g_fxrSkip[i] == id) return;
    if (g_fxrOnlyN) {
        bool ok = false;
        for (int i = 0; i < g_fxrOnlyN && !ok; ++i) ok = g_fxrOnly[i] == id;
        if (!ok) return;
    }
    FxRec r = {};
    r.t = now; r.id = id; r.d = d;
    const uint64_t P = StackArg(sp, 5);
    r.owner = StackArg(sp, 6);
    r.a7 = StackArg(sp, 7);
    const uint64_t spv = (uint64_t)sp;
    const bool dStack = d > spv - 0x10000 && d < spv + 0x10000;
    if (!P && dStack) { r.world = 1; if (!Copy(r.blk, d, 0x40)) return; }
    else if (P && !dStack) { r.world = 0; if (!Copy(r.blk, P, 0x60)) return; }
    else return;  // a shape we have not seen: do not replay it
    const uint64_t pl = g_fh4.owner ? g_fh4.owner : FkPlayer();
    if (!pl || !Copy(r.pl, pl + 0x110, 16)) return;
    if (!r.world || !ExitSmokeId(r.id)) return;
    int n;
    AcquireSRWLockExclusive(&g_fxRecLock);
    for (int i = 0; i < g_fxRecN; ++i) if (g_fxRec[i].id == r.id) {
        ReleaseSRWLockExclusive(&g_fxRecLock); return;
    }
    n = g_fxRecN;
    if (g_fxRecN < kFxRecMax) g_fxRec[g_fxRecN++] = r;
    ReleaseSRWLockExclusive(&g_fxRecLock);
    if (n < kFxRecMax) {
        const float* m = (const float*)r.blk;
        if (r.world) Log("SealExitReplay rec #%d fx %X world +%.3f s pos %.0f %.0f %.0f (player %.0f %.0f %.0f) owner %llX", n, id, now - t0, m[12], m[13], m[14],
            r.pl[0], r.pl[1], r.pl[2], (unsigned long long)r.owner);
        else Log("SealExitReplay rec #%d fx %X bone %d +%.3f s owner %llX%s", n, id, *(const int32_t*)r.blk, now - t0, (unsigned long long)r.owner,
            r.owner == pl ? " (player)" : "");
    }
}
// game thread: a new form session starts (FormHide=4 owner set) / the seal got bound
bool ExitSmokeId(uint32_t id) {
    if (id == 0x62557 || id == 0x62DF5) return true;
    for (int i = 0; i < g_fxrCtrN; ++i) if (g_fxrCtr[i] == id) return true;
    return false;
}
std::set<uint32_t> g_exitReplayIds;
void SealExitReplayPressReset() {
    AcquireSRWLockExclusive(&g_fxRecLock);
    g_fxRecN = 0;
    ReleaseSRWLockExclusive(&g_fxRecLock);
    g_exitReplayIds.clear();
    g_fxrT0.store(0); g_fxrUntil.store(0);
    // Drop only old EXIT entries; an already queued start-cover must survive Begin.
    int kept = 0;
    for (int i = 0; i < g_fxPlayN; ++i) if (!g_fxPlay[i].r.replayTarget) g_fxPlay[kept++] = g_fxPlay[i];
    g_fxPlayN = kept; g_frzOk[1] = false;
}
void SealExitReplayBegin(double t) {
    SealExitReplayPressReset();
    g_fxrUntil.store(0);
    g_fxrT0.store(t);
}
void SealExitReplayBound(double t) { g_fxrUntil.store(t + g_fxrTailMs / 1000.0); }
// SealExitReplayQueue helpers (split #164678)
static __forceinline void SerSnap(FxRec (&rec)[kFxRecMax], int& n) {
    AcquireSRWLockShared(&g_fxRecLock);
    n = g_fxRecN;
    memcpy(rec, g_fxRec, sizeof(FxRec) * n);
    ReleaseSRWLockShared(&g_fxRecLock);
}
static __forceinline void SerCover(FxRec (&rec)[kFxRecMax], int& n, float (&pn)[4]) {
    FxRec r = {};
    const uint32_t fsid = g_formSid.load();
    if (CoverAt(r, pn, fsid ? fsid : 0xFFFFFFFF)) {
        r.t = n ? rec[0].t : 0;
        for (int i = 0; i < n; ++i) r.t = rec[i].t < r.t ? rec[i].t : r.t;
        rec[n++] = r;
        Log("SealCover: exit smoke %X from core %X's own template (none recorded this form)", r.id, fsid);
    } else Log("SealCover: no smoke of core %X recorded yet - no template exit smoke (another core's size would be wrong)", fsid);
}
// game thread, at the ghost exit of a smoke core: schedule the recorded start effects from now on
int SealExitReplayQueue(uint64_t seal, uint64_t player, bool append = false) {
    (void)seal;
    g_fxrT0.store(0);
    if (g_fxrOn.load() <= 0) return 0;
    static FxRec rec[kFxRecMax];
    int n;
    SerSnap(rec, n);
    float pn[4] = {};
    if (!player || !Copy(pn, player + 0x110, 16)) return 0;
    bool haveSmoke = false;  // human #58146: no big smoke recorded this form (game skipped it / ours is not recorded) -> the template one
    for (int i = 0; i < n && !haveSmoke; ++i) haveSmoke = rec[i].world && FxCenterId(rec[i].id);
    if (!haveSmoke && n < kFxRecMax && g_fxrCtrN > 0) {
        SerCover(rec, n, pn);
    }
    if (!n) return 0;
    const double now = Now();
    if (!append && g_exitReplayIds.empty()) g_fxPlayN = 0;
    const int begin = g_fxPlayN;
    for (int i = 0; i < n && g_fxPlayN < kFxRecMax; ++i) {
        FxRec r = rec[i];
        if (!r.world || !ExitSmokeId(r.id) || g_exitReplayIds.count(r.id)) continue;
        if (r.world) {
            float* m = (float*)r.blk;
            const float dx = m[12] - r.pl[0], dy = m[13] - r.pl[1], dz = m[14] - r.pl[2];
            if (dx * dx + dy * dy + dz * dz > 800.f * 800.f) { Log("SealExitReplay: fx %X too far from the player at its start - skipped", r.id); continue; }
            m[12] = pn[0] + dx; m[13] = pn[1] + dy; m[14] = pn[2] + dz;
            if (FxCenterId(r.id)) FxFwd(m, pn[0], pn[2]);  // human #58053/#58081
            r.owner = 0; r.d = 0; r.a7 = 0; // one-shot world smoke has no bone owner
        }
        r.replayTarget = player;
        memcpy(r.pl,pn,sizeof(pn));  // queued world origin; playback follows any further travel
        if (r.a7 > 0x10000) r.a7 = 0;
        g_exitReplayIds.insert(r.id);
        g_fxPlay[g_fxPlayN].at = rec[i].t;
        g_fxPlay[g_fxPlayN].r = r;
        ++g_fxPlayN;
    }
    double t0 = 1e300;  // the first replayed fx (the smoke) plays right now, the rest keep their spacing
    for (int i = begin; i < g_fxPlayN; ++i) t0 = g_fxPlay[i].at < t0 ? g_fxPlay[i].at : t0;
    for (int i = begin; i < g_fxPlayN; ++i) g_fxPlay[i].at = now + (g_fxPlay[i].at - t0);
    for (int i = begin; i < g_fxPlayN; ++i) if (g_fxPlay[i].r.world && FxCenterId(g_fxPlay[i].r.id)) { g_frzRec[1] = g_fxPlay[i].r; memcpy(g_frzRec[1].pl, pn, sizeof(pn)); g_frzOk[1] = true; break; }
    return g_fxPlayN - begin;
}
// human #58146: freeze switches (Soul core tuning): 0 = start smoke, 1 = end smoke. ON = that smoke is spawned again every SmokeFreezeMs
// at the spot it last appeared, so it stays up until switched off.
void SmokeFreezeTick() {
    if (!ScOn() && !g_fh4.owner) return;  // human #61869
    const double now = Now();
    for (int i = 0; i < 2; ++i) {
        if (!g_frz[i].load(std::memory_order_relaxed) || !g_frzOk[i] || now < g_frzNext[i] || g_fxPlayN >= kFxRecMax) continue;
        FxRec r = g_frzRec[i];  // on the player where they stand now, with the live forward/sideways sliders
        float p[4] = {};
        if (const uint64_t pl = FkPlayer(); pl && Copy(p, pl + 0x110, 16) && std::isfinite(p[0]) && std::isfinite(p[2])) {
            float* m = (float*)r.blk;
            m[13] = p[1] + (m[13] - r.pl[1]);
            FxFwd(m, p[0], p[2]);
        }
        g_fxPlay[g_fxPlayN].at = now; g_fxPlay[g_fxPlayN++].r = r;
        g_frzNext[i] = now + g_frzMs / 1000.0;
    }
}
// #81598, pc2 RE a678c375: general native play-effect-on-actor API, called only on the game thread.
bool CoverNativeSmoke(uint64_t player) {
    if (!player) return false;
    static const uint8_t getHead[] = {0x48,0x83,0xEC,0x28,0x48,0x85,0xC9,0x74,0x2D,0xE8,0xCE,0x0E,0x00,0x00,0x48,0x85,0xC0,0x74,0x05,0x48,0x83,0xC4,0x28,0xC3,0xE8,0xC3,0x8B,0x74,0x00,0x48,0x85,0xC0};
    // Mask the two E8 rel32 call displacements ([10..13] and [25..28]).
    static const uint8_t getMask[] = {1,1,1,1,1,1,1,1,1,1, 0,0,0,0, 1,1,1,1,1,1,1,1,1,1,1, 0,0,0,0, 1,1,1};
    static const uint8_t playHead[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7C,0x24,0x18,0x41,0x56,0x48,0x81,0xEC,0xF0,0x00,0x00,0x00,0x48,0x83,0x79,0x10,0x00,0x41,0x8B,0xF9};
    if (!FormHideCodeMatchesMasked(0x2C7E90, getHead, getMask, sizeof(getHead)) ||
        !FormHideCodeMatches(0x2A10B4, playHead, sizeof(playHead))) {
        Log("FormCore first-press native-smoke guard failed; keeping game smoke");
        static bool noted = false;  // #163749: per press - one note per process
        if (!noted) { noted = true; PSkip_Off("SoulCores", "FormCore first-press native smoke (2C7E90/2A10B4 guard)", nullptr); }
        return false;
    }
    const bool wasReplay = t_fxReplaying, wasCold = t_coldCover;
    uint64_t comp = 0;
    int handle = -1;
    bool called = false, fault = false;
    t_fxReplaying = true; t_coldCover = true;
    __try {
        comp = ((uint64_t(*)(uint64_t))(GameAt(Grva(0x2C7E90))))(player);
        if (comp) {
            ((void(*)(uint64_t,int*,uint32_t,int,uint8_t))(GameAt(Grva(0x2A10B4))))(comp, &handle, 0x62557, 0, 0);
            called = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = true; }
    t_fxReplaying = wasReplay; t_coldCover = wasCold;
    Log("FormCore first-press native-smoke called=%d fault=%d component=%llX handle=%d t=%.3f",
        called ? 1 : 0, fault ? 1 : 0, (unsigned long long)comp, handle, Now());
    return called && !fault && handle != -1 && handle != 0;  // #81879: zero is failure too; keep the game's fallback smoke
}
// Start smoke uses the learned slot template, or the native actor effect API on a cold slot.
// The yokai is held invisible until SealShowMs after the press.
void CoverStartSmoke(uint64_t player, double now) {
    g_coverMade.store(0);
    g_coverT.store(now);
    if (g_coverOn.load() <= 0) return;
    g_sealShowAt.store(g_sealShowMs.load() > 0 ? now + g_sealShowMs.load() / 1000.0 : 0);
    if (player && g_plOutMs.load() > 0) { g_plOutChr.store(player); g_plOutT0.store(now + g_plOutAtMs.load() / 1000.0); }  // human #58205
    float p[4] = {};
    FxRec r = {};
    const int sl = g_pressSlot.load();
    const bool coverReady = player && Copy(p, player + 0x110, 16) &&
        CoverAt(r, p, 0xFFFFFFF0u + (uint32_t)(sl >= 1 && sl <= 2 ? sl : 0));
    // #81537: distinguish the per-core pick from the independently cold smoke cache.
    // This describes the first observed cover request per direction in this process,
    // not a claimed save-load boundary (the game can load another save without exiting).
    static unsigned observedSlots = 0;
    const unsigned bit = 1u << (sl >= 1 && sl <= 2 ? sl : 0);
    if (!(observedSlots & bit)) {
        observedSlots |= bit;
        Log("FormCore first-press scope=process dir=%c core=%X transform=%d smokeReady=%d source=%s t=%.3f",
            sl == 1 ? 'L' : sl == 2 ? 'D' : '?', g_pickCore.load(),
            ScOn() ? 1 : 0, coverReady ? 1 : 0, coverReady ? "slot-template" : "native-smoke", now);
    }
    if (!coverReady) {
        if (CoverNativeSmoke(player)) {
            g_coverMade.store(1);  // suppress later seal smoke only after a nonzero, non-sentinel native handle
            Log("SealCover: press t=%.3f native start smoke 62557 for cold d-pad slot %d", now, sl);
            return;
        }
        Log("SealCover: press t=%.3f, no smoke template for d-pad slot %d yet - the game's own smoke this time", now, sl); return; }
    if (g_fxPlayN >= kFxRecMax) g_fxPlayN = 0;
    g_fxPlay[g_fxPlayN].at = now;
    g_fxPlay[g_fxPlayN++].r = r;
    g_coverMade.store(1);
    g_frzRec[0] = r; g_frzOk[0] = true;
    const float* m = (const float*)r.blk;
    Log("SealCover: press t=%.3f start smoke %X at %.0f %.0f %.0f, player fades out at %d ms over %d, hidden at %d ms, yokai shown at %d ms over %d",
        now, r.id, m[12], m[13], m[14], g_plOutAtMs.load(), g_plOutMs.load(), g_fhDelayMs.load(), g_sealShowMs.load(), g_showFadeMs.load());
}
void RelocateExitReplay(FxRec& r) {
    if (!r.replayTarget) return;
    if (!r.world) { r.owner=FkPlayer(); return; }
    float now[4]={};
    if(!Copy(now,r.replayTarget+0x110,16))return;
    float* m=(float*)r.blk;
    for(int i=0;i<3;++i) m[12+i]+=now[i]-r.pl[i];
    memcpy(r.pl,now,sizeof(now));
    Log("SealExitReplay placement: fx=%X target=%llX world=%.1f/%.1f/%.1f",r.id,
        (unsigned long long)r.replayTarget,m[12],m[13],m[14]);
}
void SealExitReplayTick() {  // game thread
    if (!g_fxPlayN) return;
    static int bytesOk = -1;
    if (bytesOk < 0) {
        // from +5: the first 5 bytes are our own EffectCreate hook's jump (the call below goes through it, HkFxRec skips it via t_fxReplaying)
        static const uint8_t w[] = {0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x88, 0xFC, 0xFF, 0xFF};
        uint8_t b[sizeof(w)] = {};
        bytesOk = Copy(b, GameAt(Grva(kEffectCreateFn)) + 5, sizeof(b)) && !memcmp(b, w, sizeof(w));
        if (!bytesOk) { Log("SealExitReplay: 4CE90C bytes not found in this update - off"); PSkip_Off("SoulCores", "SealExitReplay", "SealExitReplay"); }  // #163749
    }
    uint64_t mgr = 0;
    if (!bytesOk || !Rd(GameAt(Grva(kFxMgrGlobal)), mgr) || !mgr) { g_fxPlayN = 0; return; }
    const double now = Now();
    int k = 0;
    for (int i = 0; i < g_fxPlayN; ++i) {
        FxPlay& p = g_fxPlay[i];
        if (now < p.at) { g_fxPlay[k++] = p; continue; }
        RelocateExitReplay(p.r);
        alignas(16) uint8_t blk[0x60];
        memcpy(blk, p.r.blk, sizeof(blk));
        alignas(16) uint8_t out[0x20] = {};
        t_fxReplaying = true;
        __try {
            ((void* (*)(uint64_t, void*, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t))(GameAt(Grva(kEffectCreateFn))))(
                mgr, out, p.r.id, p.r.world ? (uint64_t)blk : p.r.d, p.r.world ? 0 : (uint64_t)blk, p.r.owner, p.r.a7);
            Log("SealExitReplay: fx %X %s replayed owner %llX t=%.3f", p.r.id, p.r.world ? "world" : "bone", (unsigned long long)p.r.owner, now);
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SealExitReplay: fx %X faulted", p.r.id); }
        t_fxReplaying = false;
    }
    g_fxPlayN = k;
}
// human #60302: SealEndOnHit=0 forms end on the seal's own despawn and skipped the whole exit smoke (pc log: 18/18 forms, 0 exit smoke).
// report #22: the learned per-core timings [SealDur] / [SealLastHit] (#60302/#60327) are gone (human #61089: no stored timings); natural mode
// #81898: default exit is THIS form's last live burst OPEN + SealExitAtLastHitMs, with the yokai finishing invisibly.
// -9999 restores the close+grace rule. Unknown counts keep the idle/despawn fallback; no predicted hit timetable.
void PressGhostBegin(const std::vector<uint64_t>& actors, bool smoke) {
    std::set<uint64_t> unique(actors.begin(), actors.end());
    for (uint64_t actor : unique) {
        PressGhost g; g.actor=actor; g.at=Now(); g.hideAt=g_ghostHideAt.load();
        if (!actor || actor==FkPlayer()) continue;
        // TASK #136075 (crash 11-25 4:54 pm, 0xC0000005 Nioh3.exe+12B678 right after 'native despawn transition' of E0E94 whose seal was
        // already gone): never read or write a despawned actor. Its memory is freed/reused, so GhostHideSeal's +0x20 -> +0x248 write
        // landed in another game object. Only an actor still in the actor table (1) gets a ghost; gone (0) or unreadable (-1) is skipped.
        if (const int pr = FormHideSealPresent(ActorTableGlobal(), actor); pr != 1) {
            Log("PressGhost: actor=%llX skipped (%s) - no hide/fade/speed on it", (unsigned long long)actor, pr == 0 ? "despawned" : "actor table unreadable");
            continue;
        }
        if (!Rd(actor,g.key) || !Rd(actor+0x20,g.root) || !g.root) continue;
        float fade=1; if (Rd(g.root+0x248,fade) && std::isfinite(fade) && fade>=0) g.fade=fade;
        g.fadeMs=smoke?g_ghostFadeMs:0; g.tail=2.f;
        g.base=g_sealMul.load()>0?CoreSpeedFor(FormCoreOf(actor),g_sealMul.load()):1.f;  /* TASK #142639 */ g.ramp=g_tailRampMs.load();  // human #141378
        if (g_ghostKeepSpeed.load()) g.tail=g.base;
        PressGhostForget(actor);
        AcquireSRWLockExclusive(&g_pressGhostLock); g_pressGhosts.push_back(g); ReleaseSRWLockExclusive(&g_pressGhostLock);
        GhostHideSealLive(actor);  // present == 1 checked above
        Log("PressGhost: actor=%llX desc=%X tail=x%.2f hide/fade=%d/%d", (unsigned long long)actor,g.key>>4,g.tail,g_ghostHideMs.load(),g.fadeMs);
    }
}
void PressGhostTick() {
    std::vector<PressGhost> snapshot;
    AcquireSRWLockShared(&g_pressGhostLock); snapshot=g_pressGhosts; ReleaseSRWLockShared(&g_pressGhostLock);
    for (const auto& g : snapshot) {
        PressGhost valid;
        const int pr = FormHideSealPresent(ActorTableGlobal(), g.actor);
        if (!PressGhostGet(g.actor,valid) || pr==0) PressGhostForget(g.actor);
        else if (pr==1) GhostHideSealLive(g.actor);  // -1 (table mid-change): no write this tick (TASK #138995)
    }
}
bool SealTimingIdentityMatches(uint64_t seal, uint32_t sid) {
    uint32_t key = 0;
    return sid && Rd(seal, key) && (key >> 4) == sid;
}
struct SealTailHitWatch {
    uint64_t seal = 0, player = 0;
    uint32_t sid = 0, boundId = 0;
    double sess = 0, started = 0, sourceSince = 0;
    int bursts = 0, atExit = 0;
    bool open = false, atkOnly = true;
    bool census = true;  // regression #145325: the form's census was complete and every tail tick read the pool
    std::vector<uint64_t> kids;
    std::map<uint64_t, uint64_t> appearance;
    std::set<uint64_t> previous;
    double lastNew = -100;
    std::set<uint64_t> clusterOwners;
    // Human #145719 (TASK #145723): a CERTAIN data count whose chain is cut (Yasha 5B402: C53 3 timed bursts, finish link to C54 outside
    // the file). The tail counts only while the seal plays an action of that mapped chain (or idle); once it plays an action the map does
    // not name (C54, the projectile throw that held the form 3.8 s), later bursts are that follow-up attack, not this form's count.
    bool chainCap = false, leftChain = false;
    SdhResult map;
};
std::vector<SealTailHitWatch> g_tailHitWatches;
// TASK #142938: Rd as a plain callback for HitOwnerChar (shared/hit_owner.h).
static bool HoRd(uint64_t a, uint64_t* o) { return Rd(a, *o); }
static int g_chainHitLines = 0;

// Hit-collider pool: game global 45C6F38 -> object slots at +0x20. Fills `objects` (resized to kColliderPoolN) only when the pool
// pointer reads non-zero; false = no pool or the copy faulted. (Was written out at 4 call sites.)
constexpr int kColliderPoolN = 0xFA0;
bool ReadColliderPool(std::vector<uint64_t>& objects) {
    uint64_t pb = 0;
    if (!(Rd(GameAt(Grva(0x45C6F38)), pb) && pb)) return false;
    objects.resize(kColliderPoolN);
    return Copy(objects.data(), pb + 0x20, kColliderPoolN * 8);
}
// body collider (no attack data, no attack id) = not a hit
bool IsBodyCollider(uint64_t o) {
    uint64_t ad = 0; uint32_t aid = 0;
    return Rd(o + 0xB0, ad) && !ad && Rd(o + 0x1E8, aid) && aid == 0xFFFFFFFFu;
}
// M12l (#160923): SealTailHitTick blocks, moved verbatim. The watch ended: log it and learn the count up to the despawn.
static void SealTailFinish(SealTailHitWatch& w, int present) {
    Log("SealTailHits core %X finished: %d bursts (exit at %d), %s", w.sid, w.bursts, w.atExit,
        present == 0 ? "despawn" : "identity/30s guard");
    // TASK #139948 (98AB/55141: data 2 windows, 7 more hits after the exit): the seal's own despawn closes the attack, so every
    // burst it dealt up to then is the core's count; raise the learned count so the next use ends at the real last hit's spawn.
    if (present == 0 && w.sid) { SealFullMaxNote(w.sid, w.bursts, "tail up to the despawn"); SealFullLowNote(w.sid, w.bursts, "tail up to the despawn"); }  // TASK #142146 max, #142184 low
    // TASK #145111: a core with no count yet also learns here when its last hitbox was still open at the idle edge (9B2ED Koroka:
    // 3 bursts, all open at idle, 0 learned on use 2): the seal's own despawn is the completion evidence the idle edge lacked
    // regression #145325: the no-count learn needs the same evidence as the idle edge (complete census, readable pool every tick)
    if (present == 0 && w.sid && (w.bursts > w.atExit || (w.census && (w.bursts > 0 && !SealHitsFor(w.sid)))) && w.bursts <= 32) {
        const int had = SealHitsFor(w.sid), full = SealFullMinFor(w.sid), to = SdhTailRaise(had, w.bursts, full);  // TASK #142009
        if (to) {
            CoreIniSet(SecHits(), w.sid, to);
            Log("SealTailHits learn core %X: %d hit bursts up to the seal's despawn (was %d, exit at %d, complete-form minimum %d) -> %d [%ls]",
                w.sid, w.bursts, had, w.atExit, full, to, SecHits());
        } else if (w.bursts > had)
            Log("SealTailHits core %X: %d bursts up to the despawn not learned: complete forms of this core land %d (was %d)", w.sid, w.bursts, full, had);
    }
}
static void SealTailAdoptKids(SealTailHitWatch& w) {
    // Only add fresh helper candidates while this original form still owns the player.
    // A later form cannot donate its helpers to an older invisible seal.
    if (g_fh4.owner == w.player && g_fh4.seal == w.seal) {
        if (g_hitSourceSnapshot == w.sourceSince) for (const auto& entry : g_pressHitSources)
            if (entry.at >= w.sourceSince && std::find(w.kids.begin(), w.kids.end(), entry.actor) == w.kids.end())
                w.kids.push_back(entry.actor);
        for (int k = 0; k < 8; ++k)
            if (g_sehKid[k] && g_sehKidT[k] >= w.sourceSince &&
                std::find(w.kids.begin(), w.kids.end(), g_sehKid[k]) == w.kids.end()) w.kids.push_back(g_sehKid[k]);
    }
}
// one pool pass: colliders this form owns (n live, fresh new since last tick)
static void SealTailCensus(SealTailHitWatch& w, std::vector<uint64_t>& objects, std::map<uint64_t, uint64_t>& remaining,
                           std::set<uint64_t>& current, int& n, int& fresh, std::set<uint64_t>& freshOwners) {
    for (uint64_t o : objects) {
        const auto excluded = w.appearance.find(o);
        if (excluded != w.appearance.end()) { remaining.emplace(*excluded); continue; }
        uint64_t owner = 0;
        if (!o || !Rd(o + 8, owner) || !owner || owner == w.player) continue;
        // TASK #142938: a projectile / effect collider counts for the character that fired it (the game's 325F40 chain).
        owner = HitOwnerMine(owner, HoRd, [&](uint64_t a) {
            return a == w.seal || std::find(w.kids.begin(), w.kids.end(), a) != w.kids.end(); }, nullptr);
        if (!owner) continue;
        if (w.atkOnly) {
            if (IsBodyCollider(o)) continue;
        }
        ++n; current.insert(o);
        if (!w.previous.count(o)) { ++fresh; freshOwners.insert(owner); }
    }
    w.appearance.swap(remaining);
}
static void SealTailChainCheck(SealTailHitWatch& w, int present, double now) {
    if (w.chainCap && !w.leftChain && present > 0) {  // TASK #145723
        SieSample ts; SieRead(w.seal, ts);
        if (SdhNeedsRemap(true, w.map, ts.act)) {
            w.leftChain = true;
            Log("SealTailHits core %X: seal plays act %X outside its certain cut chain at +%.3f - later bursts are not this form's count (%d so far)",
                w.sid, ts.act, now - w.sess, w.bursts);
        }
    }
}
static void SealTailCluster(SealTailHitWatch& w, double now, int fresh, std::set<uint64_t>& freshOwners,
                            std::set<uint64_t>& current) {
    const bool newSource = std::any_of(freshOwners.begin(),freshOwners.end(),[&](uint64_t owner){return !w.clusterOwners.count(owner);});
    const bool newCluster = fresh && (now >= w.lastNew + 0.150 || newSource);
    if (newCluster) w.clusterOwners.clear();
    w.clusterOwners.insert(freshOwners.begin(),freshOwners.end());
    if (fresh) w.lastNew = now;
    w.previous.swap(current);
    if (newCluster && w.leftChain) {
        Log("SealTailHits core %X: post-exit burst at +%.3f outside the mapped chain, not counted (diagnostic only)", w.sid, now - w.sess);
    } else if (newCluster) {
        ++w.bursts;
        // Post-exit effects/actor reuse are diagnostic only, never training data.
        Log("SealTailHits core %X: post-exit burst %d at +%.3f (diagnostic only)",w.sid,w.bursts,now-w.sess);
    }
}
void SealTailHitTick() {
    if (g_tailHitWatches.empty()) return;
    const double now = Now();
    static std::vector<uint64_t> objects(kColliderPoolN);
    const bool poolOk = ReadColliderPool(objects);
    for (auto it = g_tailHitWatches.begin(); it != g_tailHitWatches.end();) {
        auto& w = *it;
        const int present = FormHideSealPresent(ActorTableGlobal(), w.seal);
        uint32_t id = 0;
        if (present == 0 || now - w.started > 30.0 || (present > 0 && Rd(w.seal, id) && (id >> 4) != w.boundId)) {
            SealTailFinish(w, present);
            it = g_tailHitWatches.erase(it); continue;
        }
        if (!poolOk) w.census = false;  // regression #145325: an unread tick may hide a burst
        if (present < 0 || !poolOk) { ++it; continue; }
        SealTailAdoptKids(w);
        std::map<uint64_t, uint64_t> remaining;
        std::set<uint64_t> current;
        int n = 0, fresh = 0;
        std::set<uint64_t> freshOwners;
        SealTailCensus(w, objects, remaining, current, n, fresh, freshOwners);
        SealTailChainCheck(w, present, now);
        SealTailCluster(w, now, fresh, freshOwners, current);
        w.open = n > 0;
        ++it;
    }
}
// M12f (#160179): SealEndOnHitTick's former function statics, one object so the tick can be split into helpers.
// Same names, types and initial values; the tick binds each as a reference where the static used to be.
struct AppearCollider { uint64_t owner; bool seen; };
struct SealEndState {
    uint64_t sxfSeal = 0;
    double sxfAt = 0;
    double sess = 0;
    uint64_t seal = 0;
    int bursts = 0;
    int want = 0;
    int speedWant = 0;
    SdhLiveTab liveTab;
    SdhWant sdh;
    bool open = false;
    bool fired = false;
    bool countedOpen = false;
    std::set<uint64_t> previous;
    double lastNew = -100;
    std::set<uint64_t> clusterOwners;
    bool censusComplete = true;
    double boundAt = 0;
    std::map<uint64_t, AppearCollider> appearance;
    int prevRaw = -1;
    int prevMasked = -1;
    int censusLines = 0;
    uint32_t sid = 0;
    uint32_t boundId = 0;
    double sourceSince = 0;
    std::vector<uint64_t> sources;
    std::map<uint64_t, int> sourceCensus;
    std::vector<uint64_t> pool;
    double earlySess = -1;
    int earlyN = 0;
    SdhResult shape;
    bool shapeOk = false;
    double lastClose = 0;
    double lastOpen = -1;
    double exitOpen = -1;
    int lastBurstOwner = 0;
    char ownerOrder[33] = {};
    int ownerLen = 0;
    std::set<uint64_t> thrownHit;
    int helperSpawns = 0;
    std::set<uint64_t> linkDone;
    double linkSess = -1;
    bool efSeen = false;
    bool efMissed = false;
    double efReachT = -1;
    int efState = -2;
    std::set<uint32_t> dumped;
    std::map<uint64_t, double> srcAt;
    double srcAtSess = -1;
    double settleLogged = -1;
    double firedSrcSess = -1;
    std::map<uint64_t, uint64_t> firedSrc;
    std::map<uint64_t, uint64_t> firedKey;
    std::set<uint64_t> firedSrcSaid;
    double hitBornSess = -1;
    std::map<uint64_t, double> hitBorn;
    std::set<uint64_t> chainSaid;
    double helperSess = -1;
    double helperOpen = -1;
    double sealHitSess = -1;
    std::set<uint64_t> helpers;
    double bodyLogSess = -1;
    int afterHitBursts = 0;
    double overLogged2 = -1;
    double holdLogged = -1;
    double heldLogged = -1;
    double shotLogged = -1;
    double zeroSess = -1;
    bool zeroSeen = false;
    std::set<uint64_t> zeroHit;
    int zeroWhy = -1;
    SdhResult zmap;
    bool zmapOk = false;
    bool zmapLive = false;
    bool zPassed = false;
    uint32_t zmapTried = 0xFFFFFFFF;
    int zFullMin = 0;
    int zFullMax = 0;
    uint32_t zFullSid = 0;
    bool zAgreeSaid = false;
    double zWant0Sess = -1;
    double liveSess = -1;
    int liveWhy = -1;
    uint32_t liveAct = 0xFFFFFFFF;
    double dumpSess = -1;
    double dumpAt = -1;
    int dumps = 0;
    int dumpLines = 0;
    std::set<uint64_t> dumpSaid;
    double nativeLearnSess = -1;
    double idleHeldSess = -1;
    double capLogged = -1;
};
SealEndState g_sealEndSt;
// M12f (#160179): SealEndOnHitTick parts, moved verbatim (state through g_sealEndSt, the tick's locals as parameters).
void SealHelperDataJoin(uint64_t actor, const char* why) {
    auto& seal = g_sealEndSt.seal; auto& want = g_sealEndSt.want; auto& speedWant = g_sealEndSt.speedWant; auto& sdh = g_sealEndSt.sdh;
    auto& sid = g_sealEndSt.sid;
    if (!seal || actor == seal || !sdh.Take(actor)) return;
    char hd[320]; const int h = SealDataHits(actor, sid, hd, sizeof hd);
    const int before = want;
    sdh.Join(h); speedWant = sdh.want; want = g_sealLiveEnd.load() > 0 ? 0 : sdh.want; ScUseWant(sdh.want, sdh.fromData);  // TASK #146237, #146322 count logs only
    Log("SealHitsData core %X: helper actor %llX joined (%s), its data %d -> want %d (was %d, learned %d) (%s)", sid, (unsigned long long)actor,
        why, h, want, before, sdh.learned, hd);
}

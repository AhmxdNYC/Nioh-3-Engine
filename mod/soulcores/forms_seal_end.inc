// forms_seal_end.inc - seal link probe, seal end (bosslog.cpp 8300-9901).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// TASK #137052 (human #137047): log only. Pointer links between one spawned part and the bound seal (the part's first 0x4000 bytes
// holding the seal chr / its root, and the seal's holding the part's), once per part per form, so live logs show the game's own link.
void SealSetLinkProbe(uint64_t actor) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& sid = g_sealEndSt.sid; auto& linkDone = g_sealEndSt.linkDone;
    auto& linkSess = g_sealEndSt.linkSess;
    if (!seal || !actor || actor == seal) return;
    if (linkSess != sess) { linkDone.clear(); linkSess = sess; }
    if (linkDone.size() >= 8 || !linkDone.insert(actor).second) return;
    uint64_t sealRoot = 0, partRoot = 0; uint32_t key = 0;
    Rd(seal + 0x20, sealRoot); Rd(actor + 0x20, partRoot); Rd(actor, key);
    char out[360]; size_t ol = 0; int hits = 0; out[0] = 0;
    auto scan = [&](uint64_t from, uint64_t chr, uint64_t root, const char* tag) {
        uint64_t buf[0x200];
        for (uint64_t off = 0; off < 0x4000 && hits < 10; off += sizeof buf) {
            if (!Copy(buf, from + off, sizeof buf)) break;
            for (int i = 0; i < 0x200 && hits < 10; ++i) {
                if (!buf[i] || (buf[i] != chr && buf[i] != root)) continue;
                if (ol + 32 < sizeof out) ol += (size_t)snprintf(out + ol, sizeof out - ol, " %s+%llX=%s", tag,
                                                                 (unsigned long long)(off + 8u * (uint64_t)i), buf[i] == chr ? "chr" : "root");
                ++hits;
            }
        }
    };
    scan(actor, seal, sealRoot, "part");
    scan(seal, actor, partRoot, "seal");
    Log("SealSetLink core %X: part %llX id %X%s", sid, (unsigned long long)actor, key >> 4,
        hits ? out : " - no pointer to or from the seal in 0x4000 bytes");
}
// SealEndSessionEdge helpers (split #164562)
static __forceinline void SeLearnDur(bool complete) {
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& fired = g_sealEndSt.fired;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    if (seal && sid && !fired && complete && censusComplete && boundAt > 0 && g_afterHitSpedSess.load() != sess) {  // regression #143747
        const int ms = (int)((Now() - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
        const int now1x = g_sealDurs.Note(sid, ms, g_sealMul.load());
        Log("SealExitEndPct core %X: attack duration %d ms (bind -> own despawn, x1 %d ms, was %d)", sid, ms, now1x, was);
    }
}
static __forceinline void SeResetState(bool on) {
    auto& sxfSeal = g_sealEndSt.sxfSeal;
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant;
    auto& liveTab = g_sealEndSt.liveTab;
    auto& sdh = g_sealEndSt.sdh;
    auto& open = g_sealEndSt.open;
    auto& fired = g_sealEndSt.fired;
    auto& countedOpen = g_sealEndSt.countedOpen;
    auto& previous = g_sealEndSt.previous;
    auto& lastNew = g_sealEndSt.lastNew;
    auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& appearance = g_sealEndSt.appearance;
    auto& prevRaw = g_sealEndSt.prevRaw;
    auto& prevMasked = g_sealEndSt.prevMasked;
    auto& censusLines = g_sealEndSt.censusLines;
    auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId;
    auto& sourceSince = g_sealEndSt.sourceSince;
    auto& sources = g_sealEndSt.sources;
    auto& sourceCensus = g_sealEndSt.sourceCensus;
    auto& shapeOk = g_sealEndSt.shapeOk;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& lastOpen = g_sealEndSt.lastOpen;
    auto& exitOpen = g_sealEndSt.exitOpen;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner;
    auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& ownerLen = g_sealEndSt.ownerLen;
    auto& thrownHit = g_sealEndSt.thrownHit;
    auto& helperSpawns = g_sealEndSt.helperSpawns;
    auto& efSeen = g_sealEndSt.efSeen;
    auto& efMissed = g_sealEndSt.efMissed;
    auto& efReachT = g_sealEndSt.efReachT;
    auto& efState = g_sealEndSt.efState;
    sdh.Reset(); liveTab = SdhLiveTab{}; shapeOk = false; sess = on ? Now() : 0; g_formSid.store(0); seal = 0; sid = 0; want = 0; speedWant = 0; bursts = 0; open = false; fired = false; sxfSeal = 0; lastClose = 0; lastOpen = -1; exitOpen = -1; lastBurstOwner = 0; ownerLen = 0; ownerOrder[0] = 0;
    thrownHit.clear(); helperSpawns = 0;
    countedOpen = false; boundAt = 0; appearance.clear(); previous.clear(); clusterOwners.clear(); lastNew = -100; prevRaw = prevMasked = -1; censusLines = 0;
    efSeen = efMissed = false; efReachT = -1; efState = -2;  // TASK #140119
    sources.clear(); sourceCensus.clear(); boundId = 0; censusComplete = true;
    // Spawn callbacks can precede the first observer tick (and the bound actor).
    // Use the accepted press snapshot, not observer/bind time, for source admission.
    sourceSince = on && g_pressSnap.t > 0 && g_pressSnap.t <= sess && sess - g_pressSnap.t <= 8.5
        ? g_pressSnap.t : sess;
    if (on) SealExitReplayBegin(sess); else g_fxrT0.store(0);
}
void SealEndSessionEdge(bool on) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& fired = g_sealEndSt.fired;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& thrownHit = g_sealEndSt.thrownHit;
    if (on != (sess > 0)) {
        // report #22: learn only from a form the seal itself finished (it despawned). 20:02:04.48 a form cut by a capture-change after 1.7 s
        // wrote [SealDur] 16127=1717 (was 2140, also from a cut form) and the next use smoked its exit 1.5 s in, mid-attack. Stored per-core
        // timings ([SealDur], [SealLastHit]) are no longer written or used (human #61089/#61094: no learned timings); the end comes from
        // THIS form's live hit bursts. Learn a minimum only at natural/terminal completion with readable samples; cut forms cannot lower it.
        const bool complete = !on && !strcmp(g_fh4EndWhy, "seal-despawn");
        // TASK #135613: a full form (the seal ended it by its own despawn) gives this core's attack duration for SealExitEndPct
        // human #143437: a form sped up after its last hit did not play at one known speed: its duration is not learned
        SeLearnDur(complete);
        if (seal && sid && !fired && complete && censusComplete && boundAt > 0 && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "own despawn");  // TASK #136328
        if (!on && seal && sid && !fired && !complete)
            Log("SealEndOnHit core %X: form ended by %s after %.3f s with %d bursts - not a complete form, nothing learned", sid, g_fh4EndWhy,
                Now() - sess, bursts);
        if (seal && sid && !fired && bursts > 0 && complete && censusComplete) {  // the seal finished the form by itself: learn this core's burst count
            // TASK #145111: no identity re-read here: the seal has despawned and its memory can be reused (F2527 Jailer Oni use 1 learned
            // nothing, use 2 did); every tick of the form already checked it (a mismatch clears censusComplete)
            const int had = SealHitsFor(sid);
            if (!had || bursts < had) {
                CoreIniSet(SecHits(), sid, bursts);
                Log("SealEndOnHit learn core %X: %d hit bursts (was %d) -> [%ls]", sid, bursts, had, SecHits());
            }
            SealFullMinNote(sid, bursts, "own despawn"); SealFullMaxNote(sid, bursts, "own despawn"); SealFullLowNote(sid, bursts, "own despawn");  // TASK #142009 min, #142146 max, #142184 low
            SealHelperLastLearn(sid, lastBurstOwner, "seal despawn");
            SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "seal despawn");
        }
        if (const uint64_t ts = g_tailSeal.load(); ts && ts != g_ghostSeal.load()) {
            g_tailSeal.store(0);
            Log("SealTailSpeed: form over, seal %llX back to normal speed t=%.3f", (unsigned long long)ts, Now());
        }
        SeResetState(on);
    }
}
// SealEndBind helpers (split #163508)
static __forceinline void SealTransDumpLog(const uint64_t& seal, const uint32_t& sid) {
    SdhQueue tq; SealQueueRead(seal, tq);
    Log("SealTransDump core %X act %X f%.1f: ok %d, %d transitions%s, link %X, reserved %llX", sid, tq.act, tq.frame, tq.ok, tq.nt, tq.listCut ? " (cut)" : "",
        tq.link, (unsigned long long)tq.resv);
    for (int i = 0; i < tq.nt && i < SDH_TR_MAX; ++i) {
        const SdhTrans& r = tq.t[i];
        Log("SealTransDump core %X t%d: kind %u enabled %d remap %d window f%d..f%d targets %X/%u %X/%u %X/%u %X/%u %X/%u %X/%u", sid, i, r.kind, r.enabled,
            r.remap, r.start, r.end, r.tgt[0], r.w[0], r.tgt[1], r.w[1], r.tgt[2], r.w[2], r.tgt[3], r.w[3], r.tgt[4], r.w[4], r.tgt[5], r.w[5]);
    }
}
bool SealEndBind(double now, bool liveEnd) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant; auto& liveTab = g_sealEndSt.liveTab; auto& sdh = g_sealEndSt.sdh;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId; auto& sources = g_sealEndSt.sources; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& helperSpawns = g_sealEndSt.helperSpawns;
    if (!seal && g_fh4.seal) {
        seal = g_fh4.seal; boundAt = now;
        uint32_t k = 0;
        if (!Rd(seal, k) || !(k >> 4)) { seal = 0; censusComplete = false; return true; }
        boundId = k >> 4; sid = boundId; want = SealHitsFor(sid); // spawned actor is authoritative, never the latest pad event
        if (const int dm = g_sealHitsData.load(); dm > 0) {  // TASK #135148: count from game data, before the first use
            // TASK #146620: the first form of each core this session dumps its action file, the bound action's raw rows and its live
            // transition list (SealRowDump / SealTransDump), so one use proves where its hits and its move end come from.
            auto& dumped = g_sealEndSt.dumped; const bool dump = dumped.insert(sid).second;
            char dd[320]; g_sdhDumpAll = dump; const int learned = want, data = SealDataHits(seal, sid, dd, sizeof dd); g_sdhDumpAll = false;
            if (dump) {
                SealTransDumpLog(seal, sid);
            }
            // live #135148 (13:19, 5129B): data 1 < learned 2, the second burst came from a helper actor, the form ended 1.79 s in with the
            // attack still going. Data never lowers a learned count; a data-only count is dropped when a helper actor joins (below).
            sdh.Bind(learned, data, dm);
            shape = g_sdhLastRead; shapeOk = g_sdhLastReadOk;  // TASK #135803 (read before any helper read overwrites it)
            liveTab = g_sdhLastReadOk ? g_sdhLive : SdhLiveTab{};  // TASK #146322 (same read; a helper read overwrites g_sdhLive)
            want = sdh.want;
            Log("SealHitsData core %X: data %d%s, learned %d -> want %d (%s)", sid, data, data > 0 ? "" : data == 0 ? " (not certain)" : " (unread)",
                learned, want, dd);
            // #135408: helper actors noted BEFORE the seal bound (spawn callbacks precede the bind) are in sources already: read them now.
            for (const uint64_t actor : sources) SealHelperDataJoin(actor, "before bind");
        }
        speedWant = g_sealHitsData.load() > 0 ? sdh.want : want;  // regression #146695: a helper join before bind already zeroed want
        if (liveEnd) want = 0;  // TASK #146322: no count ends the form (the counts above only log); SdhLiveDone below decides
        SealHelperLastBind(sid);  // #108262: one ini read per form
        helperSpawns = SealHelperSpawnsFor(sid);  // TASK #146170
        ScUseBind(sid, want, sdh.fromData, g_sealHitsData.load() > 0 ? sdh.sealData : -1, g_sealHitsData.load() > 0 ? sdh.learned : want, helperSpawns);  // TASK #146237
        SealExitReplayBound(now);
        g_fhFaceReq.store(true);
        CoreTplBind(sid, sess);
        Log("SealEndOnHit seal=%llX core %X bound %.3f s after the press, %d bursts seen so far: %d hit bursts known%s", (unsigned long long)seal, sid, now - sess,
            bursts, want, want ? " - live last-burst exit timing" : " - no future burst count in live collision pool; idle fallback");
    }
    return false;
}
void SealEndFrameState(double now, int exitAtLastHitMs, int efFrame, bool& frameDue) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& sdh = g_sealEndSt.sdh; auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& efSeen = g_sealEndSt.efSeen; auto& efMissed = g_sealEndSt.efMissed;
    auto& efReachT = g_sealEndSt.efReachT; auto& efState = g_sealEndSt.efState;
    if (seal && efFrame != efState) {
        if (efState != -2 || efFrame >= 0)
            Log("SealEndFrame core %X: %s (data %d, learned %d, want %d, helper data %d, chain last act %X, last window opens f%d, burst starts f%d%s%s%s)", sid,
                efFrame >= 0 ? "frame exit armed, the live count only logs" : "frame exit off, live count decides", sdh.sealData, sdh.learned, want, sdh.helperData,
                shapeOk && shape.lastIdx >= 0 ? shape.ids[shape.lastIdx] : 0xFFFF, shapeOk ? (int)shape.lastStart : -1, shapeOk ? (int)shape.lastBurstStart : -1,
                shapeOk && !shape.certain() ? ", not certain" : "", shapeOk && shape.loopHits ? ", loops" : "", shapeOk && shape.cut ? ", chain cut" : "");
        efState = efFrame;
    }
    if (efFrame >= 0) {
        SieSample es; SieRead(seal, es);
        const uint16_t lastAct = shape.ids[shape.lastIdx];
        if (es.act == lastAct) efSeen = true;
        if (efReachT < 0 && SdhEndFrameReached(shape, efFrame, es.act, es.f)) {
            efReachT = now;
            Log("SealEndFrame core %X: last window opens f%d, seal at f%.1f in act %X -> exit (%.3f s after the press, live burst %d/%d %s)", sid, efFrame, es.f,
                es.act, now - sess, bursts, want, open ? "open" : "closed");
        } else if (efReachT < 0 && efSeen && es.act != lastAct && es.act != 0xFFFFFFFF) {
            efMissed = true;
            Log("SealEndFrame core %X: seal left act %X for %X at f%.1f before f%d - live count decides (burst %d/%d) t=%.3f", sid, lastAct, es.act, es.f, efFrame,
                bursts, want, now);
        }
        // TASK #145804 (pc2 #145767, Main PC 83-run 13:25/13:26: A2ACB and CEF83 'NO HITS' every use): bound in C53, map 'C53 > idle' with
        // one window f20..f900; the frame exit fired at f20 with 0/1 live bursts and SealEndMinMs held it, then the seal played C56 (not
        // in the map, its real hit window f65) and the hold ended the form before that hit. Once the seal plays an action the map does not
        // name before the live count reaches the wanted count, the reached frame proves nothing: the live count (and the map SealExitZero
        // rebuilds from the live action) decides, as when the seal leaves before the frame. Of 24 frame-exit cores in that run only these 2.
        if (efReachT >= 0 && !efMissed && bursts < want && SdhNeedsRemap(shapeOk, shape, es.act)) {
            efMissed = true; efReachT = -1;
            Log("SealEndFrame core %X: seal plays act %X outside the mapped chain before its hit (burst %d/%d) - frame exit dropped, live count decides t=%.3f",
                sid, es.act, bursts, want, now - sess);
        }
        frameDue = !efMissed && efReachT >= 0 && now - efReachT >= (exitAtLastHitMs > 0 ? exitAtLastHitMs : 0) / 1000.0;
    }
}
// SealEndZeroRule helpers (split #162824)
static __forceinline void SealZeroWant0Note(double now) {
    auto& sess = g_sealEndSt.sess;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& zmapLive = g_sealEndSt.zmapLive;
    auto& zWant0Sess = g_sealEndSt.zWant0Sess;
    if (zmapLive && want <= 0 && zWant0Sess != sess) {
        zWant0Sess = sess;
        Log("SealExitZero core %X: map rebuilt from the live action, hit count unknown (want %d) - no 0 ms proof, the yokai's own end decides t=%.3f",
            sid, want, now - sess);
    }
}
static __forceinline void SealZeroAgreeNote(double now, const bool zAgreed) {
    auto& sess = g_sealEndSt.sess;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& zmapLive = g_sealEndSt.zmapLive;
    auto& zFullMin = g_sealEndSt.zFullMin;
    auto& zFullMax = g_sealEndSt.zFullMax;
    auto& zAgreeSaid = g_sealEndSt.zAgreeSaid;
    if (zmapLive && want > 0 && !zAgreed && !zAgreeSaid) {
        zAgreeSaid = true;
        Log("SealExitZero core %X: map rebuilt from the live action, complete forms land %d..%d (want %d) - no 0 ms proof in the source action, waits for the action to change t=%.3f",
            sid, zFullMin, zFullMax, want, now - sess);
    }
}
static __forceinline void SealZeroWhyNote(double now, const int why, const SieSample& zs, const uint64_t blocker) {
    auto& sess = g_sealEndSt.sess;
    auto& bursts = g_sealEndSt.bursts;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& zeroWhy = g_sealEndSt.zeroWhy;
    auto& zmap = g_sealEndSt.zmap;
    if (why != zeroWhy) {
        zeroWhy = why;
        if (why == 2) Log("SealExitZero core %X: seal data done (act %X f%.1f, last source act %X f%u), hit %d closed at %.3f s - waits for source %llX to be gone t=%.3f",
                          sid, zs.act, zs.f, zmap.srcIdx >= 0 ? zmap.ids[zmap.srcIdx] : 0, zmap.srcEnd, bursts, lastClose, (unsigned long long)blocker, now - sess);
    }
}
static __forceinline void SealZeroFire(double now, bool lowConf, bool& fire, bool& zeroFire, const int why, const SieSample& zs) {
    auto& sess = g_sealEndSt.sess;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& zmap = g_sealEndSt.zmap;
    auto& zmapLive = g_sealEndSt.zmapLive;
    if (!why) {
        fire = zeroFire = true;
        Log("SealExitZero core %X: last hitbox closed at %.3f s (hit %d, want %d%s), seal act %X f%.1f past its last source f%u in act %X%s, no thrown actor left - turning back %.3f s after the press (+%d ms)",
            sid, lastClose, bursts, want, lowConf ? ", count not certain" : "", zs.act, zs.f, zmap.srcEnd, zmap.srcIdx >= 0 ? zmap.ids[zmap.srcIdx] : 0,
            zmapLive ? " (map rebuilt from the live action)" : "", now - sess,
            (int)((now - sess - lastClose) * 1000.0));
    }
}
void SealEndZeroRule(double now, bool liveEnd, bool idleOnly, bool lowConf, bool poolOk, int n, bool minHeld, bool& fire, bool& zeroFire) {
    auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& boundAt = g_sealEndSt.boundAt; auto& sources = g_sealEndSt.sources;
    auto& lastClose = g_sealEndSt.lastClose; auto& srcAt = g_sealEndSt.srcAt; auto& zeroSeen = g_sealEndSt.zeroSeen;
    auto& zeroHit = g_sealEndSt.zeroHit; auto& zmap = g_sealEndSt.zmap;
    auto& zmapOk = g_sealEndSt.zmapOk; auto& zmapLive = g_sealEndSt.zmapLive; auto& zPassed = g_sealEndSt.zPassed;
    auto& zFullMin = g_sealEndSt.zFullMin; auto& zFullMax = g_sealEndSt.zFullMax;
    if (!liveEnd && g_exitZero.load() > 0 && (!fire || minHeld) && !idleOnly && seal && poolOk && !n && !open && bursts > 0 && lastClose > 0) {
        SieSample zs; SieRead(seal, zs);
        // TASK #141995: a rebuilt map needs a known hit count; say once per form when it cannot prove the end
        SealZeroWant0Note(now);
        const bool zAgreed = SdhCountAgreed(zFullMin, zFullMax, want);  // TASK #142184: zFullMin = [SealHitsFullLow*]
        SealZeroAgreeNote(now, zAgreed);
        int why = (zmapLive ? SdhRemapDone(zmapOk, zmap, zs.act, zs.f, zeroSeen, zPassed, bursts, want, zAgreed)
                            : SdhSealSourcesDone(zmapOk, zmap, zs.act, zs.f, zeroSeen, bursts, want)) ? 0 : 1;
        uint64_t blocker = 0;
        if (!why) {
            const uint64_t tbl = ActorTableGlobal();
            for (const uint64_t actor : sources) {
                if (!actor || actor == seal || actor == g_fh4.owner) continue;
                const auto at = srcAt.find(actor);
                const bool thrown = at != srcAt.end() && boundAt > 0 && at->second > boundAt;
                if (!thrown && !zeroHit.count(actor)) continue;  // a body part / standing object that never hit is not a hit source
                if (FormHideSealPresent(tbl, actor) != 0) { why = 2; blocker = actor; break; }  // still there (or unreadable): its hit can come
            }
        }
        SealZeroWhyNote(now, why, zs, blocker);
        SealZeroFire(now, lowConf, fire, zeroFire, why, zs);
    }
}
void SealEndNativeLearn(double now, bool poolOk, int n, bool fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& open = g_sealEndSt.open;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose; auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& thrownHit = g_sealEndSt.thrownHit; auto& nativeLearnSess = g_sealEndSt.nativeLearnSess;
    if (seal && g_sieFireSeal == seal && g_sieNativeEnd && nativeLearnSess != sess && poolOk && censusComplete && sid && bursts > 0 &&
        SealTimingIdentityMatches(seal, sid)) {
        nativeLearnSess = sess;
        const int had = SealHitsFor(sid);
        const bool closedAll = !n && !open && lastClose > 0;
        if (closedAll && (!had || bursts < had)) {
            CoreIniSet(SecHits(), sid, bursts);
            Log("SealEndOnHit learn core %X: %d hit bursts (was %d) -> [%ls], attack complete at idle edge (%s, %s)",
                sid, bursts, had, SecHits(), g_sieWhy, fire ? "exit already fired this tick" : "idle fallback");
        }
        if (closedAll) { SealFullMinNote(sid, bursts, "idle edge"); SealFullMaxNote(sid, bursts, "idle edge"); SealFullLowNote(sid, bursts, "idle edge"); }  // TASK #142009 min, #142146 max, #142184 low
        // #108262: always visible in live logs, so an idle edge that falls between a helper and a later seal burst can be spotted
        Log("SealHelperLast core %X: native idle edge %.3f s after the press, %d bursts, owner order %s (S seal, H helper only) -> last %s",
            sid, now - sess, bursts, ownerOrder, lastBurstOwner == 1 ? "helper" : "seal");
        SealHelperLastLearn(sid, lastBurstOwner, "idle edge");
        SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "idle edge");  // like the owner flag: a helper still hitting at the edge needs no closed window (human 21:00:19, 3 bursts, cart mid-hit)  // #108189: the owner of the last burst needs no closed window
        // TASK #135613: the idle edge is the attack's live end: this core's duration for SealExitEndPct (memory only)
        if (boundAt > 0 && g_afterHitSpedSess.load() != sess) {  // regression #143747 / human #143437: not when sped after the last hit
            const int ms = (int)((now - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
            Log("SealExitEndPct core %X: attack duration %d ms (bind -> idle edge, x1 %d ms, was %d)", sid, ms, g_sealDurs.Note(sid, ms, g_sealMul.load()), was);
        }
        if (boundAt > 0 && lastClose > 0 && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "idle edge");  // TASK #136328
    }
}
void SealEndFire(double now, bool idleOnly, int exitAtLastHitMs, bool frameDue, bool atkOnly, bool helperDue, bool openDue) {
    auto& sxfSeal = g_sealEndSt.sxfSeal; auto& sxfAt = g_sealEndSt.sxfAt; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open; auto& fired = g_sealEndSt.fired;
    auto& previous = g_sealEndSt.previous; auto& lastNew = g_sealEndSt.lastNew; auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& appearance = g_sealEndSt.appearance; auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId; auto& sourceSince = g_sealEndSt.sourceSince; auto& sources = g_sealEndSt.sources;
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk; auto& exitOpen = g_sealEndSt.exitOpen;
    auto& helpers = g_sealEndSt.helpers;
    fired = true;
    if (openDue && !idleOnly) Log("SealCover: core %X last burst %d/%d opened %.3f s after press, exit +%d ms (observed %.3f s, minimum %d ms)",
        sid, bursts, want, exitOpen, exitAtLastHitMs, now - sess, g_sealEndMinMs.load());
    if (g_sdHeld == seal && !openDue && !frameDue) { Log("SealEndOnHit: releasing held SealDefer request"); SealDeferRelease("last-hit"); return; }
    if (g_ghostOn.load() > 0) {  // pc #57569: end the form now, the seal runs on invisible (tail speed) until its own despawn
        // Copy the already-filtered state before the visible form resets; never replay exit effects.
        if (g_tailHitWatches.size() >= 8) {
            Log("SealTailHits: observer capacity reached; discard oldest without learning a terminal count");
            g_tailHitWatches.erase(g_tailHitWatches.begin());
        }
        SealTailHitWatch watch;
        watch.seal = seal; watch.player = g_fh4.owner; watch.sid = sid; watch.boundId = boundId; watch.sess = sess; watch.sourceSince = sourceSince;
        watch.previous = previous; watch.lastNew = lastNew; watch.clusterOwners = clusterOwners;
        watch.started = now; watch.bursts = watch.atExit = bursts; watch.open = open; watch.atkOnly = atkOnly; watch.census = censusComplete;
        for (const auto& a : appearance) watch.appearance.emplace(a.first, a.second.owner);
        watch.kids = sources;
        watch.chainCap = shapeOk && shape.certain() && shape.cut; watch.map = shape;  // TASK #145723
        g_tailHitWatches.push_back(watch);
        Log("SealTailHits core %X: watching after ghost exit from burst %d until despawn", sid, bursts);
        g_tailT0.store(now);
        if (g_tailMul.load() > 1.f && !helperDue) g_tailSeal.store(seal);  // #108161: helper exit, seal keeps its form speed
        g_ghostT.store(now);
        const bool smoke = SealExitCore(sid);
        int made = 0;
        if (smoke && g_ghostFadeMs > 0) {
            uint64_t sr = 0; float k6 = 1.f;
            g_ghostFade0 = Rd(seal + 0x20, sr) && sr && Rd(sr + 0x248, k6) && std::isfinite(k6) && k6 > 0.f ? k6 : 1.f;
            g_ghostFadeSeal.store(seal);
        } else g_ghostFadeSeal.store(0);
        if (smoke && g_sxfOn.load() > 0 && g_sxfN > 0) made = SealExitFxSpawn(g_sxfOwner == 1 ? seal : FkPlayer());
        int replay = smoke ? SealExitReplayQueue(seal, FkPlayer()) : 0;
        if (smoke) for (uint64_t actor : sources) if (actor && actor != seal && !(helperDue && helpers.count(actor))) {
            replay += SealExitReplayQueue(actor, actor, true);
            if (g_sxfOn.load()>0 && g_sxfN>0) made += SealExitFxSpawn(actor);
        }
        if (smoke) Log("SealExitReplay: %d start effects queued for the exit of core %X", replay, sid);
        const int hideMs = smoke && replay > 0 && g_coverOn.load() > 0 ? g_ghostHideMs.load() : 0;  // human #58146: smoke > yokai gone > player
        g_ghostHideAt.store(hideMs > 0 ? now + hideMs / 1000.0 : 0);
        g_ghostSeal.store(seal);
        std::vector<uint64_t> ghosts = sources;
        if (helperDue) ghosts.erase(std::remove_if(ghosts.begin(), ghosts.end(), [&](uint64_t a) { return a != seal && helpers.count(a); }), ghosts.end());
        if (std::find(ghosts.begin(),ghosts.end(),seal)==ghosts.end()) ghosts.push_back(seal);
        g_ghostKeepSpeed.store(helperDue);
        PressGhostBegin(ghosts,smoke);
        g_ghostKeepSpeed.store(false);
        GhostHideSeal(seal);
        const int revMs = g_revealMs.load() > hideMs ? g_revealMs.load() : hideMs;
        g_ghostReqAt.store(smoke && replay > 0 ? now + revMs / 1000.0 : 0);
        if (smoke) Log("SealCover: exit smoke now, yokai hidden in %d ms, player back in %d ms", hideMs, smoke && replay > 0 ? revMs : 0);
        g_ghostReq.store(seal);
        Log("SealEndOnHit seal=%llX core %X hit burst %d exit %.3f s after the press: ghost exit (seal hidden, form ends, tail x%.2f) exit smoke %s fade %d ms from %.3f fx %d/%d t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, g_tailMul.load(), smoke ? "ON" : "off (core not in SealExitFxCore)", smoke ? g_ghostFadeMs : 0,
            g_ghostFade0, made, smoke && g_sxfOn.load() > 0 ? g_sxfN : 0, now);
        return;
    }
    if (g_sxfOn.load() > 0 && g_sxfN > 0) {  // pc #57269: shadow exit instead of the tail
        const uint64_t ow = g_sxfOwner == 1 ? seal : FkPlayer();
        const int made = SealExitFxSpawn(ow);
        sxfSeal = seal; sxfAt = now + g_sxfMs / 1000.0;
        Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: exit fx %d/%d on %s %llX bone %d, despawn in %d ms t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, made, g_sxfN, g_sxfOwner == 1 ? "seal" : "player", (unsigned long long)ow, g_sxfBone, g_sxfMs, now);
        return;
    }
    if (g_tailMul.load() > 1.f) {  // pc #57162: no early cut - the rest of the animation plays at x speed until the seal's natural end
        g_tailT0.store(now);
        g_tailSeal.store(seal);
        Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: tail speedup x%.2f (ramp from x%.2f over %.0f ms) until its natural end t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, g_tailMul.load(), g_sealMul.load() > 1.f ? g_sealMul.load() : 1.f, g_tailRampMs.load(), now);
        return;
    }
    const int ok = SealQueueDespawn(seal);
    Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: despawn queued via 681E9C ok=%d t=%.3f", (unsigned long long)seal, sid,
        bursts, now - sess, ok, now);
}
// M12f step 3 (#160221): SealEndOnHitTick's per-tick locals of the collider-pool census, one object per tick.
struct OpenHitObj { uint64_t o, raw8, own; int slot; bool chain; };
struct SealTickLocals {
    int n = 0, body = 0, raw = 0, masked = 0, direct = 0, helper = 0, fresh = 0;
    std::set<uint64_t> current;
    std::map<uint64_t, int> actorRaw, freshActors;
    // human #146610 (Kasha stayed transformed 4 s after her throw): actorRaw also counts the colliders the actor already had at its bind /
    // spawn (appearance, masked) and plain body colliders. Those stay out while the yokai exists, so the live end read 'seal hit objects
    // still open' until idle on every use. actorHit counts only the hit objects the burst count counts (n).
    std::map<uint64_t, int> actorHit;
    // TASK #147156 (pc2 diag #147091: 310 of 321 objects that blocked the live end were projectile/effect objects, aid 0, hits 0, untimed
    // rows, open 0.5-1.4 s after the seal's last source frame): the hit objects of the actor's OWN body, not those it fired. A fired object
    // (obj+8 = projectile / effect, chain 325F40) lives on its own after the ghost exit (2B9A8 post-exit burst 17 at +4.124, ghost exit
    // +4.04), like a thrown helper; only the body's objects end with the form.
    std::map<uint64_t, int> actorBodyHit, actorFired;
    // TASK #147337 (pc2 #147336): a fired object still blocks while its row can still hit (SdhHitObjCanHit); actorFired keeps only the
    // fired objects with no hit left, actorFiredLive the ones that can still hit (493B / BEF02 / 2B9A8: they make the attack's later hits).
    std::map<uint64_t, int> actorFiredLive;
    // TASK #147060: the objects actorHit counts, kept for the live end's 'hit objects still open' diagnostic (SealEndLiveEnd)
    std::vector<OpenHitObj> openObjs;
    // TASK #147986: recorded fired entities with no collider open this tick that are still in the actor table (unreadable table = still
    // out: unread is not proof of 'no hit left'). An entity that left the table is dropped for the rest of the form.
    std::map<uint64_t, int> actorFiredOut;
};
void SealReadHitObj(uint64_t o, SdhHitObjDiag& d) {
    d.obj = o;
    if (Rd(o, d.shape) && d.shape) d.shapeOk = Rd(d.shape + 0x10, d.mask);
    Rd(o + 0xD4, d.d4); Rd(o + 0xD8, d.d8); Rd(o + 0x1E8, d.aid);
    if (Rd(o + 0xB0, d.h) && d.h) {
        d.hOk = Rd(d.h + 0xE4, d.hits); Rd(d.h + 0x13C, d.hbits);
        if (Rd(d.h, d.row) && d.row)
            d.rowOk = Rd(d.row + 0x08, d.start) && Rd(d.row + 0x0A, d.end) && Rd(d.row + 0x0C, d.len) && Rd(d.row + 0x10, d.power) &&
                      Rd(d.row + 0x12, d.elem) && Rd(d.row + 0x14, d.type) && Rd(d.row + 0x21, d.cap) && Rd(d.row + 0x48, d.r48);
    }
}
void SealEndPoolScan(SealTickLocals& tl, double now, bool poolOk, bool bindWindow, bool spawnWindow, bool atkOnly) {
    auto& n = tl.n; auto& body = tl.body; auto& raw = tl.raw; auto& masked = tl.masked; auto& direct = tl.direct; auto& helper = tl.helper;
    auto& fresh = tl.fresh; auto& current = tl.current; auto& actorRaw = tl.actorRaw; auto& freshActors = tl.freshActors;
    auto& actorHit = tl.actorHit; auto& actorBodyHit = tl.actorBodyHit; auto& actorFired = tl.actorFired;
    auto& actorFiredLive = tl.actorFiredLive; auto& openObjs = tl.openObjs; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& previous = g_sealEndSt.previous; auto& appearance = g_sealEndSt.appearance; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& pool = g_sealEndSt.pool; auto& firedSrc = g_sealEndSt.firedSrc;
    auto& firedKey = g_sealEndSt.firedKey; auto& hitBorn = g_sealEndSt.hitBorn; auto& chainSaid = g_sealEndSt.chainSaid;
    auto& readHitObj = SealReadHitObj;
    for (int i = 0; poolOk && i < kColliderPoolN; ++i) {
        const uint64_t o = pool[i];
        if (!o) continue;
        auto excluded = appearance.find(o);
        if (excluded != appearance.end()) excluded->second.seen = true; // preserve identity across owner/attack-data changes
        uint64_t own = 0;
        if (!Rd(o + 8, own) || !own || own == g_fh4.owner) continue;
        // TASK #142938 (human #142934: core 1's flames had a hitbox the count missed): [obj+8] can be a projectile / effect object;
        // resolve it to the firing character like the game's own hit apply (325F40), then test seal / helpers. No per-core list.
        bool viaChain = false;
        const uint64_t raw8 = own;
        const uint64_t res = HitOwnerMine(own, HoRd, [&](uint64_t a) {
            return (seal && a == seal) || std::find(sources.begin(), sources.end(), a) != sources.end(); }, &viaChain);
        bool mine = res != 0;
        if (mine) own = res;
        if (viaChain && g_chainHitLines < 48 && chainSaid.insert(o).second) {
            ++g_chainHitLines;
            Log("SealHitChain core %X +%.3f collider %llX owner %llX -> %s %llX (projectile/effect counted)", sid, now - sess,
                (unsigned long long)o, (unsigned long long)raw8, own == seal ? "seal" : "helper", (unsigned long long)own);
        }
        if (mine) ++actorRaw[own];
        if (mine && (bindWindow || spawnWindow) && excluded == appearance.end())
            excluded = appearance.emplace(o, AppearCollider{own, true}).first;
        if (mine && atkOnly) {  // body collider (no attack data, no attack id) = not a hit
            if (IsBodyCollider(o)) { ++body; mine = false; }
        }
        if (mine) {
            ++raw;
            if (excluded != appearance.end()) { ++masked; }
            else {
                ++n; ++actorHit[own]; if (own == seal) ++direct; else ++helper;
                if (!viaChain) ++actorBodyHit[own];
                else {
                    SdhHitObjDiag fd; readHitObj(o, fd); const bool canHit = SdhHitObjCanHit(fd);
                    ++(canHit ? actorFiredLive : actorFired)[own];
                    if (canHit && raw8 != own) {  // TASK #147986: this entity can fire again; #148163: its registry key is read while its collider is open
                        firedSrc[raw8] = own; uint64_t k = 0; if (!firedKey.count(raw8) && Rd(raw8, k)) firedKey[raw8] = k; }
                }
                openObjs.push_back(OpenHitObj{o, raw8, own, i, viaChain}); hitBorn.emplace(o, now);
                current.insert(o); if (!previous.count(o)) { ++fresh; ++freshActors[own]; }
            }
        }
    }
}
// SealEndLiveEnd helpers (split #163783)
static __forceinline void SealLiveWhyLog(const int ld, const SdhQueue& lq, const char (&lw)[200], int& liveWhy, uint32_t& liveAct, const uint32_t& sid, const int& bursts, const double now, const double& sess) {
    liveWhy = ld; liveAct = lq.act;
    Log("SealLiveEnd core %X: %s | act %X f%.1f, reserved %llX%s, list %d%s, link %X, bursts %d t=%.3f", sid, lw, lq.act, lq.frame,
        (unsigned long long)lq.resv, lq.held ? " (held)" : "", lq.nt, lq.listCut ? " cut" : "", lq.link, bursts, now - sess);
}
void SealEndLiveEnd(SealTickLocals& tl, double now, bool liveEnd, bool idleOnly, bool poolOk, int firedCanHit, bool lastThrown, bool& fire, bool& zeroFire) {
    auto& actorBodyHit = tl.actorBodyHit; auto& actorFired = tl.actorFired; auto& actorFiredLive = tl.actorFiredLive;
    auto& openObjs = tl.openObjs; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& liveTab = g_sealEndSt.liveTab; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& lastOpen = g_sealEndSt.lastOpen; auto& srcAt = g_sealEndSt.srcAt;
    auto& hitBorn = g_sealEndSt.hitBorn; auto& afterHitBursts = g_sealEndSt.afterHitBursts; auto& zeroHit = g_sealEndSt.zeroHit;
    auto& readHitObj = SealReadHitObj;
    auto& liveSess = g_sealEndSt.liveSess; auto& liveWhy = g_sealEndSt.liveWhy; auto& liveAct = g_sealEndSt.liveAct;
    if (liveSess != sess) { liveSess = sess; liveWhy = -1; liveAct = 0xFFFFFFFF; }
    if (liveEnd && seal && !fire && !idleOnly && poolOk) {
        SdhQueue lq; SealQueueRead(seal, lq);
        char lw[200];
        int ld = liveTab.n > 0 ? SdhLiveDone(liveTab, lq.act, SealHitFrame(seal, lq.frame), lq, lw, sizeof lw) : SDH_LD_UNREAD;  // TASK #146620: hit rows on the clip clock
        if (liveTab.n <= 0) snprintf(lw, sizeof lw, "the seal's action file was not read at bind");
        uint64_t blocker = 0;
        const bool stateDone = !ld;  // the seal's own state has no hit left to play
        if (!ld) {
            const auto me = actorBodyHit.find(seal); const auto mf = actorFiredLive.find(seal);
            if (me != actorBodyHit.end() && me->second > 0) { ld = 100; blocker = seal; snprintf(lw, sizeof lw, "seal hit objects still open"); }
            else if (mf != actorFiredLive.end() && mf->second > 0) {
                ld = 100; blocker = seal; snprintf(lw, sizeof lw, "%d fired projectile/effect objects of the seal can still hit", mf->second); }
            else if (actorFiredOut.count(seal) && actorFiredOut[seal] > 0) {  // TASK #147986
                ld = 100; blocker = seal; snprintf(lw, sizeof lw, "%d fired projectile/effect entities of the seal are still out (they fire again)", actorFiredOut[seal]); }
        }
        if (!ld) for (const uint64_t actor : sources) {
            if (!actor || actor == seal || actor == g_fh4.owner || !zeroHit.count(actor)) continue;
            const auto at = srcAt.find(actor);
            if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue;  // thrown helper: out, stays visible
            const auto ar = actorBodyHit.find(actor); const auto af = actorFiredLive.find(actor);
            if (ar != actorBodyHit.end() && ar->second > 0) { ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX hit objects still open", (unsigned long long)actor); break; }
            if (af != actorFiredLive.end() && af->second > 0) {
                ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX fired objects can still hit", (unsigned long long)actor); break; }
            if (actorFiredOut.count(actor) && actorFiredOut[actor] > 0) {  // TASK #147986
                ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX fired entities are still out", (unsigned long long)actor); break; }
        }
        if (!ld && bursts <= 0) { ld = 102; snprintf(lw, sizeof lw, "no hit yet this form"); }
        // TASK #147060 (diagnostic only): which objects keep the live end blocked. Each blocking object once when it first blocks, then the
        // whole blocking set again every 500 ms while the block lasts (its hit count / row can change), at most 8 dumps and 48 lines a form.
        auto& dumpSess = g_sealEndSt.dumpSess; auto& dumpAt = g_sealEndSt.dumpAt; auto& dumps = g_sealEndSt.dumps; auto& dumpLines = g_sealEndSt.dumpLines; auto& dumpSaid = g_sealEndSt.dumpSaid;
        if (dumpSess != sess) { dumpSess = sess; dumpAt = -1; dumps = 0; dumpLines = 0; dumpSaid.clear(); }
        if ((ld == 100 || ld == 101) && blocker) {
            bool newObj = false;
            for (const auto& h : openObjs) if (h.own == blocker && !dumpSaid.count(h.o)) newObj = true;
            const bool again = dumpAt >= 0 && now - dumpAt >= 0.5;
            if ((newObj || again) && dumps < 8 && dumpLines < 48) {
                ++dumps; dumpAt = now; int k = 0;
                for (const auto& h : openObjs) {
                    if (h.own != blocker || dumpLines >= 48) continue;
                    SdhHitObjDiag d; readHitObj(h.o, d); d.raw8 = h.raw8; d.own = h.own; d.slot = h.slot; d.chain = h.chain;
                    const auto hb = hitBorn.find(h.o); d.age = hb != hitBorn.end() ? (float)(now - hb->second) : -1.f;
                    char ol[400]; SdhHitObjLine(d, ol, sizeof ol);
                    Log("SealLiveEnd open core %X dump %d #%d %s: %s | seal act %X f%.1f, bursts %d, last open %.3f t=%.3f", sid, dumps, k++,
                        dumpSaid.insert(h.o).second ? "new" : "still", ol, lq.act, lq.frame, bursts, lastOpen, now - sess);
                    ++dumpLines;
                }
            }
        }
        if (ld != liveWhy || (ld && lq.act != liveAct)) {
            SealLiveWhyLog(ld, lq, lw, liveWhy, liveAct, sid, bursts, now, sess);
        }
        // human #146609 ('I want the speed up applying for sure'): with the live end the hit count is 0 (want), so FormAfterHitSpeed above
        // never armed. Same rule from the live state: the seal has no hit left to play, a hit landed, and its last hit object is out
        // (closed or no new object for 150 ms, lastThrown) but still open -> the form plays at FormAfterHitSpeed until it turns back.
        // A later burst undoes it and re-arms, as above (#143512). Every core, no count.
        if (stateDone && (ld == 100 || ld == 101) && bursts > 0 && lastThrown && !firedCanHit && g_afterHitMul.load() > 1.f && g_fh4.owner &&
            seal == g_fh4.seal && g_afterHitSess.load() != sess) {
            ScUseAfterHit(now);
            g_afterHitT0.store(now); g_afterHitFormT.store(g_fh4.started); g_afterHitSess.store(sess); g_afterHitSpedSess.store(sess); g_afterHitSeal.store(seal); afterHitBursts = bursts;
            Log("FormAfterHit core %X: live state has no hit left, hit %d is out (%s) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f",
                sid, bursts, lw, (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
        }
        if (!ld) {
            fire = zeroFire = true;
            int fired = 0; for (const auto& f : actorFired) fired += f.second;
            char fw[96] = "";
            if (fired > 0) snprintf(fw, sizeof fw, ", %d fired projectile/effect objects with no hit left stay open (they outlive the form)", fired);
            Log("SealLiveEnd core %X: attack over from live state (%s), %d bursts - turning back %.3f s after the press%s", sid, lw, bursts, now - sess, fw);
        }
        (void)blocker;
    }
}
// M12f step 4 (#160318): more SealEndOnHitTick blocks, moved verbatim (tick locals as parameters, state and tick locals bound by name).
void SealEndNoteSources(double now) {
    auto& seal = g_sealEndSt.seal; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sourceSince = g_sealEndSt.sourceSince; auto& sources = g_sealEndSt.sources; auto& srcAt = g_sealEndSt.srcAt;
    // Retain every noted actor from this press, including actors preceding the bound seal.
    for (int k = 0; k < 8; ++k) {
        const uint64_t actor = g_sehKid[k];
        if (!actor || actor == g_fh4.owner || g_sehKidT[k] < sourceSince || g_sehKidT[k] > now) continue;
        if (std::find(sources.begin(), sources.end(), actor) == sources.end()) {
            sources.push_back(actor);
            // live #135318: 5129B's real hit comes from an actor the seal spawns (65A8A8). Its hits are in ITS loaded action data: read it the
            // same way and add it. Not certain / unreadable -> the data count is dropped (learned count or idle fallback).
            SealHelperDataJoin(actor, "spawn");
            srcAt.emplace(actor, g_sehKidT[k]);
            Log("SealHitSource core %X actor=%llX spawn=%.3f snapshot=%.3f bound=%llX set=%s", sid,
                (unsigned long long)actor, g_sehKidT[k], sourceSince, (unsigned long long)seal, !boundAt || g_sehKidT[k] <= boundAt ? "body" : "thrown");
        }
    }
    if (g_hitSourceSnapshot == sourceSince) for (const auto& entry : g_pressHitSources) {
        if (entry.at < sourceSince || entry.at > now || entry.actor == g_fh4.owner) continue;
        if (std::find(sources.begin(), sources.end(), entry.actor) == sources.end()) {
            sources.push_back(entry.actor);
            SealHelperDataJoin(entry.actor, "press source");  // #135408: this list's helpers were never read
            srcAt.emplace(entry.actor, entry.at);
            Log("SealHitSource core %X actor=%llX spawn=%.3f snapshot=%.3f bound=%llX set=%s", sid,
                (unsigned long long)entry.actor, entry.at, sourceSince, (unsigned long long)seal, !boundAt || entry.at <= boundAt ? "body" : "thrown");
        }
    }
    if (seal) for (const uint64_t actor : sources) SealSetLinkProbe(actor);  // TASK #137052, log only
}
void SealEndSettle(double now, int nowMs, int endAtMs, bool& endHold) {
    auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open;
    auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;
    auto& lastClose = g_sealEndSt.lastClose;
    // TASK #135803: every hit the game data allows is in and closed for SealExitSettleMs -> the attack is over, no idle wait to EndPct
    if (endHold && SdhHitsSettled(shapeOk, shape, bursts, want, open, (int)(lastClose * 1000.0), nowMs, g_exitSettleMs.load())) {
        endHold = false;
        auto& settleLogged = g_sealEndSt.settleLogged;
        if (settleLogged != sess) {
            settleLogged = sess;
            Log("SealExitSettle core %X: hit %d/%d closed at %.3f s, data minimum %d (own %d, spawns %d, untimed %d) - hold released %.3f s after the press (EndPct exit was %.3f s)",
                sid, bursts, want, lastClose, SdhMinBursts(shape), shape.bursts, shape.spawns, shape.untimed, now - sess, endAtMs / 1000.0);
        }
    }
}
void SealEndEarlySmoke(bool natural, double now, bool idleOnly, bool atOpen, bool& endHold) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& earlySess = g_sealEndSt.earlySess; auto& earlyN = g_sealEndSt.earlyN;
    auto& lastClose = g_sealEndSt.lastClose;
    if (natural && !idleOnly && !atOpen) {
        // human #61113/#61119: with a known hit count the smoke starts at THIS form's real last close, never from a learned time
        const bool lastDone = want && bursts >= want && !open && lastClose > 0 && !endHold;  // TASK #135613
        const int endMs = lastDone ? (int)(lastClose * 1000.0) + g_lastHitGraceMs.load() : 0;
        if (endMs && earlySess != sess && SealExitCore(sid) && (lastDone || (now - sess) * 1000.0 >= endMs - g_exitLeadMs.load())) {
            earlySess = sess;
            earlyN = SealExitReplayQueue(seal, FkPlayer());
            Log("SealCover: exit smoke %.3f s after the press, form ends at %.3f s (last hit %d/%d closed + %d ms), %d effects", now - sess,
                endMs / 1000.0, bursts, want, g_lastHitGraceMs.load(), earlyN);
        }
    }
}
void SealEndCensusReset(SealTickLocals& tl, bool& poolOk) {
    auto& actorRaw = tl.actorRaw; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& appearance = g_sealEndSt.appearance;
    auto& sources = g_sealEndSt.sources;
    // TASK #147986 (pc2 FAIL #147986 on 8f82e0cc: 493B ended at 4 of 9 bursts with 'nothing open'): a fired projectile / effect entity
    // ([collider+8], type 4 / 2 / 6) fires a NEW collider for each of its hits (493B: entity 1AB1C0DA1F0 fired colliders at +1.32 and
    // +1.44 s, the tail bursts 5-6 came after the pool had drained to 1 dead object). Between two hits none of its colliders is open, so
    // the pool alone reads 'no hit left'. Every entity that fired a collider that can hit is kept for the form (owner = firing actor);
    // while it is still in the actor table it can fire again and blocks like an open collider. Gone from the table = its hits are over.
    auto& firedSrcSess = g_sealEndSt.firedSrcSess; auto& firedSrc = g_sealEndSt.firedSrc; auto& firedKey = g_sealEndSt.firedKey; auto& firedSrcSaid = g_sealEndSt.firedSrcSaid;
    if (firedSrcSess != sess) { firedSrcSess = sess; firedSrc.clear(); firedKey.clear(); firedSrcSaid.clear(); }
    auto& hitBornSess = g_sealEndSt.hitBornSess; auto& hitBorn = g_sealEndSt.hitBorn;  // first tick each counted object was seen this form
    auto& chainSaid = g_sealEndSt.chainSaid;  // TASK #147060: SealHitChain once per collider per form (48 lines of one Yasha collider starved every later core)
    if (hitBornSess != sess) { hitBornSess = sess; hitBorn.clear(); chainSaid.clear(); g_chainHitLines = 0; }
    for (uint64_t actor : sources) actorRaw[actor] = 0;
    if (seal) actorRaw[seal] = 0;
    if (poolOk) for (auto& entry : appearance) entry.second.seen = false;
}
void SealEndCensusLog(SealTickLocals& tl, double now, bool& poolOk) {
    auto& n = tl.n; auto& body = tl.body; auto& raw = tl.raw; auto& masked = tl.masked; auto& direct = tl.direct; auto& helper = tl.helper;
    auto& current = tl.current; auto& actorRaw = tl.actorRaw; auto& sess = g_sealEndSt.sess; auto& appearance = g_sealEndSt.appearance;
    auto& prevRaw = g_sealEndSt.prevRaw; auto& prevMasked = g_sealEndSt.prevMasked; auto& censusLines = g_sealEndSt.censusLines;
    auto& sid = g_sealEndSt.sid; auto& sourceSince = g_sealEndSt.sourceSince; auto& sourceCensus = g_sealEndSt.sourceCensus;
    auto& hitBorn = g_sealEndSt.hitBorn;
    if (poolOk) {
        for (auto a = appearance.begin(); a != appearance.end();) {
            if (!a->second.seen) a = appearance.erase(a); else ++a;
        }
        for (auto b = hitBorn.begin(); b != hitBorn.end();) { if (!current.count(b->first)) b = hitBorn.erase(b); else ++b; }  // TASK #147060
        if ((raw != prevRaw || masked != prevMasked) && censusLines < 64) {
            Log("SealHitPool core %X +%.3f raw=%d appearance=%d attack=%d seal=%d helper=%d body=%d", sid,
                now - sess, raw, masked, n, direct, helper, body);
            ++censusLines;
        }
        prevRaw = raw; prevMasked = masked;
        for (const auto& a : actorRaw) {
            auto prior = sourceCensus.find(a.first);
            if (prior == sourceCensus.end() || prior->second != a.second)
                Log("SealHitSource census core %X actor=%llX +%.3f raw=%d", sid,
                    (unsigned long long)a.first, now - sourceSince, a.second);
        }
        sourceCensus = actorRaw;
    }
}
void SealEndFiredScan(SealTickLocals& tl, double now, bool& poolOk) {
    auto& openObjs = tl.openObjs; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess; auto& sid = g_sealEndSt.sid;
    auto& firedSrc = g_sealEndSt.firedSrc; auto& firedKey = g_sealEndSt.firedKey; auto& firedSrcSaid = g_sealEndSt.firedSrcSaid;
    if (poolOk && !firedSrc.empty()) {
        std::set<uint64_t> openNow; for (const auto& h : openObjs) if (h.chain) openNow.insert(h.raw8);
        for (auto f = firedSrc.begin(); f != firedSrc.end();) {
            const auto fk = firedKey.find(f->first);
            const int in = ObjRegPresent(f->first, fk != firedKey.end() ? fk->second : 0);  // TASK #148163: object registry, not the actor table
            if (firedSrcSaid.insert(f->first).second)
                Log("SealFiredSrc core %X +%.3f entity %llX -> %llX fired a collider that can hit, registry %d (1 in, 0 gone, -1 unread)", sid,
                    now - sess, (unsigned long long)f->first, (unsigned long long)f->second, in);
            if (in == 0 && !openNow.count(f->first)) {
                Log("SealFiredSrc core %X +%.3f entity %llX left the object registry - its hits are over", sid, now - sess, (unsigned long long)f->first);
                f = firedSrc.erase(f); continue;
            }
            if (!openNow.count(f->first)) ++actorFiredOut[f->second];
            ++f;
        }
    }
}
void SealEndBurstOpen(SealTickLocals& tl, double now, bool& poolOk, bool newSource, int dataWindows, bool reopen, bool newCluster) {
    auto& n = tl.n; auto& masked = tl.masked; auto& fresh = tl.fresh; auto& current = tl.current; auto& freshActors = tl.freshActors;
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& previous = g_sealEndSt.previous; auto& lastNew = g_sealEndSt.lastNew; auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& sid = g_sealEndSt.sid; auto& sourceSince = g_sealEndSt.sourceSince; auto& lastOpen = g_sealEndSt.lastOpen;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder; auto& ownerLen = g_sealEndSt.ownerLen;
    if (reopen && now < lastNew + 0.150 && !newSource) Log("SealEndOnHit core %X: window re-opened %.3f s after the press inside the merge time - counted as burst %d (want %d, data windows %d)", sid, now - sess, bursts + 1, want, dataWindows);
    if (poolOk) {
        if (newCluster) clusterOwners.clear();
        for(const auto& a:freshActors) if(a.second>0) clusterOwners.insert(a.first);
    }
    if (poolOk) { if (fresh) lastNew = now; previous.swap(current); }
    if (newCluster) {
        ++bursts; lastOpen = now - sess;
        { auto me = freshActors.find(seal); lastBurstOwner = !seal || (me != freshActors.end() && me->second > 0) ? 2 : 1; }  // unbound seal = cannot prove helper-only
        if (ownerLen < 32) { ownerOrder[ownerLen++] = lastBurstOwner == 1 ? 'H' : 'S'; ownerOrder[ownerLen] = 0; }
        ScUseBurst(bursts, lastBurstOwner == 1 ? 'H' : 'S', now);  // TASK #146237
        for (const auto& a : freshActors) Log("SealHitSource core %X burst %d actor=%llX new=%d +%.3f", sid,
            bursts, (unsigned long long)a.first, a.second, now - sourceSince);
        Log("SealEndOnHit core %X burst %d opens (%d NEW objects, %d active, %d excluded) %.3f s after the press", sid,
            bursts, fresh, n, masked, now - sess);
        if (seal) {
            SdhQueue bq; SealQueueRead(seal, bq);
            // TASK #146620: the motion clock too (the game's end-of-move test compares the motion frame with row+0xEC, notes/move-end-146620.md);
            // the active clip slot is picked by the flag bytes +0x10D7 / +0x1183 / +0xBC0 before the default +0x290 / +0x320.
            uint64_t mo = 0; float mf = -1, me = -1, mr = -1, f1 = -1, e1 = -1, f2 = -1, e2 = -1, f3 = -1, e3 = -1; uint8_t s1 = 0, s2 = 0, s3 = 0;
            if (Rd(seal + 0x40, mo) && mo) {
                Rd(mo + 0x290, mf); Rd(mo + 0x320, me); Rd(mo + 0x324, mr);
                Rd(mo + 0x10D7, s1); Rd(mo + 0x1060, f1); Rd(mo + 0x10BC, e1);
                Rd(mo + 0x1183, s2); Rd(mo + 0x10F0, f2); Rd(mo + 0x116C, e2);
                Rd(mo + 0xBC0, s3); Rd(mo + 0xB38, f3); Rd(mo + 0xBA4, e3);
            }
            Log("SealBurstFrame core %X burst %d: seal act %X f%.1f | motion f%.1f end %.1f rate %.3f, slots 10D7=%u f%.1f/%.1f 1183=%u f%.1f/%.1f BC0=%u f%.1f/%.1f (TASK #146620)",
                sid, bursts, bq.act, bq.frame, mf, me, mr, s1, f1, e1, s2, f2, e2, s3, f3, e3);
        }
    }
}
// SealEndHelperBurst helpers (split #162824)
static __forceinline void SealHelperThrownMark(bool newCluster, std::map<uint64_t, int>& freshActors) {
    auto& seal = g_sealEndSt.seal;
    auto& thrownHit = g_sealEndSt.thrownHit;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& srcAt = g_sealEndSt.srcAt;
    if (newCluster)
        for (const auto& a : freshActors) if (a.second > 0 && a.first != seal && a.first != g_fh4.owner) {
            const auto hs = srcAt.find(a.first);
            if (hs != srcAt.end() && boundAt > 0 && hs->second > boundAt) thrownHit.insert(a.first);
        }
}
static __forceinline void SealHelperExitScan(bool liveEnd, double now, bool newCluster, std::map<uint64_t, int>& freshActors, const bool helperLast, const bool helpersOut, const bool helperCountOk) {
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    auto& srcAt = g_sealEndSt.srcAt;
    auto& helperSess = g_sealEndSt.helperSess;
    auto& helperOpen = g_sealEndSt.helperOpen;
    auto& helpers = g_sealEndSt.helpers;
    if (!liveEnd && newCluster && seal && g_exitOnHelperMs.load() >= 0 && helperLast && helperCountOk)
        for (const auto& a : freshActors) if (a.second > 0 && a.first != seal && a.first != g_fh4.owner) {
            // TASK #137052 (human #137047, replaces the 100 ms rule of #136981): the form is the WHOLE set the summon spawns. Every actor
            // the game spawned for this press before the form began (bound seal) is part of the yokai's body (Sukuna CF875 = CF875 + 42FB
            // + 730D7, spawned 10 ms apart, bound 0.4 s later); only an actor spawned after that, by the yokai's attack (Kasha's cart,
            // 1.3 s in), is a thrown helper. A body part's hit never ends the form: its bursts count with the seal's toward the core's
            // hit count, so the form lasts until the whole set's last hit (the player escaped the form when part 42FB hit first).
            { const auto hs = srcAt.find(a.first);
              if (hs == srcAt.end() || hs->second <= boundAt) {
                  auto& bodyLogSess = g_sealEndSt.bodyLogSess;
                  if (bodyLogSess != sess) { bodyLogSess = sess; Log("SealExitOnHelper core %X: burst %d source %llX is a body part (spawned %.3f s before the form began) - no helper exit, the form waits for the whole set", sid, bursts, (unsigned long long)a.first, hs == srcAt.end() ? 0.0 : boundAt - hs->second); }
                  continue; } }
            helpers.insert(a.first);
            if (helperSess != sess) {
                helperSess = sess; helperOpen = now - sess;
                Log("SealExitOnHelper core %X: burst %d comes from helper %llX (not the seal %llX) %.3f s after the press - form ends in %d ms, helper stays visible%s",
                    sid, bursts, (unsigned long long)a.first, (unsigned long long)seal, helperOpen, g_exitOnHelperMs.load(),
                    helpersOut && !(want <= 0 || bursts >= want) ? " (every thrown helper is out, TASK #146170)" : "");
            }
        }
}
void SealEndHelperBurst(SealTickLocals& tl, bool liveEnd, double now, bool newCluster) {
    auto& freshActors = tl.freshActors; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want; auto& sid = g_sealEndSt.sid;
    auto& ownerOrder = g_sealEndSt.ownerOrder; auto& thrownHit = g_sealEndSt.thrownHit; auto& helperSpawns = g_sealEndSt.helperSpawns;
    // human #107991: first burst from a helper actor (not the seal) -> end the form SealExitOnHelperMs later, helper left visible
    // #108105/#108189 guard (universal, no core ids): the helper must own the core's LAST burst, learned per core from one natural form
    // ([SealHelperLastA5], see SealHelperLastLearn). 5129B's last burst is the seal's -> 0, never cut; Kasha's is the cart's -> 1.
    auto& helperSess = g_sealEndSt.helperSess; auto& sealHitSess = g_sealEndSt.sealHitSess;
    auto& helpers = g_sealEndSt.helpers;
    if (helperSess != sess) helpers.clear();
    if (newCluster && seal) { auto me = freshActors.find(seal); if (me != freshActors.end() && me->second > 0) sealHitSess = sess; }
    // #108189: the learned flag decides - only a core seen in a full natural form with a helper-only last burst (an unknown or a learned
    // count alone is not enough), and only while the seal itself has not hit this form.
    const bool helperLast = sealHitSess != sess && seal && sid && SealHelperLastCached(sid) == 1;
    // TASK #140119 (Biwa Boku-boku DCDAB: learned 3, helper exit fired at burst 1 of 5): a helper burst ends the form only once the
    // count is reached (or no count is known); an earlier helper burst is not the last hitbox, so the form keeps playing.
    // TASK #146170: a burst actor spawned after the form began (not the seal, not the player) is a thrown helper; count the distinct ones.
    SealHelperThrownMark(newCluster, freshActors);
    // TASK #146170 (human #145059/#146168): the count guard waits only for hitboxes the form has not thrown yet. Once the learned number of
    // thrown helpers is out, their later bursts need no form (Kasha's cart hits 4 times on its own): the form ends after the throw.
    const bool helpersOut = helperSpawns > 0 && (int)thrownHit.size() >= helperSpawns;
    const bool helperCountOk = want <= 0 || bursts >= want || helpersOut;
    // the core's whole count was seen this form (every burst so far from helpers): learn how many helpers it throws
    if (newCluster && seal && sid && want > 0 && bursts >= want && sealHitSess != sess) SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "count reached");
    SealHelperExitScan(liveEnd, now, newCluster, freshActors, helperLast, helpersOut, helperCountOk);
}
void SealEndCloseEdge(SealTickLocals& tl, bool natural, double now, bool atOpen, bool& fire) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open; auto& countedOpen = g_sealEndSt.countedOpen; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    if (n) { open = true; countedOpen = true; }
    if (!n && open) {
        open = false;
        if (countedOpen) {
            Log("SealEndOnHit core %X burst %d closes %.3f s after the press (want %d)", sid, bursts, now - sess, want);
            lastClose = now - sess;
            fire = !atOpen && !natural && seal && want && bursts >= want;
        }
        countedOpen = false;
    } else if (!atOpen && !natural && !n && !open && seal && want && bursts >= want) fire = true;  // every burst was over before the seal got bound
}
void SealEndAfterHitUndo(SealTickLocals& tl, double now) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& sid = g_sealEndSt.sid;
    // human #143437: the last hit is over and the form is still up: speed its animation until it turns back (every core, same rule)
    // regression #143512: a burst that opens after the latch (the count was short) puts the form back to its own speed at once and
    // re-arms the latch, so the speed-up starts again after the real last hit. human #143684: the game-data-only gate (sdh.fromData) left
    // every core whose count is learned (data 0) without the speed-up. human #145066 (first use worse than the second, 9 cores + Kasha):
    // 7e78b059 also required a full-speed duration of the core in g_sealDurs, which is memory only (per launch) and nothing reads its value
    // (SdhLowConfExitMs returns -1), so the first use of every learned-count core after each launch played to the yokai's own end
    // (survey 11-28: 1361D use 1 seal-despawn 3.1 s, use 2 sped at hit 0.95 s), and a core whose full form ends by another exit than the
    // idle fallback / own despawn (8D11D SealExitZero, CA2E9) never got one and never sped up. A count (data or learned) latches on the
    // first use; a burst that opens after the latch puts the form back to its own speed and re-arms (#143512), as on later uses.
    // TASK #145336: the undo needs a NEW burst after the latch, not any active hit object: a last hit whose object stays out (latched
    // once thrown) is still active, and 'n' undid the speed-up on the same tick it started (live 12:55, 9B2ED re-latched every tick).
    auto& afterHitBursts = g_sealEndSt.afterHitBursts;
    if (n && bursts > afterHitBursts && g_afterHitSeal.load() == seal && seal && g_afterHitSess.load() == sess) {
        g_afterHitSeal.store(0); g_afterHitSess.store(-1);
        Log("FormAfterHit core %X: burst %d opened after the speed-up - back to form speed, waits for the next last hit t=%.3f", sid, bursts, now);
    }
}
void SealEndFiredCanHit(SealTickLocals& tl, double now, int& firedCanHit) {
    auto& actorFiredLive = tl.actorFiredLive; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid; auto& srcAt = g_sealEndSt.srcAt;
    // TASK #147909 (pc2 FAIL #147450: 493B 4 of 9 bursts, 2B9A8 1 of 16, 9B2ED 2 of 3): the x5 sped the yokai's animation while the
    // projectile / effect objects it fired could still hit, so the form turned back before those objects made the attack's later hits.
    // The speed-up waits until no fired object of the seal or of a body part (thrown helpers excluded, as in the live end) can still hit,
    // and a running speed-up goes back to form speed when one can (re-armed by the rule below once they are spent). Every core, no rows.
    for (const auto* fm : {&actorFiredLive, &actorFiredOut}) for (const auto& f : *fm) {  // TASK #147986: entities still out fire again
        if (f.second <= 0 || !f.first || f.first == g_fh4.owner) continue;
        if (f.first != seal) { const auto at = srcAt.find(f.first); if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue; }
        firedCanHit += f.second;
    }
    if (firedCanHit > 0 && seal && g_afterHitSeal.load() == seal && g_afterHitSess.load() == sess) {
        g_afterHitSeal.store(0); g_afterHitSess.store(-1);
        Log("FormAfterHit core %X: %d fired projectile/effect objects can still hit - back to form speed until they are spent t=%.3f", sid, firedCanHit, now);
    }
}
void SealEndAfterHitStart(bool liveEnd, double now, int& firedCanHit, bool lastThrown) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant; auto& sdh = g_sealEndSt.sdh; auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose; auto& lastOpen = g_sealEndSt.lastOpen; auto& afterHitBursts = g_sealEndSt.afterHitBursts;
    const int ahWant = liveEnd ? speedWant : want;  // human #146609: speed only, the count never ends a live-end form
    if (seal && ahWant > 0 && bursts >= ahWant && lastThrown && !firedCanHit && g_afterHitMul.load() > 1.f && g_fh4.owner && seal == g_fh4.seal &&
        g_afterHitSess.load() != sess) {
        ScUseAfterHit(now);  // TASK #146237
        g_afterHitT0.store(now); g_afterHitFormT.store(g_fh4.started); g_afterHitSess.store(sess); g_afterHitSpedSess.store(sess); g_afterHitSeal.store(seal); afterHitBursts = bursts;
        if (open) Log("FormAfterHit core %X: hit %d/%d thrown at %.3f s, its hit object stays out (%s count) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f",
                      sid, bursts, ahWant, lastOpen, sdh.fromData ? "data" : "learned", (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
        else Log("FormAfterHit core %X: hit %d/%d closed at %.3f s (%s count) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f", sid, bursts, ahWant, lastClose, sdh.fromData ? "data" : "learned, any use #145066",
            (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
    }
}
void SealEndLastHitGrace(SealTickLocals& tl, bool natural, double now, bool idleOnly, bool atOpen, bool& fire) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& lastClose = g_sealEndSt.lastClose;
    // human #61113/#61119/#61124: one rule for every core - end a fixed SealLastHitGraceMs after THIS form's real last hit close
    // (last = the core's hit count, counted live per form); the learned [SealLastHit] time is only used before the count is known
    if (!atOpen && natural && !idleOnly && !n && !open && want && bursts >= want && lastClose > 0 && (now - sess) >= lastClose + g_lastHitGraceMs.load() / 1000.0) {
        fire = true;
        auto& overLogged2 = g_sealEndSt.overLogged2;
        if (overLogged2 != sess) { overLogged2 = sess; Log("SealCover: core %X last hit over (hit %d/%d closed at %.3f s) - ending the form %.3f s after the press (+%d ms)", sid, bursts, want, lastClose, now - sess, (int)((now - sess - lastClose) * 1000.0)); }
    }
}
void SealEndHoldLowConf(double now, int endPct, int endDur, int boundMs, int endAtMs, bool& endHold, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& sdh = g_sealEndSt.sdh;
    auto& sid = g_sealEndSt.sid;
    // TASK #135613: the hit-N exit of a low-confidence count is held (the helper exit, idle edge and FormMaxSec below are not)
    if (fire && endHold) {
        fire = false;
        auto& holdLogged = g_sealEndSt.holdLogged;
        if (holdLogged != sess) {
            holdLogged = sess;
            if (endAtMs < 0) Log("SealExitEndPct core %X: hit %d/%d at %.3f s but the count is not certain (data %d, learned %d) and no attack duration is known yet - the form ends on the yokai's own end (idle edge / despawn)",
                                 sid, bursts, want, now - sess, sdh.sealData, sdh.learned);
            else Log("SealExitEndPct core %X: hit %d/%d at %.3f s, count not certain (data %d, learned %d) - exit held until %.3f s (bind +%.3f + %d%% of %d ms attack)",
                     sid, bursts, want, now - sess, sdh.sealData, sdh.learned, endAtMs / 1000.0, boundMs / 1000.0, endPct, endDur);
        }
    }
}
void SealEndAfterShot(double now, bool idleOnly, bool frameRule, bool lowConf, bool noHitSource, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& lastClose = g_sealEndSt.lastClose;
    // TASK #136113: the last projectile is already out. Turn back after SealExitAfterShotMs instead of waiting out the idle.
    // Does not delay a certain-count exit that already fired. -1 leaves the EndPct / idle hold as it is.
    const int afterShotMs = g_exitAfterShotMs.load();
    const bool afterShotTime = afterShotMs >= 0 && !idleOnly && !frameRule && seal && want > 0 && bursts >= want && !open && lastClose > 0 &&  // TASK #140119
                               (now - sess) >= lastClose + afterShotMs / 1000.0;
    // TASK #136328: a count that is not certain may be short (early escape between two bursts); see SdhAfterShotOk.
    const int closeFromBindMs = (int)((lastClose - (boundAt - sess)) * 1000.0), lastHitMs = lowConf ? g_sealLastHit.At(sid, g_sealMul.load()) : 0;
    const bool afterShotDue = afterShotTime && SdhAfterShotOk(!lowConf, bursts, want, shapeOk ? SdhMinBursts(shape) : 0, closeFromBindMs, lastHitMs, 150, noHitSource);
    if (afterShotTime && !afterShotDue) {
        auto& heldLogged = g_sealEndSt.heldLogged;
        if (heldLogged != sess) {
            heldLogged = sess;
            Log("SealExitAfterShot core %X: hit %d/%d closed at %.3f s but the count is not certain (data min %d, full-form last hit %d ms, this close %d ms after bind) - no early turn back, the hold decides",
                sid, bursts, want, lastClose, shapeOk ? SdhMinBursts(shape) : 0, lastHitMs, closeFromBindMs);
        }
    }
    if (afterShotDue) {
        fire = true;
        auto& shotLogged = g_sealEndSt.shotLogged;
        if (shotLogged != sess) {
            shotLogged = sess;
            Log("SealExitAfterShot core %X: last hit %d/%d closed at %.3f s, turning back after %d ms (%.3f s after the press)",
                sid, bursts, want, lastClose, afterShotMs, now - sess);
        }
    }
}
void SealEndZeroMap(SealTickLocals& tl, double now, bool idleOnly, bool& fire, bool minHeld) {
    auto& freshActors = tl.freshActors; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& sid = g_sealEndSt.sid;
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;
    auto& zeroSess = g_sealEndSt.zeroSess; auto& zeroSeen = g_sealEndSt.zeroSeen; auto& zeroHit = g_sealEndSt.zeroHit; auto& zeroWhy = g_sealEndSt.zeroWhy;
    // TASK #141883: the map the proof uses. It is the bind map until the seal is live in an action that map does not name (the finish
    // link is not the chain the seal plays: CA2E9 C56 cut -> plays C57; 16127 C80 -> C81 -> C82); then it is rebuilt from that live action.
    auto& zmap = g_sealEndSt.zmap; auto& zmapOk = g_sealEndSt.zmapOk; auto& zmapLive = g_sealEndSt.zmapLive; auto& zPassed = g_sealEndSt.zPassed; auto& zmapTried = g_sealEndSt.zmapTried;
    auto& zFullMin = g_sealEndSt.zFullMin; auto& zFullMax = g_sealEndSt.zFullMax; auto& zFullSid = g_sealEndSt.zFullSid; auto& zAgreeSaid = g_sealEndSt.zAgreeSaid;
    if (zeroSess != sess) { zeroSess = sess; zeroSeen = false; zeroHit.clear(); zeroWhy = -1; zmapLive = false; zPassed = false; zmapTried = 0xFFFFFFFF;
                            zFullSid = 0; zAgreeSaid = false; }
    if (sid && sid != zFullSid) { zFullSid = sid; zFullMin = SealFullLowFor(sid); zFullMax = SealFullMaxFor(sid); }  // TASK #142146: once per form and core
    for (const auto& a : freshActors) if (a.second > 0) zeroHit.insert(a.first);
    if (g_exitZero.load() > 0 && !idleOnly && seal && (!fire || minHeld)) {
        SieSample zs; SieRead(seal, zs);
        if (!zmapLive) { zmap = shape; zmapOk = shapeOk; }
        if (zs.act != zmapTried && SdhNeedsRemap(zmapOk, zmap, zs.act)) {
            zmapTried = zs.act;
            char zd[320]; SealDataHits(seal, sid, zd, sizeof zd);
            if (g_sdhLastReadOk && g_sdhLastRead.chain > 0 && g_sdhLastRead.ids[0] == zs.act) {
                zmap = g_sdhLastRead; zmapOk = zmapLive = true; zeroSeen = false;
                Log("SealExitZero core %X: seal plays act %X, not in the mapped chain - map rebuilt from it: %s t=%.3f", sid, zs.act, zd, now - sess);
            } else Log("SealExitZero core %X: seal plays act %X, not in the mapped chain - rebuild failed (%s) t=%.3f", sid, zs.act, zd, now - sess);
        }
        if (zmapOk) for (int i = 0; i < zmap.chain && i <= zmap.srcIdx; ++i)
            if (zs.act == zmap.ids[i] && (zmap.perAct[i] > 0 || i == zmap.srcIdx)) zPassed = true;
        if (zmapOk && zmap.srcIdx >= 0 && zs.act == zmap.ids[zmap.srcIdx]) zeroSeen = true;
    }
}
void SealEndIdleFallback(SealTickLocals& tl, double now, bool idleFire, bool& poolOk, bool& fire) {
    auto& n = tl.n; auto& actorFiredLive = tl.actorFiredLive; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& open = g_sealEndSt.open;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& lastClose = g_sealEndSt.lastClose; auto& srcAt = g_sealEndSt.srcAt;
    auto& nativeLearnSess = g_sealEndSt.nativeLearnSess;
    // Default hit fallback needs a real observed hit and a readable, empty attack pool.
    // An idle edge alone can precede a helper attack; never truncate active attack windows.
    const bool terminalFallback = g_sieMode.load() > 0 ||
        (g_ghostOn.load() > 0 && g_coverOn.load() > 0 && poolOk && bursts > 0 && !n && !open && lastClose > 0);
    // TASK #147986 (pc2 #147986: 2B9A8 ended at 7-8 of 16 bursts on 'act->idle' while 5 fired objects of the seal could still hit; the
    // ghost exit despawned them): the seal's idle edge ends its OWN state, not the projectiles it fired. The edge waits until no fired
    // collider of the seal / a non-thrown body part can hit and no fired entity of theirs is still out. FormMaxSec still caps the form.
    int firedHold = 0;
    if (seal && poolOk) {
        auto add = [&](uint64_t a) {
            const auto l = actorFiredLive.find(a); if (l != actorFiredLive.end()) firedHold += l->second;
            const auto o = actorFiredOut.find(a); if (o != actorFiredOut.end()) firedHold += o->second; };
        add(seal);
        for (const uint64_t actor : sources) {
            if (!actor || actor == seal || actor == g_fh4.owner) continue;
            const auto at = srcAt.find(actor);
            if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue;  // thrown helper: outlives the form
            add(actor);
        }
    }
    auto& idleHeldSess = g_sealEndSt.idleHeldSess;
    if (idleFire && terminalFallback && !fire && firedHold > 0 && idleHeldSess != sess) {
        idleHeldSess = sess;
        Log("SealIdleEnd core %X: idle edge %.3f s after the press held - %d fired projectile/effect objects can still hit (%d bursts)", sid, now - sess,
            firedHold, bursts);
    }
    if (idleFire && terminalFallback && !fire && firedHold <= 0) {
        // TASK #145111: a native idle edge was learned above (native idle learn), on every end path; a predicted motion end (loop/hold)
        // still gives the duration and last-hit time here, as before
        if (nativeLearnSess != sess && censusComplete && sid && boundAt > 0 && SealTimingIdentityMatches(seal, sid) && g_afterHitSpedSess.load() != sess) {  // regression #143747, human #143437
            const int ms = (int)((now - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
            Log("SealExitEndPct core %X: attack duration %d ms (bind -> idle edge, x1 %d ms, was %d)", sid, ms, g_sealDurs.Note(sid, ms, g_sealMul.load()), was);
        }
        if (nativeLearnSess != sess && censusComplete && sid && boundAt > 0 && SealTimingIdentityMatches(seal, sid) && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "idle edge");  // TASK #136328
        fire = true;
        Log("SealIdleEnd seal=%llX core %X: attack over (%s) %.3f s after the press, %d hit bursts this form - ending the form", (unsigned long long)seal, sid,
            g_sieWhy, now - sess, bursts);
    }
}
void SealEndCapSmoke(bool natural, double now, bool idleOnly, bool atOpen, bool& endHold, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& earlySess = g_sealEndSt.earlySess; auto& earlyN = g_sealEndSt.earlyN;
    auto& capLogged = g_sealEndSt.capLogged;  // human #58729: some cores (A9F39) keep their yokai out with an open burst - never hold the player past FormMaxSec
    if (!fire && seal && g_formMaxSec.load() > 0 && now - sess >= g_formMaxSec.load()) {
        fire = true;
        if (capLogged != sess) { capLogged = sess; Log("SealEndOnHit core %X: form cap %d s reached (burst %d %s, want %d) - ending the form", sid, g_formMaxSec.load(), bursts, open ? "open" : "closed", want); }
    }
    if (!atOpen && !natural && !idleOnly && !endHold && earlySess != sess && g_ghostOn.load() > 0 && g_coverOn.load() > 0 && seal && want && SealExitCore(sid) &&
        ((open && bursts >= want) || fire || (g_exitSmokeAtMs.load() > 0 && now - sess >= g_exitSmokeAtMs.load() / 1000.0))) {
        earlySess = sess;
        earlyN = SealExitReplayQueue(seal, FkPlayer());
        Log("SealCover: exit smoke early %.3f s after the press (burst %d/%d %s), %d effects", now - sess, bursts, want, open ? "open" : "closed", earlyN);
    }
}
void SealEndOnHitTick() {
    SealTailHitTick();  // independent of the visible form, including subsequent forms
    const bool natural = !g_sehMode.load();
    if (natural && (g_ghostOn.load() <= 0 || g_coverOn.load() <= 0)) return;
    SmokeFreezeTick();
    SealExitReplayTick();
    FxMuteTick();
    auto& sxfSeal = g_sealEndSt.sxfSeal;
    auto& sxfAt = g_sealEndSt.sxfAt;
    // Session = one FormHide=4 form (from the press, before the seal exists): A2ACB is bound from its spawn hit only ~0.3 s after it spawns and
    // its first burst can already be over by then (ally #57014 run 3), so bursts are counted from the press for the seal and every actor
    // spawned (65A8A8) since, and the bound seal only picks the core's burst count.
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    // human #146609 ('I want the speed up applying for sure'): with the live end on, want is 0 (no count ends the form), but a core whose
    // live state cannot prove its end (untimed hit row, open-ended last source: Yasha 5B402 C54 f65534, 2B9A8, 9B2ED, B0A08 on 11-28) only
    // ended at its idle edge with no speed-up. speedWant keeps the data/learned count for FormAfterHitSpeed only; it never ends a form.
    // TASK #146322: the bound seal's per-action table (SdhLiveDone)
    const bool liveEnd = g_sealLiveEnd.load() > 0;
    auto& sdh = g_sealEndSt.sdh;  // TASK #135148/#135408: wanted burst count from game data (seal + every helper actor, pre-bind ones included)
    auto& open = g_sealEndSt.open; auto& fired = g_sealEndSt.fired;
    auto& lastNew = g_sealEndSt.lastNew;
    auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;  // #82033: classify only by time since bind, never by action
    auto& sid = g_sealEndSt.sid;
    auto& sourceSince = g_sealEndSt.sourceSince;
    auto& pool = g_sealEndSt.pool;
    // human #58173: exit smoke while the yokai still attacks
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;  // TASK #135803: the seal's own action data at bind
    auto& lastClose = g_sealEndSt.lastClose;  // human #60327: latest burst close this form (s after the press)
    auto& lastOpen = g_sealEndSt.lastOpen; auto& exitOpen = g_sealEndSt.exitOpen;  // actual observed open, including opens before the seal is bound
    // #108189: 0 no burst, 1 last burst from helper actors only, 2 the seal took part
    // TASK #146170: thrown helpers that opened a burst this form; learned helper count  // #108262: burst owners this form, S = seal took part, H = helper only
    // #135408: fold one helper actor's own loaded action data into the wanted count, once per actor, only after the seal is bound.
    // TASK #140119: frame exit state (SdhEndFrameOf): seal seen in the last-burst action, left it before the frame (count fallback), reach time
    auto& efMissed = g_sealEndSt.efMissed;
    const bool on = g_fh4.owner != 0;  // not g_fh4.started: it is reset when the seal gets captured
    if (on && g_nativeExitPending) return;
    SealEndSessionEdge(on);
    if (sxfSeal && Now() >= sxfAt) {
        const uint64_t sx = sxfSeal; sxfSeal = 0;
        const int ok = SealQueueDespawn(sx);
        Log("SealExitFx: seal %llX despawn queued under the exit fx ok=%d t=%.3f", (unsigned long long)sx, ok, Now());
    }
    if (!sess || fired) return;
    const double now = Now();
    if (SealEndBind(now, liveEnd)) return;
    if (seal && (g_fh4.seal != seal || !SealTimingIdentityMatches(seal, sid))) {
        censusComplete = false;
        return; // reused/promoted actor cannot donate bursts or learning to this session
    }
    // TASK #136981: spawn time of every source actor this press (the seal too), to tell body parts from thrown helpers below.
    auto& srcAt = g_sealEndSt.srcAt; auto& srcAtSess = g_sealEndSt.srcAtSess;
    if (srcAtSess != sess) { srcAt.clear(); srcAtSess = sess; }
    SealEndNoteSources(now);
    const bool idleOnly = g_sieMode.load() == 1;  // human #61026: SealIdleEnd=1 - the idle edge is the only end rule (no hit timings)
    const int exitAtLastHitMs = g_exitAtLastHitMs.load();
    // Opening a hit must never route to despawn: only enable this early rule with ghost exit available.
    const bool atOpen = exitAtLastHitMs != -9999 && g_ghostOn.load() > 0;
    // TASK #140119: a data-mapped form ends when the seal's action frame reaches the start of its last hit window, not on the live burst
    // count (it flips by one between uses of the same core when a window closes and reopens inside one tick). The count path stays for
    // every other form, and takes over if the seal leaves the last-burst action before that frame. Read every tick (helpers can join).
    const int efFrame = !liveEnd && g_sealEndFrame.load() > 0 && atOpen && !idleOnly && seal && !efMissed ? SdhEndFrameOf(shapeOk, shape, sdh) : -1;
    bool frameDue = false;
    SealEndFrameState(now, exitAtLastHitMs, efFrame, frameDue);
    const bool frameRule = efFrame >= 0 && !efMissed;
    // TASK #135613: a count that is not a certain data count (sdh.fromData) is low-confidence: its hit-N exit waits for
    // max(hit exit, bind + SealExitEndPct % of the core's attack duration); no duration known yet -> only the live end (idle / despawn).
    const int endPct = g_exitEndPct.load();
    const bool lowConf = endPct > 0 && seal && want > 0 && !sdh.fromData;
    const int endDur = lowConf ? g_sealDurs.At(sid, g_sealMul.load()) : 0;
    const int nowMs = (int)((now - sess) * 1000.0), boundMs = (int)((boundAt - sess) * 1000.0);
    // TASK #138494: 3B1AB has no hit source, so the learned want (1) and the first full form's duration must not
    // release EndPct at 80% on the next press (live 14:03 cut at 1.907 s, idle was 2.375 s). Hold for the yokai's own end.
    const bool noHitSource = shapeOk && SdhNoHitSource(shape);
    const int endAtMs = lowConf ? SdhLowConfExitMs(shapeOk, shape, endPct, nowMs, boundMs, endDur) : nowMs;
    bool endHold = lowConf && (endAtMs < 0 || nowMs < endAtMs);
    SealEndSettle(now, nowMs, endAtMs, endHold);
    const bool idleFire = seal && g_sieFireSeal == seal && (!atOpen || !want || idleOnly || bursts < want || lowConf || frameRule);  // TASK #140119
    SealEndEarlySmoke(natural, now, idleOnly, atOpen, endHold);
    bool poolOk = ReadColliderPool(pool);
    if (!poolOk) censusComplete = false;
    if (!poolOk && !idleFire) return;
    SealTickLocals tl;
    auto& n = tl.n; auto& fresh = tl.fresh;
    auto& freshActors = tl.freshActors;
    SealEndCensusReset(tl, poolOk);
    const bool bindWindow = !seal || now <= boundAt + 0.200;
    const bool atkOnly = g_sehAtk.load() > 0;
    // A2ACB can open an appearance collider at +.274 after spawn, beyond bind's .2s window.
    double born = -100;
    if (g_hitSourceSnapshot == sourceSince) for (const auto& entry : g_pressHitSources)
        if (entry.at >= sourceSince && (born < 0 || entry.at < born)) born = entry.at;
    for (int k = 0; k < 8; ++k)
        if (g_sehKid[k] && g_sehKidT[k] >= sourceSince && (born < 0 || g_sehKidT[k] < born)) born = g_sehKidT[k];
    const bool spawnWindow = born >= sourceSince && now <= born + 0.400;
    SealEndPoolScan(tl, now, poolOk, bindWindow, spawnWindow, atkOnly);
    SealEndCensusLog(tl, now, poolOk);
    SealEndFiredScan(tl, now, poolOk);
    // #82179: new eligible objects start a cluster even while earlier attacks remain open.
    // Same-source opens within 150 ms merge; a new attack owner starts a distinct cluster.
    const bool newSource = std::any_of(freshActors.begin(),freshActors.end(),[&](const auto& a){return a.second>0 && !clusterOwners.count(a.first);});
    // TASK #139948 (45FF/3A6A2 data 2, E631/72FA data 4): a hit window that opens again after it fully closed is the game's next
    // window even inside the 150 ms same-source merge; only while the count still expects more, so it can never pass the count.
    // TASK #141682: "expects more" = the CERTAIN game-data window count (seal + joined helpers), never the learned count alone. A learned
    // count can be above the data (5129B Ibaraki: data 1 window, learned 2-3: its 2nd hit is the seal after a helper whose objects split
    // 117 ms apart, #82280), so splitting that merge on the learned count counted the helper twice and ended the form before the real hit.
    const int dataWindows = sdh.fromData ? sdh.sealData + sdh.helperData : 0;
    const bool reopen = poolOk && fresh && !open && bursts > 0 && want > bursts && dataWindows > bursts;
    const bool newCluster = poolOk && fresh && (now >= lastNew + 0.150 || newSource || reopen);
    SealEndBurstOpen(tl, now, poolOk, newSource, dataWindows, reopen, newCluster);
    SealEndHelperBurst(tl, liveEnd, now, newCluster);
    auto& helperSess = g_sealEndSt.helperSess; auto& helperOpen = g_sealEndSt.helperOpen;
    const bool helperDue = seal && helperSess == sess && helperOpen >= 0 && g_ghostOn.load() > 0 && g_exitOnHelperMs.load() >= 0 &&
                           now - sess >= helperOpen + g_exitOnHelperMs.load() / 1000.0;
    bool fire = false;
    SealEndCloseEdge(tl, natural, now, atOpen, fire);
    SealEndAfterHitUndo(tl, now);
    int firedCanHit = 0;
    SealEndFiredCanHit(tl, now, firedCanHit);
    // TASK #145336 (human #145059 "people de transform after throwing the final hitbox whatever it is"; survey 11-28 11:54, 7 of 13 cores:
    // 9B2ED, 78A8D, 2B9A8, 78F80, 4084E: 0 closes; ADC1B, BEF02: only earlier bursts close): their last hit object stays in the collision pool
    // until the yokai goes idle, so 'the last hit closes' never came and the speed-up never started on any use. The last hit is thrown once
    // burst 'want' is complete: it closed, or no new hit object joined it for the burst merge time (the same 150 ms that splits bursts above).
    // A later burst still puts the form back to its own speed and re-arms (#143512). Same rule for every core.
    const bool lastThrown = (!open && lastClose > 0) || (open && poolOk && lastOpen >= 0 && now >= lastNew + 0.150);
    SealEndAfterHitStart(liveEnd, now, firedCanHit, lastThrown);
    SealEndLastHitGrace(tl, natural, now, idleOnly, atOpen, fire);
    // Negative offsets cannot predict a future live open: their deadline is already due when it is first observed.
    if (atOpen && seal && want > 0 && bursts >= want && exitOpen < 0) exitOpen = lastOpen;
    const bool openDue = atOpen && seal && want > 0 && bursts >= want && exitOpen >= 0 && !frameRule &&  // TASK #140119: frame rule owns the exit
                         now - sess >= exitOpen + exitAtLastHitMs / 1000.0;
    if (openDue) fire = true;
    if (frameDue) fire = true;  // TASK #140119
    SealEndHoldLowConf(now, endPct, endDur, boundMs, endAtMs, endHold, fire);
    SealEndAfterShot(now, idleOnly, frameRule, lowConf, noHitSource, fire);
    // TASK #141441 (human #141298/#141299): 0 ms turn-back for every core, read from game state, no per-core rows or timers.
    // The form ends on the tick where (1) the seal's own action data has nothing left to let out (SdhSealSourcesDone: in the chain's last
    // source action past its last hitbox end / spawn frame, chain fully mapped), (2) no hit collider of the press is open (seal + every
    // source actor, the pool census above), and (3) every thrown actor (spawned after the bind) and every body part that hit this form is
    // gone from the actor table (its projectile is over). This also releases the EndPct / idle hold of a count that is not certain: the
    // hold waited for the yokai's idle edge, the recovery time after its last hit. Needs a real hit this form; SealEndMinMs still applies.
    bool zeroFire = false;
    // TASK #141883: a frame / hit exit that SealEndMinMs holds back (30744, D839B, BE8D9: every 1-hit core turned back at 0.70 s, 370 ms
    // after its hitbox closed) must not stop the 0 ms proof from being checked: before, '!fire' skipped it on every held tick.
    const bool minHeld = fire && now - sess < g_sealEndMinMs.load() / 1000.0;
    SealEndZeroMap(tl, now, idleOnly, fire, minHeld);
    SealEndZeroRule(now, liveEnd, idleOnly, lowConf, poolOk, n, minHeld, fire, zeroFire);
    // TASK #146322 (human #146279/#146317): the form ends from the seal's live state, no hit count and nothing learned (SdhLiveDone,
    // seal_data_hits.h): the seal is past the last hit source frame of the action it plays, nothing is reserved / cached / overlaid, and no
    // transition that can still fire (mid-move window not behind the frame, end-of-move pick, finish link) leads to an action that can hit.
    // Its own hit objects must be closed, and so must those of every body part that hit this form. Thrown helpers (spawned after the bind,
    // Kasha's cart) need nothing: their spawn frame is a source frame, so they are out once the seal is past it, and they stay visible.
    // TASK #147156 / #147337: a fired projectile / effect object blocks only while its row can still hit (actorFiredLive); one with no hit
    // left (no damage, hit cap reached, no hit record, not an attack shape) outlives the form like a thrown helper (actorFired).
    SealEndLiveEnd(tl, now, liveEnd, idleOnly, poolOk, firedCanHit, lastThrown, fire, zeroFire);
    // TASK #145111 (human #145066/#145106, first try slower than the second): the game's own idle edge (act->idle 0x1) is the attack's
    // end on EVERY exit path, so it teaches this core's hit count once per form right here. Before, the count was learned only inside the
    // idle fallback below: skipped when SealExitZero/last-hit had already fired that tick (ADC1B Demon of Pride, 9 bursts, never learned)
    // The count still needs every window closed and an empty pool here (an idle signal over open colliders is no completion evidence,
    // #81956); a core whose last hitbox is still open at the idle edge (9B2ED Koroka, 78F80 Waira, BEF02 Hiruko, 4084E Lesser Umi-bozu:
    // 0 learned on use 2) learns from SealTailHits at the seal's own despawn instead (TASK #145111 there).
    // 13-core run 11-28 10:35 am EST (sc-survey-firsttry3-145066): want=0 on both uses for those cores.
    SealEndNativeLearn(now, poolOk, n, fire);
    if (helperDue && !fire) { fire = true; Log("SealExitOnHelper core %X: ending the form %.3f s after the press (burst %d)", sid, now - sess, bursts); }
    // human #58806: core 30744 has colliders at bind (1 learned burst) and ended 0.05 s in; no form ends on hits before SealEndMinMs
    // TASK #141441: a SealExitZero end is proven by the seal's own action frame (past its last hitbox / spawn), not by a bind-time collider
    if (fire && !zeroFire && now - sess < g_sealEndMinMs.load() / 1000.0) fire = false;
    if (idleOnly) fire = false;  // SealIdleEnd=1: hit ends off (the bursts are still counted and learned)
    SealEndIdleFallback(tl, now, idleFire, poolOk, fire);
    SealEndCapSmoke(natural, now, idleOnly, atOpen, endHold, fire);
    if (!fire) return;
    SealEndFire(now, idleOnly, exitAtLastHitMs, frameDue, atkOnly, helperDue, openDue);
}
// #82379: natural despawn uses the same smoke/hide/reveal order before player restore.
// Keep the terminal reason seal-despawn so the complete-run learner can correct a stale high count.
bool NativeSealExitReady(uint64_t seal, double captureAt, uint64_t player) {
    static uint64_t doneSeal = 0; static double doneCapture = -100, revealAt = 0;
    if (!seal || !player) return true;
    if (doneSeal == seal && doneCapture == captureAt) { g_nativeExitPending = Now() < revealAt; return !g_nativeExitPending; }
    doneSeal = seal; doneCapture = captureAt;
    const double now = Now();
    const uint32_t sid = g_formSid.load();
    const bool smoke = SealExitCore(sid);
    int replay = smoke ? SealExitReplayQueue(seal,player) : 0;
    std::vector<uint64_t> actors{seal};
    if (g_hitSourceSnapshot == g_pressSnap.t) for (const auto& entry : g_pressHitSources)
        if (entry.at >= g_pressSnap.t && std::find(actors.begin(),actors.end(),entry.actor)==actors.end()) actors.push_back(entry.actor);
    if (smoke) for (uint64_t actor : actors) {
        if (actor != seal) replay += SealExitReplayQueue(actor,actor,true);
        if (g_sxfOn.load()>0 && g_sxfN>0) SealExitFxSpawn(actor==seal && g_sxfOwner!=1 ? player : actor);
    }
    const int hideMs = smoke && replay>0 && g_coverOn.load()>0 ? g_ghostHideMs.load() : 0;
    g_ghostHideAt.store(hideMs>0 ? now+hideMs/1000.0 : 0);
    PressGhostBegin(actors,smoke);
    revealAt = smoke && replay>0 ? now+(std::max)(hideMs,g_revealMs.load())/1000.0 : now;
    Log("SealCover: native despawn transition core=%X actors=%zu smoke=%d reveal=%dms",sid,actors.size(),replay,(int)((revealAt-now)*1000));
    g_nativeExitPending = now < revealAt;
    return !g_nativeExitPending;
}
struct SlSnap { std::vector<uint8_t> b; std::vector<uint8_t> ok; };
void SlRead(SlSnap& s, uint64_t base, size_t n) {
    s.b.assign(n, 0);
    s.ok.assign(n / 0x1000, 0);
    for (size_t p = 0; p < n / 0x1000; ++p) s.ok[p] = base && Copy(s.b.data() + p * 0x1000, base + p * 0x1000, 0x1000);
}
void SlAnalyse(const char* nm, const SlSnap* s, int ns, const double* ts) {
    int hits = 0;
    const size_t n = s[0].b.size();
    for (size_t o = 0; o + 4 <= n && hits < 60; o += 4) {
        bool okAll = true;
        for (int i = 0; i < ns; ++i) okAll = okAll && s[i].ok[o / 0x1000];
        if (!okAll) continue;
        float f[8]; int32_t v[8];
        for (int i = 0; i < ns; ++i) { memcpy(&f[i], &s[i].b[o], 4); memcpy(&v[i], &s[i].b[o], 4); }
        bool fl = true, in = true;
        double rmin = 1e9, rmax = -1e9, imin = 1e18, imax = -1e18;
        for (int i = 1; i < ns; ++i) {
            const double dtt = ts[i] - ts[i - 1];
            if (!std::isfinite(f[i]) || !std::isfinite(f[i - 1]) || fabsf(f[i]) > 1e6f) fl = false;
            else { const double r = (f[i] - f[i - 1]) / dtt; rmin = std::min(rmin, r); rmax = std::max(rmax, r); }
            const double ri = (double)(v[i] - v[i - 1]) / dtt; imin = std::min(imin, ri); imax = std::max(imax, ri);
        }
        fl = fl && ((rmin > 0.4 && rmax < 1.6) || (rmax < -0.4 && rmin > -1.6)) && rmax - rmin < 0.3;
        in = !fl && ((imin >= 20 && imax <= 200) || (imax <= -20 && imin >= -200)) && imax - imin < 0.35 * fabs(imax);
        if (!fl && !in) continue;
        ++hits;
        if (fl) Log("SealLife CLOCK %s+%zX float %.3f %.3f %.3f %.3f %.3f rate=%.3f..%.3f/s", nm, o, f[0], f[1], f[2], ns > 3 ? f[3] : 0.f, ns > 4 ? f[4] : 0.f, rmin, rmax);
        else Log("SealLife CLOCK %s+%zX int %d %d %d %d %d rate=%.0f..%.0f/s", nm, o, v[0], v[1], v[2], ns > 3 ? v[3] : 0, ns > 4 ? v[4] : 0, imin, imax);
    }
    Log("SealLife scan %s done: %d clock-like fields", nm, hits);
}
// pc #59670 (pc2 #59665): FormMaxSec used to live only in SealEndOnHitTick, so with SealEndOnHit=0 a yokai that never left (SealEndOnIdle
// despawn queued ok=1, seal still there) held the player hidden 45 s. This runs for every FormHide=4 form: at FormMaxSec after the form
// start the seal's despawn is queued and the form ends now (seal held invisible until it goes). With SealEndOnHit on, its own cap exit
// (smoke / ghost) goes first and this is the backstop 2 s later.
void DebugHoldSealTick() {
    const int n = g_dbgHoldSeal.load();
    if (n <= 0 || !g_sdOrig) return;
    static uint64_t lastCap = 0;
    static int forms = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (cap && cap != lastCap) {
        lastCap = cap;
        if (++forms % n == 0) { g_dbgHoldFor = cap; g_dbgHeld = 0; g_dbgHeldN = 0; Log("DebugHoldSeal: holding seal %llX (capture %d) for %d s t=%.3f", (unsigned long long)cap, forms, g_dbgHoldSec.load(), Now()); }
    }
    if (g_dbgHoldFor && (g_dbgHoldFor != cap || Now() - g_fs0CapT >= g_dbgHoldSec.load())) {
        const uint64_t a = g_dbgHeld;
        g_dbgHoldFor = 0; g_dbgHeld = 0;
        // re-issue through the game's wrapper (fresh list) and only for a seal still in the actor table: the stored list call crashed (run A)
        const int pr = a ? FormHideSealPresent(g_fhEnd.actorGlobal, a) : -2;
        const int ok = pr == 1 ? SealQueueDespawn(a) : -1;
        Log("DebugHoldSeal: hold over, %d requests swallowed, seal present=%d, despawn re-queued ok=%d t=%.3f", g_dbgHeldN, pr, ok, Now());
    }
}
void FormCapTick() {
    static double sess = 0;
    static bool done = false;
    const bool on = g_fh4.owner != 0;
    const double now = Now();
    if (on != (sess > 0)) { sess = on ? now : 0; done = false; }
    const int capSec = g_formMaxSec.load();
    if (!sess || done || capSec <= 0 || !g_fh4.seal) return;
    const bool seh = g_sehMode.load() > 0;
    if (now - sess < capSec + (seh ? 2.0 : 0.0)) return;
    done = true;
    const uint64_t seal = g_fh4.seal;
    const int ok = SealQueueDespawn(seal);
    g_fh4ForceWhy = "form-cap";
    g_fh4ForceEnd.store(seal);
    Log("FormCap: form %.1f s old (FormMaxSec %d, SealEndOnHit %d) - seal %llX despawn queued ok=%d, form ends now t=%.3f", now - sess, capSec,
        g_sehMode.load(), (unsigned long long)seal, ok, now);
}
// hit colliders (not body colliders) per fast-summon chr: cnt[i] += for each pool object owned by chrs[i] (only[i] set, or every i when
// only is null). Nothing counted when the pool is unreadable.
void CountFastHits(std::vector<uint64_t>& pool, const uint64_t* chrs, const bool* only, int* cnt) {
    const bool ok = ReadColliderPool(pool);
    for (int k = 0; ok && k < kColliderPoolN; ++k) {
        const uint64_t o = pool[k]; uint64_t own = 0;
        if (!o || !Rd(o + 8, own) || !own) continue;
        int j = -1;
        for (int i = 0; i < kFastMax; ++i) if ((!only || only[i]) && chrs[i] == own) { j = i; break; }
        if (j < 0) continue;
        if (IsBodyCollider(o)) continue;
        ++cnt[j];
    }
}

// FastSummonTraceTick helpers (split #164681)
struct Tr { uint64_t chr = 0; double t0 = 0, segT = 0, last = 0; SieSample s; bool have = false, dumped = false; int open = 0, segs = 0, lines = 0; };
static __forceinline void FstGoneLog(Tr& x, const uint64_t a, const uint32_t core, const double now) {
    if (x.chr && x.chr != a) {
        Log("FastSummon trace core %X chr %llX gone from the list after %d ms (%d segments, last act %X f%.1f, %d ms in it) t=%.3f", core,
            (unsigned long long)x.chr, (int)((now - x.t0) * 1000.0), x.segs, x.s.act, x.s.f, (int)((x.last - x.segT) * 1000.0), now);
        x = Tr();
    }
}
static __forceinline void FstDataDump(Tr& x, const uint32_t core, const int age, const int ms) {
    x.dumped = true;
    char d[320]; g_sdhDumpAll = true; const int h = SealDataHits(x.chr, core, d, sizeof d); g_sdhDumpAll = false;
    Log("FastSummon trace core %X chr %llX data (%d ms old, +%d ms): %s -> %d", core, (unsigned long long)x.chr, age, ms, d, h);
}
static __forceinline void FstColliderMsg(const Tr& x, const int (&cnt)[kFastMax], const int i, const SieSample& s, const uint32_t core, const int ms, const double now) {
    Log("FastSummon trace core %X chr %llX +%d ms collider %s (%d) in act %X mot %X f=%.1f t=%.3f", core, (unsigned long long)x.chr, ms,
        cnt[i] > 0 ? "opens" : "closes", cnt[i], s.act, s.mot, s.f, now);
}
// TASK #137323 chain / hit-count phase removed by TASK #137616 (see FastSummonPhaseTick below).
// TASK #137616 (human #137208): [Spirit] FastSummonTrace=1 logs, per Fast summon yokai chr, every live action / motion change (act id, motion,
// frame [ctrl+78], rate), its attack colliders opening / closing, and once its whole action file (FastSummon file lines). Read only (SEH-guarded
// reads, no game call, no write); no rate change. FastSummonTraceQuietMs: nothing of a chr is read until it is that old. This is the data for
// phasing by the yokai's own action ids (spawn action -> attack -> end pose) without a per-core list.
// g_fastTrace / g_fastTraceQuietMs: declared with g_fastSmoke
void FastSummonTraceTick() {
    if (g_fastTrace.load(std::memory_order_relaxed) <= 0) return;
    static Tr c[kFastMax];
    const int n = g_fastN.load();
    const double now = Now(), press = g_pickT.load();
    const uint32_t core = g_pickCore.load();
    uint64_t chrs[kFastMax] = {};
    for (int i = 0; i < kFastMax; ++i) {
        const uint64_t a = i < n ? g_fastChr[i].load() : 0;
        chrs[i] = a;
        Tr& x = c[i];
        FstGoneLog(x, a, core, now);
        if (a && !x.chr) { x.chr = a; x.t0 = now; }
    }
    const int quiet = g_fastTraceQuietMs.load();
    bool old[kFastMax] = {}, anyOld = false;
    for (int i = 0; i < kFastMax; ++i) { old[i] = chrs[i] && (now - c[i].t0) * 1000.0 >= quiet; anyOld |= old[i]; }
    if (!anyOld) return;
    int cnt[kFastMax] = {};
    {
        static std::vector<uint64_t> pool;
        CountFastHits(pool, chrs, old, cnt);
    }
    for (int i = 0; i < kFastMax; ++i) {
        if (!old[i]) continue;
        Tr& x = c[i];
        const int ms = (int)((now - press) * 1000.0), age = (int)((now - x.t0) * 1000.0);
        if (!x.dumped) {
            FstDataDump(x, core, age, ms);
        }
        SieSample s; SieRead(x.chr, s);
        const bool change = !x.have || s.act != x.s.act || s.mot != x.s.mot || s.fact != x.s.fact || s.f < x.s.f - 0.5f;
        if (change) {
            ++x.segs;
            if (++x.lines <= 80)
                Log("FastSummon trace core %X chr %llX +%d ms (%d ms old) act %X->%X mot %X->%X fact %X->%X f=%.1f rate=%.3f (prev ran %d ms, left at f%.1f) t=%.3f",
                    core, (unsigned long long)x.chr, ms, age, x.s.act, s.act, x.s.mot, s.mot, x.s.fact, s.fact, s.f, s.rate,
                    x.have ? (int)((now - x.segT) * 1000.0) : 0, x.s.f, now);
            x.segT = now;
        }
        if ((cnt[i] > 0) != (x.open > 0) && ++x.lines <= 80)
            FstColliderMsg(x, cnt, i, s, core, ms, now);
        x.open = cnt[i]; x.s = s; x.have = true; x.last = now;
    }
}

// TASK #137616 (human #137208): replaces the #137323 chain / hit-count phase (it never armed on 3B1AB: its spawn action C53 links straight to
// idle 1, so the chain held no hit). Each yokai chr gets its own phase from its own action file: sc_fast_chr_phase (soul_core_api.h).
// Reads: its action file once (SealDataHits, SEH-guarded, the trace run read it on the spawn tick 3/3 with no stall), its live action id per
// tick (SieRead) and its attack colliders (pool 45C6F38, the SealHitAtkOnly rule). Logs 'FastSummon phase chr'.
constexpr int kFastStartMinMs = 200, kFastStartRunCapMs = 2000;  // TASK #137872: START only in the first 2 s after the spawn pose starts running (pose ~0.52 s at x1.44)
constexpr float kFastStartLeadF = 2.f; constexpr int kFastStartHoldMs = 100;  // TASK #137872: stalled 100+ ms = not moving
// TASK #137872: the spawn counter must be 2+ frames past its spawn value
void FastSummonPhaseTick() {
    struct St { uint64_t chr = 0; double t0 = 0; bool read = false, ok = false, everHit = false; uint32_t spawnAct = 0xFFFFFFFF; int ph = SC_FAST_PH_ATTACK;
                int nk = 0; uint16_t id[64]; uint8_t kind[64]; uint16_t endF[64]; int tailLogged = 0; float f0 = 0, fp = 0; double advT = -1, runT = -1; bool stallLogged = false, movedLogged = false; };  // TASK #137872 spawn counter
    static St c[kFastMax];
    const int n = g_fastN.load();
    const double now = Now(), press = g_pickT.load();
    const float startMul = g_fastStartMul.load(), endMul = g_fastEndMul.load();
    const uint32_t core = g_pickCore.load();
    uint64_t chrs[kFastMax] = {};
    bool anyOn = false;
    for (int i = 0; i < kFastMax; ++i) {
        chrs[i] = i < n ? g_fastChr[i].load() : 0;
        if (c[i].chr != chrs[i]) { c[i] = St(); c[i].chr = chrs[i]; c[i].t0 = now; g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
        anyOn |= chrs[i] != 0;
    }
    if (!anyOn || (!(startMul > 1.f) && !(endMul > 1.f))) {  // both off: nothing read, rate = FastSummonMul as in 645efbf5
        for (int i = 0; i < kFastMax; ++i) if (c[i].ph != SC_FAST_PH_ATTACK) { c[i].ph = SC_FAST_PH_ATTACK; g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
        return;
    }
    int cnt[kFastMax] = {};
    {
        static std::vector<uint64_t> pool;
        CountFastHits(pool, chrs, nullptr, cnt);
    }
    for (int i = 0; i < kFastMax; ++i) {
        St& x = c[i];
        if (!x.chr) continue;
        SieSample s; SieRead(x.chr, s);
        if (!x.read) {
            x.read = true;
            char d[320]; const int h = SealDataHits(x.chr, core, d, sizeof d);
            x.ok = (h >= 0 || g_sdhLastReadOk) && g_sdhKindN > 0;
            if (x.ok) { x.nk = g_sdhKindN; memcpy(x.id, g_sdhKindId, sizeof x.id); memcpy(x.kind, g_sdhKind, sizeof x.kind); memcpy(x.endF, g_sdhKindEnd, sizeof x.endF); }  // TASK #138533 endF
            x.spawnAct = s.act; x.f0 = x.fp = s.f;  // TASK #137872: the counter value it spawned at
            char ks[200]; int o = 0; ks[0] = 0;
            for (int k = 0; k < x.nk && o < 190; ++k) o += snprintf(ks + o, sizeof ks - o, " %X:%s", x.id[k], x.kind[k] == SC_FAST_ACT_HIT ? "hit" : "-");
            Log("FastSummon phase chr %llX core %X: file %s (%d actions:%s), spawn action %X +%d ms", (unsigned long long)x.chr, core, x.ok ? "read" : "unreadable",
                x.nk, ks, s.act, (int)((now - press) * 1000.0));
        }
        int kind = SC_FAST_ACT_UNKNOWN, actEnd = SC_FAST_NO_END;  // TASK #138533
        if (x.ok && s.act <= 0xFFFF && s.act != 0xFFFF)
            for (int k = 0; k < x.nk; ++k) if (x.id[k] == (uint16_t)s.act) { kind = x.kind[k]; actEnd = x.endF[k]; break; }
        if (kind == SC_FAST_ACT_HIT) x.everHit = true;
        const int age = (int)((now - x.t0) * 1000.0);
        // TASK #137872: startup speed only while the spawn action's own frame counter runs (attached and playing), never during its attach hold.
        const bool inSpawn = s.act == x.spawnAct;
        if (inSpawn && s.f > x.fp + 0.05f) { x.advT = now; if (x.runT < 0 && s.f >= x.f0 + kFastStartLeadF) x.runT = now; }  // the counter stepped
        const bool moving = inSpawn && sc_fast_spawn_moving(x.f0, s.f, x.advT < 0 ? -1 : (int)((now - x.advT) * 1000.0), kFastStartLeadF, kFastStartHoldMs);
        if (inSpawn && startMul > 1.f && x.ok && kind == SC_FAST_ACT_NOHIT && !x.everHit) {
            if (!moving && !x.movedLogged && !x.stallLogged && age >= kFastStartMinMs) { x.stallLogged = true;
                Log("FastSummon phase chr %llX core %X: spawn act %X counter held at f%.1f (spawned at f%.1f) %d ms old: startup waits t=%.3f", (unsigned long long)x.chr, core, s.act, s.f, x.f0, age, now); }
            if (moving && !x.movedLogged) { x.movedLogged = true;
                Log("FastSummon phase chr %llX core %X: spawn act %X counter runs f%.1f (spawned at f%.1f) %d ms old t=%.3f", (unsigned long long)x.chr, core, s.act, s.f, x.f0, age, now); }
        }
        if (inSpawn) x.fp = s.f;
        // TASK #137872 run 4: the game's own hold at f1.4 ran 8.9-35 s with no rate change, so the startup cap counts from the pose start, not the spawn.
        const int runAge = x.runT < 0 ? 0 : (int)((now - x.runT) * 1000.0);
        int np = sc_fast_chr_phase(x.ok, kind, moving, x.everHit, cnt[i] > 0, age >= kFastStartMinMs ? runAge + kFastStartMinMs : 0,
                                         kFastStartMinMs, kFastStartMinMs + kFastStartRunCapMs, startMul, endMul, x.ph == SC_FAST_PH_END);
        // TASK #138533: the recovery tail of a hit action (past its own last damaging row in the data, no collider open) is end pose too.
        if (np == SC_FAST_PH_ATTACK && endMul > 1.f && x.ok && sc_fast_hit_tail(kind, x.everHit, actEnd, s.f, cnt[i] > 0)) {
            np = SC_FAST_PH_END;
            if (x.ph != SC_FAST_PH_END && x.tailLogged < 8) { ++x.tailLogged;
                Log("FastSummon phase chr %llX core %X: hit act %X past its last hit (data ends f%d, now f%.1f): recovery tail = end pose (TASK #138533) t=%.3f",
                    (unsigned long long)x.chr, core, s.act, actEnd, s.f, now); }
        }
        if (np != x.ph) {
            Log("FastSummon phase chr %llX core %X %s->%s in act %X (%s) f=%.1f, %d colliders, %d ms old, +%d ms after the press, rate x%.2f t=%.3f",
                (unsigned long long)x.chr, core, sc_fast_phase_name(x.ph), sc_fast_phase_name(np), s.act,
                kind == SC_FAST_ACT_HIT ? "can hit" : kind == SC_FAST_ACT_NOHIT ? "no hit" : "unknown", s.f, cnt[i], age, (int)((now - press) * 1000.0),
                sc_fast_phase_mul(np, FastSummonMul(), startMul, endMul), now);
            x.ph = np; g_fastChrPh[i].store(np);
        }
    }
}
// human #143782 ('adjust the soul core summon spot, it's like summon inside me'): live the Fast summon yokai spawns ~1.4 m from the
// player (SpiritBody spawn dist=1.4). Once, right after a Fast summon yokai is registered (FastActorNote), it is moved FastSummonSpawnCm
// farther out along the player -> yokai line on the ground plane (same height), with the game's own warp 669AB8 when the actor is
// provably in the actor table (as FormPin), else the +110 write. Every core, no per-core data. 0 = the game's spot.
void FastSpawnSpotTick() {
    static uint64_t done[kFastMax] = {};
    const int cm = g_fastSpawnCm.load(std::memory_order_relaxed), side = g_fastSpawnSide.load(std::memory_order_relaxed);
    const int n = g_fastN.load();
    for (int i = 0; i < kFastMax; ++i) {
        const uint64_t chr = i < n ? g_fastChr[i].load() : 0;
        if (!chr) { done[i] = 0; continue; }
        if (done[i] == chr) continue;
        done[i] = chr;
        if ((cm <= 0 && side == 0) || Now() - g_fastAt[i].load() > 0.5) continue;
        const uint64_t pl = FkPlayer();
        float pp[4] = {}, cp[4] = {};
        if (!pl || !Copy(pp, pl + 0x110, 16) || !Copy(cp, chr + 0x110, 16)) continue;
        const float dx = cp[0] - pp[0], dz = cp[2] - pp[2], d = sqrtf(dx * dx + dz * dz);
        if (!(d > 1.f)) { Log("FastSummon spawn spot: yokai chr %llX is on the player (%.0f cm) - no direction, left at the game spot", (unsigned long long)chr, d); continue; }
        const float k = (d + (float)cm) / d, ux = dx / d, uz = dz / d;
        // human #143826: sideways on the ground plane, perpendicular to the player -> yokai line. Right of forward (ux, uz) is (uz, -ux)
        // in a right-handed y-up frame; the log names the side so a live run shows if the game's frame is mirrored.
        const float np[4] = {pp[0] + dx * k + uz * (float)side, cp[1], pp[2] + dz * k - ux * (float)side, cp[3]};
        uint64_t ag = g_fhEnd.actorGlobal;
        if (!ag) {
            static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
            int32_t rel = 0;
            if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
            static bool noted = false;  // #163749: once per process
            if (!ag && !noted) { noted = true; PSkip_Off("SoulCores", "FastSummon spawn spot warp (2BF7EF actor manager guard)", "FastSummonSpawnCm"); }
        }
        const bool warped = FormHideSealPresent(ag, chr) == 1 && FormPinWarpCall(chr, np);
        const bool ok = warped || WrBytes(chr + 0x110, np, 16);
        Log("FastSummon spawn spot: yokai chr %llX %.0f -> %.0f cm from the player (+%d cm FastSummonSpawnCm, %d cm %s FastSummonSpawnSideCm, %s) t=%.3f",
            (unsigned long long)chr, d, d + (float)cm, cm, side < 0 ? -side : side, side < 0 ? "left" : "right", warped ? "game warp" : ok ? "+110 write" : "write failed", Now());
    }
}
// SealLifeTick helpers (split #161446)
static __forceinline void SealLoopTick(uint64_t cap, double now, double dt) {
    static double next = 0;
    static uint64_t loopCap = 0;
    if (loopCap != cap) { loopCap = cap; next = 0; }
    if (now >= next) {
        next = now + g_slLoopEvery;
        const uint32_t mv = g_slLoopMotion ? g_slLoopMotion : g_fkSealMotion.load();
        const int present = FormHideSealPresent(g_fhEnd.actorGlobal, cap);
        int rc = -1;
        if (mv && present != 0) rc = TenshinMoveCall(cap, mv);
        Log("SealLoop 66C4A8(seal %llX, %X) present=%d rc=%d dt=%.2f", (unsigned long long)cap, mv, present, rc, dt);
    }
}
static __forceinline void SealKeepTick(uint64_t cap, double now, double dt, float* keep, bool& kept) {
    uint64_t e = 0;
    Rd(cap + 0x3A0, e);
    if (!kept) {
        for (int i = 0; i < g_slKeepN; ++i) { const uint64_t a = (g_slKeepExt[i] ? e : cap) + g_slKeepOff[i]; keep[i] = 0; Rd(a, keep[i]); Log("SealKeep hold %s+%X = %.3f", g_slKeepExt[i] ? "ext" : "chr", g_slKeepOff[i], keep[i]); }
        kept = true;
    }
    static double nextLog = 0;
    const bool lg = now >= nextLog;
    if (lg) nextLog = now + 2;
    for (int i = 0; i < g_slKeepN; ++i) {
        const uint64_t a = (g_slKeepExt[i] ? e : cap) + g_slKeepOff[i];
        float cur = 0;
        if (!Rd(a, cur)) continue;
        if (lg) Log("SealKeep %s+%X cur=%.3f -> %.3f dt=%.1f", g_slKeepExt[i] ? "ext" : "chr", g_slKeepOff[i], cur, keep[i], dt);
        WrBytes(a, &keep[i], 4);
    }
}
void SealLifeTick() {
    FastSpawnSpotTick();  // human #143782
    FastSummonTraceTick();  // TASK #137616
    FastSummonPhaseTick();  // TASK #137323
    DebugHoldSealTick();
    FormCapTick();
    SealIdleEndTick();  // human #61026: before SealEndOnHitTick, which runs the ghost exit it asks for
    SealEndOnHitTick();
    if (g_sieMode.load() <= 0) SealEndOnIdleTick();  // SealIdleEnd on: no 681E9C despawn at the idle edge, the ghost exit runs instead
    if (g_sdHeld && (g_sdHeld != g_fs0CapChr.load() || Now() - g_fs0CapT >= g_slKeepSec)) SealDeferRelease(g_sdHeld != g_fs0CapChr.load() ? "capture-change" : "deadline");
    if (!g_slMode.load() && !g_slKeepN && !g_slLoop.load()) return;
    static uint64_t cap0 = 0;
    static double capT0 = -1;
    static int ns = 0;
    static SlSnap chr[5], ext[5];
    static double ts[5];
    static uint64_t extP = 0;
    static float keep[8];
    static bool kept = false;
    const uint64_t cap = g_fs0CapChr.load();
    const double capT = g_fs0CapT, now = Now();
    if (cap != cap0 || capT != capT0) { cap0 = cap; capT0 = capT; ns = 0; extP = 0; kept = false; }
    if (!cap) return;
    const double dt = now - capT;
    if (g_slMode.load() && ns < 5 && dt >= g_slScanAt + ns) {
        if (ns == 0) Rd(cap + 0x3A0, extP);
        if (FormHideSealPresent(g_fhEnd.actorGlobal ? g_fhEnd.actorGlobal : 0, cap) == 0) { Log("SealLife: seal gone before sample %d", ns); ns = 5; return; }
        SlRead(chr[ns], cap, 0xC000);
        SlRead(ext[ns], extP, 0x2000);
        ts[ns] = now;
        if (++ns == 5) { Log("SealLife: 5 samples seal=%llX ext=%llX t0=%.3f", (unsigned long long)cap, (unsigned long long)extP, ts[0]); SlAnalyse("chr", chr, 5, ts); if (extP) SlAnalyse("ext", ext, 5, ts); }
    }
    // SealLoop=1: the seal chr goes when its summon motion ends (run 1: no clock field; unlink via the 5BC9A0 queue at +5.9 s). Re-issue
    // its motion (SealLoopMotion, default the spawn motion) with the game's 66C4A8(chr, id, 0, 0.0f) at capture + SealLoopAt, then every
    // SealLoopEvery, while it is still registered and capture < SealKeepSec.
    if (g_slLoop.load() && dt >= g_slLoopAt && dt < g_slKeepSec) {
        SealLoopTick(cap, now, dt);
    }
    if (g_slKeepN && dt >= 0.5 && dt < g_slKeepSec) {
        SealKeepTick(cap, now, dt, keep, kept);
    }
}
// Camera-only publication; CamKiProbe applies it to freshly built third-person output.
std::atomic<float> g_cameraVerticalTarget{0};
std::atomic<ULONGLONG> g_cameraVerticalStamp{0};
std::atomic<uint64_t> g_cameraVerticalSession{0};
std::atomic<float> g_cameraSizeScale{1.f};
float FormDrawnSize(uint64_t seal);

// gate_ctx.h - Return gate / fight-row facts as Core v4 ctx keys (n3engine/src/core_api.h ctx_set / ctx_get). C and C++. No code that runs.
// Rules 3 / 13: Training spawns the Return gate and never looks another mod up; whoever draws a gate page (today Boss Rematch, part of
// the declared Boss Rematch + Training combo) publishes a heartbeat and watches the use counter. No page owner = no fresh beat = Training
// returns directly, as without a menu. A beat older than N3_GATE_FRESH_MS (or none) = no publisher (off, not installed, stopped).
//   gate.page.beat   GetTickCount64() of the page owner's last refresh while it can open its gate page (refreshed every N3_GATE_REFRESH_MS)
//   gate.use         a counter Training bumps each time the player uses the gate; the page owner opens its gate page when it changes
//   gate.waves.beat  GetTickCount64() while a Waves (Picture Scroll) row of the page owner is live: the scroll's end object is the gate
//   fight.lesson     1 while the current fight row is a lesson row (Training shows the lesson line when its entry cover ends), else 0
#pragma once
#define N3CTX_GATE_PAGE_BEAT  "gate.page.beat"
#define N3CTX_GATE_USE        "gate.use"
#define N3CTX_GATE_WAVES_BEAT "gate.waves.beat"
#define N3CTX_FIGHT_LESSON    "fight.lesson"
#define N3_GATE_FRESH_MS   1500
#define N3_GATE_REFRESH_MS 300
// 1 = beat is a live publisher's (now = GetTickCount64())
static inline int N3GateBeatFresh(long long beat, unsigned long long now) {
    return beat > 0 && now >= (unsigned long long)beat && now - (unsigned long long)beat < N3_GATE_FRESH_MS;
}
// training.retry: a counter Training bumps on each in-place round retry (TrainRetry). A ground-loot owner (today Boss Rematch's loot
// clear, game thread) removes the last round's dropped pickups when it changes. Nobody listening = the pickups stay, as before.
#define N3CTX_TR_RETRY "training.retry"

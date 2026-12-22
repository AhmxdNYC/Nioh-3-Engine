// tr_match.h - Boss Rematch's fight for Training's menu, from its "match" service (shared/abi/match_abi.h; include that first). Boss
// Rematch off or not installed = no match. Part of training_pages.cpp (needs Core()).
#pragma once
const N3MatchSvc* MatchSvc() { return (const N3MatchSvc*)N3SvcGet(Core(), N3_MATCH_SVC, 1); }
bool InMatch() { const N3MatchSvc* s = MatchSvc(); return s && s->in_match && s->in_match() != 0; }
bool InBossMatch() { const N3MatchSvc* s = MatchSvc(); return s && s->mode && s->mode() == N3MATCH_MODE_FIGHT; }  // not a practice attempt

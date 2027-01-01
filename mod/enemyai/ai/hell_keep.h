// hell_keep.h - nobody of ours inside a lesser crucible but those who come with its waves (user 2027-01-01, 14:38 and 14:44: "there were Dwellers in the lesser crucible .. before I even entered the vicinity and started the enemy waves. So if
// they're part of the lesser crucible adds they should only be spawning once the other enemies start spawning. If they're not part of the lesser crucible they shouldn't be in the crucible physically").
// The enemies of its waves stand in the game's own list of placements like any other group, so the crucible itself counted as a group: as soon as one enemy of the game walked there its three or four came, long before the first wave, and the
// waves (crucible.h) brought theirs on top. Now a group whose middle is within HL_GROUP of a crucible gets nobody, and nobody of another group has his place within HL_KEEP of one. All 31 of them, from the table of their waves
// (crucible_gen.h). The game's own enemies there stay. Part of elite.h, before new_boss.h. Test: tests/ai/hell_keep_test.c.
#pragma once
#define HL_GROUP 2000.0f
#define HL_KEEP 2200.0f
#define HL_HIGH 2500.0f
// the nearest wave of a lesser crucible on this map within r of (x, z): 1 = there is one; o = its place. y: 1e9f = the height is not known
static int HlFind(int map, float x, float y, float z, float r, float* o) {
    int hit = 0; float bd = r * r; if (map <= 0) return 0; for (int i = 0; i < CW_N; ++i) { const CwRow* c = &kCw[i]; if (!c->hell || c->map != map || (y < 1e8f && fabsf((float)c->y - y) > HL_HIGH)) continue; const float dx = (float)c->x - x, dz = (float)c->z - z, d = dx * dx + dz * dz; if (d > bd) continue; bd = d; hit = 1; if (o) { o[0] = (float)c->x; o[1] = (float)c->z; } }
    return hit; }
#ifndef RX_PURE_ONLY
static int HlAt(float x, float y, float z, float r, float* o) { return g_ps_known && !(uint32_t)g_ps_place && HlFind(CurWorld(), x, y, z, r, o); }
static int HlOwner(int owner, float x, float z) { if (GhOf(owner)) return 0; if (owner >= 0 && owner < GV_CAMP) PsPos(owner, &x, &z); return HlAt(x, 1e9f, z, HL_GROUP, 0); }   // a group that is a crucible
#endif

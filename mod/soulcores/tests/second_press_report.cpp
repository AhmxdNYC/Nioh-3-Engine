// second_press_report.cpp - the window of the second press (second_press.h) for soul cores, from their yokai's own action files.
//   second_press_report <list>     list lines: <spawn hex> <first action hex> <file path>
// Output, tab separated: spawn, actions, string, hits, last hit action, frame, ms, opens ms, closes ms, window ms, speed %, case, check, remark.
// check = the hits here against the table the turn back after the last hit uses (SdhLiveTab: last source frame), over every action of the file.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../second_press.h"

struct File {
    std::vector<uint8_t> d; std::vector<SdhAction> acts; std::vector<std::vector<uint8_t>> hb; std::vector<sp::Act> a;
    std::vector<std::vector<SdhTrans>> q; SdhLiveTab tab;
    uint32_t U32(size_t o) const { uint32_t v; memcpy(&v, &d[o], 4); return v; }
    uint16_t U16(size_t o) const { uint16_t v; memcpy(&v, &d[o], 2); return v; }
    bool Load(const char* path) {
        FILE* f = fopen(path, "rb"); if (!f) return false;
        fseek(f, 0, SEEK_END); d.resize((size_t)ftell(f)); fseek(f, 0, SEEK_SET);
        const bool ok = fread(d.data(), 1, d.size(), f) == d.size(); fclose(f);
        if (!ok || d.size() < 200 || U32(0) != 16) return false;
        uint32_t off[16], len[16]; for (int i = 0; i < 16; ++i) { off[i] = U32(4 + 8 * i); len[i] = U32(8 + 8 * i); if ((size_t)off[i] + len[i] > d.size()) return false; }
        const int na = (int)(len[1] / SDH_ROW); size_t sum = 0;
        for (int r = 0; r < na; ++r) sum += U16(off[0] + 64 + 2 * r);
        size_t p = off[0] + len[0] - sum;
        acts.assign(na, SdhAction{}); hb.resize(na); a.resize(na); this->q.resize(na);
        std::vector<std::vector<const uint8_t*>> tr(na);
        for (int r = 0; r < na; ++r) {
            const uint8_t* row = &d[off[1] + (size_t)r * SDH_ROW]; SdhAction& x = acts[r];
            x.id = SdhU16(row, 0xC); x.next = SdhU16(row, 0xE0);
            for (int e = 0; e < SDH_EVENTS; ++e) { x.ev[e] = SdhU16(row, 0x40 + 6 * e); x.evFrame[e] = SdhU16(row, 0x42 + 6 * e); }
            size_t q = p; const int nh = U16(q); q += 2;
            for (int i = 0; i < nh; ++i, q += 2) { const uint8_t* h = &d[off[2] + (size_t)U16(q) * SDH_HB]; hb[r].insert(hb[r].end(), h, h + SDH_HB); }
            x.nhb = nh; x.hb = hb[r].data();
            const int nt = U16(q); q += 2;
            for (int i = 0; i < nt; ++i, q += 2) { tr[r].push_back(&d[off[3] + (size_t)U16(q) * 128]); this->q[r].push_back(Trans(tr[r].back(), row)); }
            p += U16(off[0] + 64 + 2 * r);
        }
        const int n7 = (int)(len[7] / SDH_OBJ), n8 = (int)(len[8] / SDH_OBJC); const uint8_t *o7 = n7 ? &d[off[7]] : nullptr, *o8 = n8 ? &d[off[8]] : nullptr;
        if (n7) { std::vector<uint8_t> memo(n7, 0); SdhMarkSpawnHits(acts.data(), na, o7, n7, o8, n8, memo.data()); }
        uint16_t amb[64]; int namb = 0; SdhAmbient(acts.data(), na, amb, namb);
        for (int r = 0; r < na; ++r) sp::Fill(a[r], &d[off[1] + (size_t)r * SDH_ROW], tr[r].data(), (int)tr[r].size(), acts[r], amb, namb);
        SdhLiveFill(tab, acts.data(), na);
        return true;
    }
    static SdhTrans Trans(const uint8_t* b, const uint8_t* row) {  // SdqRec (forms_hide4.inc)
        SdhTrans r; uint32_t fl; memcpy(&fl, b + 0x48, 4);
        for (int i = 0; i < SDH_TR_TGT; ++i) { r.tgt[i] = SdhU16(b, 2 * i); r.w[i] = b[0x54 + i]; }
        r.kind = b[0x19]; r.enabled = r.kind != 0xFF && !(fl & 0x2000040u); r.remap = b[0x2B] != 0;
        static const int kRef[7] = {0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE}; int bnd[2];
        for (int j = 0; j < 2; ++j) {
            int v = (int16_t)SdhU16(b, 0x0C + 2 * j);
            if (j && (uint16_t)v == SDH_TR_END_OF_MOVE) { bnd[j] = v; continue; }
            if (v <= -100 && v >= -106) { v = (int16_t)SdhU16(row, kRef[-100 - v]); if (v < 0) { bnd[j] = -1; continue; } }
            bnd[j] = v < 0 ? 0 : v;
        }
        r.start = bnd[0]; r.end = bnd[1]; return r;
    }
    // When "Speed after last hit" starts, in frames of the string. by = why it does not. now: the game's own state (SdhLiveDone, out),
    // at the earliest 150 ms after the last hit came out. was = what it was once a core had been learned, by the same data: the last group of hits (openings within 150 ms are one)
    // closed or is 150 ms old.
    void Speed(const sp::Chain& run, float ms150, float& now, float& was, std::string& by) const {
        now = was = -1; float off = 0, grp = -1e9f, end = 0; int last = -1; float lastOff = 0; SdhPlayed played, skip;
        for (int i = 0; i < run.n; ++i) {
            const sp::Act& x = a[run.idx[i]];
            std::vector<std::pair<int, int>> o; const SdhAction& ac = acts[run.idx[i]];  // every hitbox and hitting object by itself, as the live count sees them
            for (int r = 0; r < ac.nhb && x.id != SDH_IDLE_ACT; ++r) { const uint8_t* h = SdhRow(ac, r); const uint16_t f = SdhRowStart(h); if (f < 0x7FFF && (SdhRowEnd(h, f) || SdhRowDamages(h))) o.push_back({f, SdhRowEnd(h, f)}); }
            for (int k = 0; k < x.nw; ++k) if (x.ws[k] == x.we[k]) o.push_back({x.ws[k], x.ws[k] + 600});
            std::sort(o.begin(), o.end());
            for (const auto& h : o) { if (off + h.first >= grp + ms150) grp = off + h.first; end = off + h.second; }
            const int t = SdhLtFind(tab, x.id); if (t >= 0) played.Add(t);
            if (t >= 0 && (tab.hit[t] || tab.rowEnd[t])) { last = i; lastOff = off; skip = played; }
            off += sp::PieceFrames(x);
        }
        if (last < 0) { by = "no hit in its own data"; return; }
        if (grp >= 0) was = end < grp + ms150 && end > grp ? end : grp + ms150;
        const int k = run.idx[last]; const uint16_t from = tab.srcFrom[SdhLtFind(tab, a[k].id)];
        if (from == 0xFFFF) { by = "hits with no frame of their own"; return; }
        SdhQueue lq; lq.ok = true; lq.act = a[k].id; lq.link = a[k].next; for (const auto& r : q[k]) if (lq.nt < SDH_TR_MAX) lq.t[lq.nt++] = r;
        const float len = a[k].ec > from ? (float)a[k].ec : (float)from + 600.f;
        char w[200]; for (float f = (float)from; f < len; f += 1.f) {
            lq.frame = f; if (SdhLiveDone(tab, lq.act, f, lq, w, sizeof w, true, &skip)) { if (f == (float)from || by.empty()) by = w; continue; }
            now = lastOff + (f > from + ms150 ? f : from + ms150); return;
        }
    }
    int Differs() {  // actions whose last source is not the one the live end uses
        int bad = 0;
        for (size_t k = 0; k < acts.size(); ++k) {
            std::vector<SdhAction> one(acts); one[k].next = 0xFFFF;
            const SdhResult s = SdhCount(one.data(), (int)one.size(), acts[k].id);
            if (sp::Find(a.data(), (int)a.size(), acts[k].id) != (int)k || s.srcIdx != 0 || s.srcEnd >= 0x7FFF) continue;
            const int mine = a[k].nw ? a[k].we[a[k].nw - 1] : 0;
            if (!s.srcUntimed && mine != s.srcEnd) ++bad;
        }
        return bad;
    }
};
int main(int argc, char** argv) {
    FILE* l = argc > 1 ? fopen(argv[1], "r") : nullptr; if (!l) { puts("usage: second_press_report <list>"); return 2; }
    const sp::Cfg c; const float fps = 96.f; char line[1024];  // 60 frames a second at Transform speed 1.6
    while (fgets(line, sizeof line, l)) {
        unsigned core = 0, first = 0; int at = 0; if (sscanf(line, "%x %x %n", &core, &first, &at) < 2) continue;
        std::string path = line + at; while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
        File f; if (!f.Load(path.c_str())) { printf("%X\tunreadable\n", core); return 1; }
        const int n = (int)f.a.size(); const sp::Act* a = f.a.data(); const sp::Chain run = sp::Walk(a, n, first); const sp::Plan p = sp::MakePlan(a, run, c, fps);
        std::string s, rem; char b[96];
        for (int i = 0; i < run.n; ++i) { snprintf(b, sizeof b, "%s%X:%d", i ? ">" : "", a[run.idx[i]].id, a[run.idx[i]].nw); s += b; }
        bool unt = false; for (int i = 0; i < run.n; ++i) unt |= a[run.idx[i]].untimed;
        if (p.piece >= 0 && a[run.idx[p.piece]].thrown) rem += "last source is thrown; ";
        if (unt) rem += "some rows are fired by an object, no frame of their own; ";
        const auto ms = [&](float x) { return (int)(x * 1000.f / fps); };
        const int open = ms(p.open), hit = open + p.windowMs + c.closeMs;
        float sNow, sWas; std::string by; f.Speed(run, fps * .15f, sNow, sWas, by);
        fprintf(stderr, "%X\t%s\t%s\t%s\n", core, sNow < 0 ? "" : std::to_string(ms(sNow)).c_str(), sWas < 0 ? "" : std::to_string(ms(sWas)).c_str(), sNow < 0 ? by.c_str() : "");
        if (p.piece < 0) printf("%X\t%d\t%s\t0\t\t\t\t\t\t\t\t%s\t%s\t%s\n", core, n, run.n ? s.c_str() : "first action not in the file", sp::CaseName(p.kase), f.Differs() ? "DIFFERS" : "same", (rem + "no hit in the data, live rule: before the last third of the clip").c_str());
        else printf("%X\t%d\t%s\t%d\t%X\t%.0f\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\n", core, n, s.c_str(), p.hits, a[run.idx[p.piece]].id, p.aimF, hit, open, hit - c.closeMs, p.windowMs, (int)(p.slow * 100 + .5f),
                    sp::CaseName(p.kase), f.Differs() ? "DIFFERS" : "same", rem.c_str());
    }
    fclose(l);
    return 0;
}

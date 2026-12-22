// svc_test (Core v4 tools): pure rules in src/svc_calc.h. Mutation check: flip any rule and a line below fails.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/svc_calc.h"
#include "../src/modtable_calc.h"

using namespace n3svc;

static int g_seen = -9;
static void Watch(void*, int refs) { g_seen = refs; }

static void Services() {
    Registry r;
    static const uint32_t tbl[4] = {16, 1, 0, 0}, tbl2[4] = {16, 2, 0, 0};
    // publish: header must agree, size >= 8, names sane
    assert(r.publish("combat", 1, tbl, 16, "Combat", 16, 1) == kPubOk);
    assert(r.publish("combat", 1, tbl, 16, "combat", 16, 1) == kPubSame);           // same owner (any case), same table
    assert(r.publish("Combat", 2, tbl2, 16, "Training", 16, 2) == kPubTaken);       // one provider per name, case-insensitive
    assert(r.publish("combat", 1, tbl2, 16, "Combat", 16, 1) == kPubTaken);         // same owner, another table: refused too
    assert(r.publish("x", 1, tbl, 4, "X", 4, 1) == kPubTooSmall);
    assert(r.publish("x", 1, tbl, 16, "X", 24, 1) == kPubHdrMismatch && r.publish("x", 2, tbl, 16, "X", 16, 1) == kPubHdrMismatch);
    assert(r.publish(nullptr, 1, tbl, 16, "X", 16, 1) == kPubBadArgs && r.publish("x", 1, nullptr, 16, "X", 16, 1) == kPubBadArgs);
    assert(r.publish("x", 1, tbl, 16, nullptr, 16, 1) == kPubBadArgs && r.publish("has space", 1, tbl, 16, "X", 16, 1) == kPubBadArgs);
    assert(r.publish("0123456789012345678901234567890123456789012345678", 1, tbl, 16, "X", 16, 1) == kPubBadArgs);  // 49 chars
    assert(r.count() == 1);
    // get: version floor, size out, absent = NULL (normal fallback)
    uint32_t sz = 99;
    assert(r.get("COMBAT", 1, &sz) == tbl && sz == 16);
    assert(r.get("combat", 2, &sz) == nullptr && sz == 0);
    assert(r.get("summon", 1, &sz) == nullptr && sz == 0 && r.get(nullptr, 0, nullptr) == nullptr);
    assert(r.owner("combat") && std::string(r.owner("combat")) == "Combat" && !r.owner("summon"));
    // refs: per user, counted once, before the provider publishes too
    bool ch = false;
    Watcher w;
    assert(r.acquire("summon", "BossRush", &ch, &w) == 1 && ch && !w.cb);
    assert(r.acquire("summon", "bossrush", &ch, &w) == 1 && !ch);   // same user twice: once
    assert(r.acquire("summon", "Training", &ch, &w) == 2 && ch && r.refs("summon") == 2);
    assert(r.get("summon", 1, nullptr) == nullptr);                  // counting does not publish
    assert(r.release("summon", "Nobody", &ch, &w) == 2 && !ch);
    assert(r.release("summon", "BossRush", &ch, &w) == 1 && ch);
    assert(r.release("unknown", "BossRush", &ch, &w) == 0 && !ch);
    assert(r.acquire("summon", nullptr, &ch, &w) == -1 && r.release(nullptr, "x", &ch, &w) == -1);
    // watcher: the publisher only; reported on every change
    int now = -1;
    assert(r.watch("combat", Watch, nullptr, "Training", &now) == 0);  // not the publisher
    assert(r.watch("combat", Watch, nullptr, "Combat", &now) == 1 && now == 0);
    assert(r.acquire("combat", "Meter", &ch, &w) == 1 && ch && w.cb == Watch);
    w.cb(w.ctx, 1);
    assert(g_seen == 1);
    assert(r.release("combat", "Meter", &ch, &w) == 0 && ch && w.cb == Watch);
    assert(r.acquire("combat", "Meter", &ch, &w) == 1 && r.acquire("combat", "Meter", &ch, &w) == 1 && !ch && !w.cb);  // no change, no call
    // who tells the watcher, and what: one at a time, always the total of that moment
    int refs = -1;
    assert(r.release("combat", "Meter", &ch, &w) == 0 && r.acquire("combat", "A", &ch, &w) == 1);
    assert(r.tell("combat", true, &w, &refs) && w.cb == Watch && refs == 1);   // thread 1 is calling with 1...
    assert(r.release("combat", "A", &ch, &w) == 0 && ch);
    assert(!r.tell("combat", true, &w, &refs));                                // ...thread 2 leaves its change to thread 1
    assert(r.tell("combat", false, &w, &refs) && refs == 0);                   // thread 1 goes again, with the current total
    assert(!r.tell("combat", false, &w, &refs));
    assert(r.tell("combat", true, &w, &refs) && refs == 0 && !r.tell("combat", false, &w, &refs));  // free again
    assert(!r.tell("nobody", true, &w, &refs) && !r.tell(nullptr, true, &w, &refs));
    // watcher set before publish (the tool watches first): another owner then cannot publish over it? publish stays first-come
    assert(r.watch("bosses", Watch, nullptr, "Bosses", &now) == 1 && now == 0);
    assert(r.watch("bosses", Watch, nullptr, "Summon", &now) == 0);
    assert(r.watch("bosses", nullptr, nullptr, "Bosses", &now) == 0);
}

static void Ledger_() {
    Ledger l;
    std::string o;
    assert(l.claim(0x1000, 5, "Combat", &o) == 1);
    assert(l.claim(0x1000, 5, "combat", &o) == 1 && l.size() == 1);         // same owner again: no new record
    assert(l.claim(0x1004, 1, "Training", &o) == 0 && o == "Combat");      // overlap by one byte
    assert(l.claim(0x0FFC, 5, "Training", &o) == 0 && o == "Combat");      // overlap from below
    assert(l.claim(0x0FFB, 5, "Training", &o) == 1 && o.empty());          // [0xFFB, 0x1000) touches, no overlap
    assert(l.claim(0x1005, 5, "Training", &o) == 1);                       // adjacent above
    assert(l.claim(0x1002, 2, "Combat", &o) == 1 && l.size() == 4);        // the owner may claim a sub-range
    assert(l.at(0x1004) && l.at(0x1004)->owner == "Combat" && l.at(0x1005)->owner == "Training" && !l.at(0x100A));
    assert(l.claim(0, 5, "X", &o) == -1 && l.claim(0x2000, 0, "X", &o) == -1 && l.claim(0x2000, 5, nullptr, &o) == -1);
    assert(l.claim(0x2000, 5000, "X", &o) == -1 && l.claim(~(uintptr_t)0 - 2, 5, "X", &o) == -1);
}

static void D(void*) {}
static void E(void*) {}
static void Ticks() {
    TickList t;
    static const int c1 = 1, c2 = 2, c3 = 3;
    const int h1 = t.add(10, D, (void*)&c1, nullptr, "Zed");
    const int h2 = t.add(-5, D, (void*)&c2, nullptr, "Mid");
    const int h3 = t.add(10, D, (void*)&c3, nullptr, "alpha");
    const int h4 = t.add(10, E, nullptr, nullptr, "Zed");
    assert(h1 == 1 && h2 == 2 && h3 == 3 && h4 == 4);
    assert(t.add(0, D, (void*)&c1, nullptr, "Other") == h1);            // same fn + ctx: the existing handle
    assert(!t.add(0, nullptr, nullptr, nullptr, "X") && !t.add(0, D, nullptr, nullptr, nullptr));
    const auto& v = t.ordered();
    assert(v.size() == 4 && v[0].handle == h2 && v[1].handle == h3 && v[2].handle == h1 && v[3].handle == h4);  // order, owner, add order
    assert(t.remove(h3) && !t.remove(h3) && t.ordered().size() == 3 && t.ordered()[1].handle == h1);
    // handles are never reused and at most kMaxTicks adds
    TickList u;
    static int cs[kMaxTicks + 2];
    int last = 0;
    for (int i = 0; i < kMaxTicks; ++i) last = u.add(i, D, &cs[i], nullptr, "X");
    assert(last == kMaxTicks && u.add(0, D, &cs[kMaxTicks], nullptr, "X") == 0);
    assert(u.remove(1) && u.add(0, D, &cs[kMaxTicks + 1], nullptr, "X") == 0);
    // gate and fault
    volatile long on = 1, off = 0;
    assert(TickShouldRun(nullptr, false) && TickShouldRun(&on, false) && !TickShouldRun(&off, false) && !TickShouldRun(&on, true));
    // tick state: not scanned yet = 0; exactly one E8 match chained = 1; else not on this version
    assert(TickStateFrom(-1, 0, 0, 1) == 0 && TickStateFrom(1, 0xE8, 1, 1) == 1);
    assert(TickStateFrom(0, 0xE8, 1, 1) == -1 && TickStateFrom(2, 0xE8, 1, 1) == -1 && TickStateFrom(1, 0xE9, 1, 1) == -1);
    assert(TickStateFrom(1, 0xE8, -3, 1) == -1);
    // the pattern is the rvas_gen.h row of the pump call (0x56529C, offset 0)
    assert(std::string(kTickPattern) == "E8 ?? ?? ?? ?? 48 8B D3 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ??");
}

static void Ctx() {
    CtxStore c;
    assert(c.get("fight.token", -1) == -1);
    assert(c.set("fight.token", 5) && c.get("FIGHT.TOKEN", -1) == 5);
    assert(c.set("fight.token", -7) && c.get("fight.token", 0) == -7 && c.size() == 1);
    assert(!c.set("", 1) && !c.set(nullptr, 1) && !c.set("a b", 1) && c.get(nullptr, 9) == 9);
    assert(c.set("rush.result_hold", (int64_t)1 << 40) && c.get("rush.result_hold", 0) == (int64_t)1 << 40);
}

static void ModTable_() {
    static ModTable m;
    assert(m.count() == 0 && !m.get(0, sizeof(N3ModuleInfo)));
    char name[16] = "Alpha";
    wchar_t dir[16] = L"C:\\A\\";
    N3ModuleInfo in = {};
    in.size = sizeof in; in.kind = N3MOD_KIND_MOD; in.flags = N3MOD_F_MANIFEST; in.name = name; in.folder = dir;
    in.file = "Mods\\A\\A.dll"; in.file_size = 5000000000ull; in.file_time = 7; in.log_lines = 40;
    assert(m.add(&in) == 0 && m.count() == 1);
    strcpy(name, "gone"); wcscpy(dir, L"gone");  // the texts are the table's own
    const N3ModuleInfo* a = m.get(0, sizeof(N3ModuleInfo));
    assert(a && !strcmp(a->name, "Alpha") && !wcscmp(a->folder, L"C:\\A\\") && a->file_size == 5000000000ull && a->file_time == 7 && a->log_lines == 40);
    assert(a->version && !*a->version && a->dll && !*a->dll && a->ini && !*a->ini && a->log && !*a->log && a->report_file && !*a->report_file);  // never NULL
    assert(a->state == N3MOD_WAITING && !a->image && !N3ModMayRead(a));
    int img = 0;
    assert(m.set(0, N3MOD_FAULTED, 0xC0000005u, &img) && a->state == N3MOD_FAULTED && a->fault_code == 0xC0000005u && a->image == &img);
    assert(!m.set(1, N3MOD_LOADED, 0, nullptr) && !m.set(-1, N3MOD_LOADED, 0, nullptr));
    // refused: no name, another entry size, no entry
    in.name = ""; assert(m.add(&in) == -1);
    in.name = "B"; in.size = 8; assert(m.add(&in) == -1 && m.add(nullptr) == -1 && m.count() == 1);
    // the caller's size: an older, shorter reader is served, one that needs more than there is gets nothing
    assert(m.get(0, 96) == a && !m.get(0, sizeof(N3ModuleInfo) + 8) && !m.get(0, 0) && !m.get(1, 8) && !m.get(-1, 8));
    // full: refused, and what was handed out stays where it is
    in.size = sizeof in;
    while (m.add(&in) >= 0) {}
    assert(m.count() == ModTable::kMax && m.get(0, 8) == a && !strcmp(a->name, "Alpha"));
}

// A caller's text is copied whole or cut, never to a length NameOk takes; a module whose Init crashed leaves nothing behind.
static void CrashedInit() {
    const std::string big(500, 'x');
    assert(!(const char*)Text(nullptr) && !strcmp(Text("abc"), "abc") && strlen(Text(big.c_str())) == 127 && !NameOk(Text(big.c_str()), kMaxName));
    static const uint32_t tbl[8] = {16, 1, 0, 0, 16, 1, 0, 0};
    Registry r;
    bool ch = false;
    Watcher w;
    int now = 0;
    assert(r.publish("half", 1, tbl, 16, "Bad", 16, 1) == kPubOk && r.publish("alias", 1, tbl + 1, 16, "OtherName", 16, 1) == kPubOk);
    assert(r.publish("fine", 1, tbl + 4, 16, "Good", 16, 1) == kPubOk && r.watch("half", Watch, nullptr, "Bad", &now) == 1);
    assert(r.acquire("fine", "BAD", &ch, &w) == 1 && r.acquire("fine", "Other", &ch, &w) == 2);
    std::vector<std::string> out;
    Image img;
    img.lo = (uintptr_t)tbl, img.hi = (uintptr_t)(tbl + 4);
    assert(img.has(tbl) && !img.has(tbl + 4));
    r.drop("bad", img, &out);
    assert(out.size() == 3 && !r.get("half", 1, nullptr) && !r.get("alias", 1, nullptr) && r.get("fine", 1, nullptr) == tbl + 4 && r.refs("fine") == 1);
    assert(r.publish("half", 1, tbl + 4, 16, "Next", 16, 1) == kPubOk);
}

int main() {
    CrashedInit();
    ModTable_();
    Services();
    Ledger_();
    Ticks();
    Ctx();
    puts("svc_test OK");
    return 0;
}

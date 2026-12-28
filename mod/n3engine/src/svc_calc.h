// svc_calc.h - pure rules of Core v4 tools (spec tools/README-tools.md): service registry + reference counts, the hook
// ownership ledger, the tick subscriber order, fight-context keys. No Windows calls: tests/svc_test.cpp.
// Thread safety is the caller's (core.cpp holds one mutex per registry); nothing here calls out.
#pragma once
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace n3svc {

inline bool NameOk(const char* s, size_t maxLen) {
    if (!s || !*s) return false;
    size_t n = strlen(s);
    if (n > maxLen) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c <= ' ' || c >= 0x7F) return false;
    }
    return true;
}
inline std::string Lower(const char* s) {
    std::string r(s ? s : "");
    for (auto& c : r) c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    return r;
}
constexpr size_t kMaxName = 47;

// A caller's text, copied before any lock is taken: a bad pointer then faults in the caller with every lock free. Longer than any
// name may be, so a too long one is still refused by NameOk.
class Text {
public:
    explicit Text(const char* s) : p_(s ? b_ : nullptr) {
        size_t n = 0;
        for (; s && n < sizeof b_ - 1 && s[n]; ++n) b_[n] = s[n];
        b_[n] = 0;
    }
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    operator const char*() const { return p_; }
private:
    char b_[128];
    const char* p_;
};
// Part of the image of one module.
struct Image {
    uintptr_t lo = 0, hi = 0;
    bool has(const void* p) const { return (uintptr_t)p >= lo && (uintptr_t)p < hi; }
};

// ---------------------------------------------------------------- services
enum PublishResult {
    kPubOk = 1,          // published
    kPubSame = 2,        // the same owner published the same table again (no change)
    kPubBadArgs = -1,    // name / owner / table missing or bad
    kPubTooSmall = -2,   // size < 8 (no header)
    kPubHdrMismatch = -3,  // version / size differ from the table's own header
    kPubTaken = -4,      // another owner (or another table) already holds the name
};

typedef void (*WatchFn)(void* ctx, int refs);
struct Watcher { WatchFn cb = nullptr; void* ctx = nullptr; };

struct Service {
    std::string owner;
    const void* table = nullptr;
    uint32_t version = 0, size = 0;
    std::map<std::string, int> users;  // lower user name -> 1 (acquired)
    std::string watchOwner;
    Watcher watch;
    bool telling = false, again = false;  // Registry::tell
};

class Registry {
public:
    // hdrSize / hdrVersion: what the table's own N3SvcHeader says (the caller reads it).
    int publish(const char* name, uint32_t version, const void* table, uint32_t size, const char* owner, uint32_t hdrSize,
                uint32_t hdrVersion) {
        if (!NameOk(name, kMaxName) || !NameOk(owner, 64) || !table) return kPubBadArgs;
        if (size < 8) return kPubTooSmall;
        if (hdrSize != size || hdrVersion != version) return kPubHdrMismatch;
        Service& s = svc_[Lower(name)];
        if (s.table) {
            if (s.table == table && Lower(owner) == Lower(s.owner.c_str()) && s.version == version && s.size == size) return kPubSame;
            return kPubTaken;
        }
        s.owner = owner;
        s.table = table;
        s.version = version;
        s.size = size;
        return kPubOk;
    }
    const void* get(const char* name, uint32_t minVersion, uint32_t* sizeOut) const {
        if (sizeOut) *sizeOut = 0;
        if (!NameOk(name, kMaxName)) return nullptr;
        auto it = svc_.find(Lower(name));
        if (it == svc_.end() || !it->second.table || it->second.version < minVersion) return nullptr;
        if (sizeOut) *sizeOut = it->second.size;
        return it->second.table;
    }
    const char* owner(const char* name) const {
        if (!NameOk(name, kMaxName)) return nullptr;
        auto it = svc_.find(Lower(name));
        return it == svc_.end() || !it->second.table ? nullptr : it->second.owner.c_str();
    }
    // Returns the new total, -1 on bad args. *changed = the total changed; *w = the watcher then (call it through tell).
    int acquire(const char* name, const char* user, bool* changed, Watcher* w) { return ref(name, user, true, changed, w); }
    int release(const char* name, const char* user, bool* changed, Watcher* w) { return ref(name, user, false, changed, w); }
    int refs(const char* name) const {
        if (!NameOk(name, kMaxName)) return 0;
        auto it = svc_.find(Lower(name));
        return it == svc_.end() ? 0 : (int)it->second.users.size();
    }
    // 1 = set (or replaced by the same owner), 0 = refused. *refsNow = the total to report once at registration.
    int watch(const char* name, WatchFn cb, void* ctx, const char* owner, int* refsNow) {
        if (!NameOk(name, kMaxName) || !NameOk(owner, 64) || !cb) return 0;
        Service& s = svc_[Lower(name)];
        if (s.watch.cb && Lower(owner) != Lower(s.watchOwner.c_str())) return 0;
        if (s.table && Lower(owner) != Lower(s.owner.c_str())) return 0;  // only the publisher watches its name
        s.watchOwner = owner;
        s.watch.cb = cb;
        s.watch.ctx = ctx;
        if (refsNow) *refsNow = (int)s.users.size();
        return 1;
    }
    // Who calls the watcher, and with which total. The callback runs outside the lock, so two changes at once could reach it in the wrong
    // order and leave a provider closed while it is in use. One thread at a time tells: the caller loops
    //     for (bool first = true; tell(name, first, &w, &refs); first = false) w.cb(w.ctx, refs);   (tell under the lock, cb outside)
    // A change that comes while another thread (or the callback itself) is telling is left to that one: it calls again with the total
    // of that moment. So the last call always carries the current total; totals in between may be skipped. false = nothing to do.
    bool tell(const char* name, bool first, Watcher* w, int* refs) {
        auto it = NameOk(name, kMaxName) ? svc_.find(Lower(name)) : svc_.end();
        if (it == svc_.end()) return false;
        Service& s = it->second;
        if (first && s.telling) {
            s.again = true;
            return false;
        }
        s.telling = s.watch.cb && (first || s.again);
        s.again = false;
        if (!s.telling) return false;
        *w = s.watch;
        *refs = (int)s.users.size();
        return true;
    }
    // A module whose Init faulted: what it published and watched is taken back (nobody may get a half-ready table, and another module
    // may publish the name), and it uses nothing any more. out: every name that changed; the caller tells their watchers.
    void drop(const char* owner, const Image& img, std::vector<std::string>* out) {
        const std::string me = Lower(owner);
        for (auto& kv : svc_) {
            Service& s = kv.second;
            bool hit = s.users.erase(me) != 0;
            if (s.table && (img.has(s.table) || Lower(s.owner.c_str()) == me)) {
                s.table = nullptr;
                s.version = s.size = 0;
                s.owner.clear();
                hit = true;
            }
            if (s.watch.cb && (img.has((const void*)s.watch.cb) || Lower(s.watchOwner.c_str()) == me)) {
                s.watch = Watcher();
                s.watchOwner.clear();
            }
            if (hit && out) out->push_back(kv.first);
        }
    }
    size_t count() const {
        size_t n = 0;
        for (auto& kv : svc_) n += kv.second.table ? 1 : 0;
        return n;
    }
    const std::map<std::string, Service>& all() const { return svc_; }

private:
    int ref(const char* name, const char* user, bool add, bool* changed, Watcher* w) {
        if (changed) *changed = false;
        if (w) *w = Watcher();
        if (!NameOk(name, kMaxName) || !NameOk(user, 64)) return -1;
        const std::string key = Lower(name);
        if (!add && !svc_.count(key)) return 0;
        Service& s = svc_[key];
        const size_t before = s.users.size();
        if (add) s.users[Lower(user)] = 1;
        else s.users.erase(Lower(user));
        const bool ch = s.users.size() != before;
        if (changed) *changed = ch;
        if (ch && w) *w = s.watch;
        return (int)s.users.size();
    }
    std::map<std::string, Service> svc_;
};

// ---------------------------------------------------------------- hook ownership ledger
struct Claim { uintptr_t lo, hi; std::string owner; };  // [lo, hi)

class Ledger {
public:
    // 1 = yours (new, or the same owner over an overlapping range), 0 = another owner overlaps (*other = its name), -1 = bad args.
    int claim(uintptr_t site, uint32_t len, const char* owner, std::string* other) {
        if (other) other->clear();
        if (!site || !len || len > 4096 || !NameOk(owner, 64) || site + len < site) return -1;
        const uintptr_t lo = site, hi = site + len;
        const std::string me = Lower(owner);
        bool same = false;
        for (auto& c : v_) {
            if (c.lo < hi && lo < c.hi) {
                if (Lower(c.owner.c_str()) != me) {
                    if (other) *other = c.owner;
                    return 0;
                }
                if (c.lo == lo && c.hi == hi) same = true;
            }
        }
        if (!same) v_.push_back({lo, hi, owner});
        return 1;
    }
    // Owner of the claim covering addr (stable pointer: claims are never removed; std::string data moves on vector growth,
    // so callers copy it or use ownerName() under the lock).
    const Claim* at(uintptr_t addr) const {
        for (auto& c : v_)
            if (addr >= c.lo && addr < c.hi) return &c;
        return nullptr;
    }
    size_t size() const { return v_.size(); }
    const std::vector<Claim>& all() const { return v_; }

private:
    std::vector<Claim> v_;
};

// ---------------------------------------------------------------- tick subscribers
typedef void (*TickFn)(void* ctx);
struct TickSub {
    int order = 0;
    std::string owner;
    uint32_t seq = 0;
    int handle = 0;
    TickFn fn = nullptr;
    void* ctx = nullptr;
    volatile long* gate = nullptr;
};
constexpr int kMaxTicks = 64;

class TickList {
public:
    // handle > 0, 0 = refused (bad args, table full, or the same fn+ctx already subscribed: returns that handle instead).
    int add(int order, TickFn fn, void* ctx, volatile long* gate, const char* owner) {
        if (!fn || !NameOk(owner, 64)) return 0;
        for (auto& s : v_)
            if (s.fn == fn && s.ctx == ctx) return s.handle;
        if (next_ > kMaxTicks) return 0;  // handles are never reused; at most kMaxTicks adds per session
        TickSub s;
        s.order = order;
        s.owner = owner;
        s.seq = seq_++;
        s.handle = next_++;
        s.fn = fn;
        s.ctx = ctx;
        s.gate = gate;
        v_.push_back(s);
        std::stable_sort(v_.begin(), v_.end(), [](const TickSub& a, const TickSub& b) {
            if (a.order != b.order) return a.order < b.order;
            const std::string la = Lower(a.owner.c_str()), lb = Lower(b.owner.c_str());
            if (la != lb) return la < lb;
            return a.seq < b.seq;
        });
        return s.handle;
    }
    bool remove(int handle) {
        for (size_t i = 0; i < v_.size(); ++i)
            if (v_[i].handle == handle) { v_.erase(v_.begin() + (ptrdiff_t)i); return true; }
        return false;
    }
    int drop(const char* owner, const Image& img) {  // a module whose Init faulted
        const std::string me = Lower(owner);
        const size_t before = v_.size();
        v_.erase(std::remove_if(v_.begin(), v_.end(), [&](const TickSub& s) { return img.has((const void*)s.fn) || Lower(s.owner.c_str()) == me; }), v_.end());
        return (int)(before - v_.size());
    }
    const std::vector<TickSub>& ordered() const { return v_; }

private:
    std::vector<TickSub> v_;
    uint32_t seq_ = 0;
    int next_ = 1;
};
// Run decision for one subscriber this frame: gate absent or non-zero, and not turned off after a fault.
inline bool TickShouldRun(const volatile long* gate, bool faulted) { return !faulted && (!gate || *gate != 0); }

// ---------------------------------------------------------------- fight context
class CtxStore {
public:
    bool set(const char* key, int64_t v) {
        if (!NameOk(key, kMaxName)) return false;
        m_[Lower(key)] = v;
        return true;
    }
    int64_t get(const char* key, int64_t def) const {
        if (!NameOk(key, kMaxName)) return def;
        auto it = m_.find(Lower(key));
        return it == m_.end() ? def : it->second;
    }
    size_t size() const { return m_.size(); }
    const std::map<std::string, int64_t>& all() const { return m_; }

private:
    std::map<std::string, int64_t> m_;
};

// ---------------------------------------------------------------- tick site (the game-thread pump call)
// The pump call's byte pattern (common/rvas_gen.h row 0x56529C, offset 0): an E8 call followed by mov rdx,rbx; call; mov rcx,[rip].
// Core resolves it with its own unique scan; the hit is the E8 itself.
constexpr const char* kTickPattern = "E8 ?? ?? ?? ?? 48 8B D3 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ??";
// What tick_state reports from (scan matches, site's first byte). matches: -1 = not scanned yet / image not readable.
// 1 hooked, 0 not yet, -1 not on this game version.
inline int TickStateFrom(int matches, int siteByte, int chainResult, int hcOk) {
    if (matches < 0) return 0;
    if (matches != 1) return -1;
    if (siteByte != 0xE8) return -1;
    return chainResult == hcOk ? 1 : -1;
}

}  // namespace n3svc

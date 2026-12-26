// bitflipguard_harness.cpp - BitFlipGuard offline test (../src/bitflipguard.cpp). Not a game test.
//   bitflipguard_harness.exe [part]            this program is "the game": the compiler's own std::map walks and the game's walk
//                                              instructions (bitflipguard_walks.asm) run on real std::map trees with wrong bits in them
//   bitflipguard_harness.exe dump <Nioh3.dump.exe>   the game's own iterator -- on such a tree, and every end check in its code
// Parts: rules, fuzz <seed>, threads. Prints ALL OK, exit 0.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <algorithm>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../src/bitflipguard.h"

extern "C" {
void* WalkFind(void* head, uint32_t key);
void* WalkPrev(void** it);
void* WalkLeftR12(void* node);
void* WalkParentRm(void* node);
void WalkNoAnchor(void* link);
void CompareOne(void* node);
int ReadOther(void* node);
void ReadKey(void* node);
void WriteNil(void* node);
}

namespace {

std::atomic<int> g_fail{0};
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            if (++g_fail <= 30) {                      \
                printf("FAIL %s:%d ", __FILE__, __LINE__); \
                printf(__VA_ARGS__);                   \
                printf("\n");                          \
            }                                          \
        }                                              \
    } while (0)

SRWLOCK g_logLock = SRWLOCK_INIT;
std::string g_log;
bool g_print = true;
void Log(const char* fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_print) printf("  log: %s\n", line);
    if (g_log.size() < 1 << 20) g_log += std::string(line) + "\n";
    ReleaseSRWLockExclusive(&g_logLock);
}
bool WaitLog(const char* s) {
    for (int i = 0; i < 100; ++i) {
        AcquireSRWLockShared(&g_logLock);
        const bool has = g_log.find(s) != std::string::npos;
        ReleaseSRWLockShared(&g_logLock);
        if (has) return true;
        Sleep(20);
    }
    return false;
}
std::atomic<long> g_told{0};
char g_last[96];
void OnRepair(long n, const char* last) {
    strcpy_s(g_last, last);
    g_told = n;
}

struct Node {
    Node *left, *parent, *right;
    uint8_t color, isnil;
    uint8_t pad[6];
    uint32_t key, pad2;
    uint64_t value;
};
static_assert(offsetof(Node, isnil) == 0x19 && offsetof(Node, key) == 0x20 && offsetof(Node, value) == 0x28, "the game's node");

using Map = std::map<uint32_t, uint64_t>;
Node* Head(const Map& m) { return *reinterpret_cast<Node* const*>(&m); }  // std::map = { head, size }
Node* At(Map::const_iterator it) { return *reinterpret_cast<Node**>(&it); }

bool Faults(uint64_t p) {  // a read there is an access violation
    if (p >= 0x7FFFFFFF0000) return true;
    if (p < 0x10000) return true;
    MEMORY_BASIC_INFORMATION mi;
    return !VirtualQuery(reinterpret_cast<void*>(p + 0x19), &mi, sizeof mi) || mi.State != MEM_COMMIT;
}

// "the memory reads right the second time": this handler runs before the guard's and puts the link right on the first fault.
thread_local uint64_t* t_link = nullptr;
thread_local uint64_t t_right = 0;
thread_local long t_faults = 0;
thread_local bool t_check = false;  // the last fault was an end check
LONG CALLBACK FirstLook(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    ++t_faults;
    bitflipguard::NilCheck k;
    const auto* at = reinterpret_cast<const uint8_t*>(ep->ExceptionRecord->ExceptionAddress);
    t_check = !Faults(reinterpret_cast<uint64_t>(at)) && bitflipguard::Decode(at, 8, &k);
    if (t_link) *t_link = t_right, t_link = nullptr;
    return EXCEPTION_CONTINUE_SEARCH;
}

template <class F>
bool Runs(F&& f) {  // false = the fault reached the game: a crash with its report
    __try {
        f();
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

struct Flip {  // one link with wrong bits, for a scope
    uint64_t *link, right;
    volatile uint64_t bad;  // in memory: the guard corrects every register that holds it, also one of ours
    Flip(Node*& l, uint64_t mask) : link(reinterpret_cast<uint64_t*>(&l)), right(*link), bad(right ^ mask) { *link = bad; }
    ~Flip() { *link = right; }
};

__declspec(noinline) uint32_t KeyOf(Map::const_iterator it, const Map& m) { return it == m.end() ? ~0u : it->first; }

std::wstring WriteIni(const wchar_t* name, const char* body) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    std::wstring p = std::wstring(dir) + std::to_wstring(GetCurrentProcessId()) + name;
    if (FILE* fp = _wfopen(p.c_str(), L"wb")) fputs(body, fp), fclose(fp);
    return p;
}

void Install(uintptr_t base) {
    const std::wstring on = WriteIni(L"bfg_on.ini", "[General]\r\n");  // no key = the default
    bitflipguard::StartInfo si;
    si.log = &Log, si.iniPath = on.c_str(), si.base = base, si.onRepair = &OnRepair;
    bitflipguard::Start(si);
    _wremove(on.c_str());
    CHECK(bitflipguard::Installed(), "not installed");
    AddVectoredExceptionHandler(1, &FirstLook);
}

// ---- rules ------------------------------------------------------------------------------------------------------------------
void Decoding() {
    using bitflipguard::Decode;
    bitflipguard::NilCheck k;
    struct { uint8_t b[8]; int n, base, reg; bool high; } good[] = {
        {{0x80, 0x78, 0x19, 0}, 4, 0, -1, false},          {{0x41, 0x80, 0x78, 0x19, 0}, 5, 8, -1, false},
        {{0x41, 0x80, 0x7C, 0x24, 0x19, 0}, 6, 12, -1, false}, {{0x45, 0x38, 0x48, 0x19}, 4, 8, 9, false},
        {{0x44, 0x38, 0x4A, 0x19}, 4, 2, 9, false},        {{0x38, 0x58, 0x19}, 3, 0, 3, false},
        {{0x38, 0x78, 0x19}, 3, 0, 3, true},               {{0x40, 0x38, 0x78, 0x19}, 4, 0, 7, false},
        {{0x45, 0x3A, 0x53, 0x19}, 4, 11, 10, false}};
    for (auto& g : good) {
        CHECK(Decode(g.b, 8, &k) && k.base == g.base && k.reg == g.reg && k.high == g.high && k.len == g.n, "decode %02X %02X %02X", g.b[0], g.b[1], g.b[2]);
        for (int n = 0; n < g.n; ++n) CHECK(!Decode(g.b, n, &k), "decoded %d of %d bytes", n, g.n);
    }
    const uint8_t bad[][8] = {{0x80, 0x78, 0x19, 1}, {0x80, 0x78, 0x18, 0}, {0x80, 0x70, 0x19, 0}, {0x80, 0xB8, 0x19, 0}, {0xC6, 0x40, 0x19, 0},
                              {0x80, 0x7C, 0x24, 0x19, 0}, {0x41, 0x80, 0x7C, 0x04, 0x19, 0}, {0x0F, 0xB6, 0x40, 0x19}, {0x39, 0x58, 0x19},
                              {0x80, 0x38, 0x19, 0}, {0x43, 0x80, 0x7C, 0x24, 0x19, 0}, {0xF0, 0x80, 0x78, 0x19, 0}};
    for (auto& b : bad) CHECK(!Decode(b, 8, &k), "accepted %02X %02X %02X", b[0], b[1], b[2]);
}

enum class Error { ReadOnce, InMemory };

// The wrong pointer: `mask` in the link while `walk` runs. Returns whether it came through, and checks what the guard says it did.
template <class F>
bool Case(const char* what, Node*& link, uint64_t mask, Error e, bool repaired, F&& walk) {
    Flip f(link, mask);
    if (!Faults(f.bad)) {
        printf("  %s: %016llX is readable here, left out\n", what, static_cast<uint64_t>(f.bad));
        return true;
    }
    if (e == Error::InMemory) bitflipguard::ResetForTest();  // each its own first sight of this link
    const long before = bitflipguard::Repairs();
    t_faults = 0;
    if (e == Error::ReadOnce) t_link = f.link, t_right = f.right;
    SetLastError(1234);
    const bool ran = Runs(walk);
    const DWORD err = GetLastError();
    t_link = nullptr;
    CHECK(t_faults > 0, "%s: nothing faulted", what);
    CHECK(ran == repaired, "%s: %s", what, ran ? "came through" : "crashed");
    CHECK(bitflipguard::Repairs() - before == (repaired ? 1 : 0), "%s: %ld repairs", what, bitflipguard::Repairs() - before);
    if (repaired) CHECK(err == 1234, "%s: the last error became %lu", what, err);
    if (repaired && e == Error::InMemory) CHECK(*f.link == f.bad, "%s: the first repair wrote to the tree", what);
    return ran;
}

// The bits of the two crashes, and one more of each kind. 36 and 40 stay an address, 57 and 47 do not.
const int kBits[] = {57, 36, 40, 47, 63};

void Shapes() {
    Map m;
    for (uint32_t i = 1; i <= 1026; ++i) m[i * 10] = i;  // the size of the tree of 15:19
    Node* const h = Head(m);
    Node* const root = h->parent;
    CHECK(h->isnil && root->parent == h && !root->isnil && root->left->parent == root, "the layout of this compiler's std::map");
    for (int bit : kBits)
        for (Error e : {Error::ReadOnce, Error::InMemory}) {
            bitflipguard::ResetForTest();
            const uint64_t mask = 1ull << bit;
            char w[96];
            snprintf(w, sizeof w, "bit %d %s", bit, e == Error::ReadOnce ? "read once" : "in memory");
            void* got = nullptr;
            // the search: root, a left link, a right link whose node is no longer in a register (15:19), a link to the end
            Case(w, h->parent, mask, e, true, [&] { got = WalkFind(h, 5000); });
            CHECK(got == At(m.find(5000)), "%s root", w);
            Node* a = root->left;
            const uint32_t below = a->left->key;
            Case(w, root->left, mask, e, true, [&] { got = WalkFind(h, below); });
            CHECK(got == At(m.find(below)), "%s left", w);
            const uint32_t deep = a->right->right->key;
            Case(w, a->right->right, mask, e, true, [&] { got = WalkFind(h, deep); });
            CHECK(got == At(m.find(deep)), "%s right", w);
            Node* least = h->left;
            Case(w, least->left, mask, e, true, [&] { got = WalkFind(h, 1); });
            CHECK(got == least, "%s end", w);
            // the iterator: right link, then left links (two registers hold the pointer), up over parent links, onto the head
            void* it = root->parent;  // --end() is not this function's job; from the root's right side down
            Node* n = root;
            it = n;
            Node* prev = At(std::prev(m.find(n->key)));
            Case(w, n->right, mask, e, true, [&] { it = n; WalkPrev(&it); });  // the game's -- on a reversed tree: it goes right, then left
            Node* succ = At(std::next(m.find(n->key)));
            CHECK(it == succ && prev, "%s iterator down", w);
            Node* mid = n->right->left;
            Case(w, mid->left, mask, e, true, [&] { it = n; WalkPrev(&it); });
            CHECK(it == succ, "%s iterator down, two registers", w);
            Node* leaf = succ;
            while (!leaf->right->isnil) leaf = leaf->right;
            Node* last = h->right;
            Case(w, leaf->parent, mask, e, true, [&] { it = leaf; WalkPrev(&it); });
            Node* want = At(std::next(m.find(leaf->key)));
            CHECK(it == want, "%s iterator up", w);
            Case(w, last->right, mask, e, true, [&] { it = last; WalkPrev(&it); });
            CHECK(it == h, "%s iterator to the end", w);
            // the other encodings
            Case(w, root->left, mask, e, true, [&] { got = WalkLeftR12(root); });
            CHECK(got == a, "%s r12", w);
            Case(w, a->parent, mask, e, true, [&] { got = WalkParentRm(a); });
            CHECK(got == root, "%s cmp reg, mem", w);
            Case(w, root->parent, mask, e, true, [&] { got = WalkParentRm(root); });
            CHECK(got == h, "%s parent of the root", w);
            // left to crash: nothing of the tree in a register, other instructions, a write
            Case(w, a->left, mask, e, false, [&] { WalkNoAnchor(&a->left); });
            Case(w, a->left, mask, e, false, [&] { CompareOne(a); });
            Case(w, a->left, mask, e, false, [&] { ReadOther(a); });
            Case(w, a->left, mask, e, false, [&] { ReadKey(a); });
            Case(w, a->left, mask, e, false, [&] { WriteNil(a); });
        }
    // the same function outside the game's code (a mod, a copy elsewhere): not touched
    auto* copy = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    const uint8_t left[] = {0x48, 0x8B, 0x01, 0x80, 0x78, 0x19, 0x00, 0xC3};  // mov rax,[rcx] ; cmp byte [rax+19h],0 ; ret
    memcpy(copy, left, sizeof left);
    bitflipguard::ResetForTest();
    Case("code outside the game", root->left, 1ull << 57, Error::InMemory, false, [&] { reinterpret_cast<void (*)(void*)>(copy)(root); });
}

void MoreBits() {
    Map m;
    for (uint32_t i = 1; i <= 300; ++i) m[i] = i;
    Node* const h = Head(m);
    Node* const a = h->parent->left;
    bitflipguard::ResetForTest();
    for (uint64_t mask : {1ull << 57 | 1ull << 40, 1ull << 57 | 1ull << 5, 1ull << 41 | 1ull << 36, 7ull << 55, 0xFFull << 56, 1ull << 57 | 1ull << 63})
        for (Error e : {Error::ReadOnce, Error::InMemory})
            Case("more than one bit", a->right, mask, e, false, [&] { WalkFind(h, a->right->key); });
}

// The tree the wrong pointer leads to must be a whole one: every damaged neighbour means no repair.
void BrokenTrees() {
    Map m;
    for (uint32_t i = 1; i <= 100; ++i) m[i] = i;
    Node* const h = Head(m);
    Node* const root = h->parent;
    Node* const a = root->left;
    const uint64_t mask = 1ull << 57;
    bitflipguard::ResetForTest();
    auto broken = [&](const char* what, auto& field, auto value) {
        const auto was = field;
        field = value;
        Case(what, root->left, mask, Error::InMemory, false, [&] { WalkLeftR12(root); });
        field = was;
    };
    Node fake = *a;
    broken("the node's parent is another node", a->parent, a->left);
    broken("the node's parent is null", a->parent, static_cast<Node*>(nullptr));
    broken("the colour is no colour", a->color, static_cast<uint8_t>(0x77));
    broken("isnil is no flag", a->isnil, static_cast<uint8_t>(9));
    broken("the root does not belong to the head", h->parent, &fake);
    Case("whole again", root->left, mask, Error::InMemory, true, [&] { WalkLeftR12(root); });
    // freed: the node's page is gone
    auto* page = static_cast<Node*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    Node parent = {page, root, h, 1, 0};
    VirtualFree(page, 0, MEM_RELEASE);
    CHECK(!Runs([&] { WalkLeftR12(&parent); }), "a freed node came through");
    // a random value and a small number
    for (uint64_t v : {0x20ull, 0x3F8000003F800000ull, 0xCDCDCDCDCDCDCDCDull, 0xFFFFFFFFFFFFFFFFull, 0xFFFF800000000000ull}) {
        Node* const was = root->left;
        root->left = reinterpret_cast<Node*>(v);
        CHECK(!Runs([&] { WalkLeftR12(root); }), "%016llX came through", v);
        root->left = was;
    }
    CHECK(bitflipguard::Repairs() == 1, "%ld repairs", bitflipguard::Repairs());  // the whole tree's
}

// Two nodes of one tree that are both one bit away: which one is meant cannot be known.
void TwoAnswers() {
    auto at = [](uint64_t a) { return static_cast<Node*>(VirtualAlloc(reinterpret_cast<void*>(a), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); };
    const uint64_t base = 0x230000000000;
    Node *h = at(base), *a = at(base + 0x10000), *b = at((base + 0x10000) ^ (1ull << 36) ^ (1ull << 37)), *r = at(base + 0x20000);
    CHECK(h && a && b && r, "no memory at the fixed addresses");
    if (!h || !a || !b || !r) return;
    *h = {a, r, b, 1, 1};
    *r = {a, h, b, 1, 0, {}, 50};
    *a = {h, r, h, 1, 0, {}, 20};
    *b = {h, r, h, 1, 0, {}, 80};
    bitflipguard::ResetForTest();
    void* got = nullptr;
    for (Error e : {Error::ReadOnce, Error::InMemory}) {
        Case("two answers", r->left, 1ull << 36, e, false, [&] { got = WalkFind(h, 20); });
        Case("two answers", r->right, 1ull << 36, e, false, [&] { got = WalkFind(h, 80); });
        Case("one answer", r->left, 1ull << 38, e, true, [&] { got = WalkFind(h, 20); });
        CHECK(got == a, "one answer");
    }
    // an empty tree: the head points at itself
    *h = {h, h, h, 1, 1};
    Case("empty tree", h->parent, 1ull << 57, Error::ReadOnce, true, [&] { got = WalkFind(h, 20); });
    Case("empty tree", h->parent, 1ull << 57, Error::InMemory, true, [&] { got = WalkFind(h, 20); });
    CHECK(got == h, "empty tree");
}

// The value stays wrong: the first repair leaves the tree alone, the second puts the link right, the third walk does not fault.
void Persistent() {
    Map m;
    for (uint32_t i = 1; i <= 500; ++i) m[i] = i;
    Node* const h = Head(m);
    Node* const a = h->parent->left;
    struct { const char* what; Node** link; uint32_t key; } cases[] = {{"right link", &a->right->right, a->right->right->key}, {"link to the end", &h->left->left, 0}};
    for (auto& c : cases) {
        bitflipguard::ResetForTest();
        Flip f(*c.link, 1ull << 57);
        void* const want = c.key ? static_cast<void*>(reinterpret_cast<Node*>(f.right)) : h->left;
        for (int i = 0; i < 5; ++i) {
            void* got = nullptr;
            t_faults = 0;
            CHECK(Runs([&] { got = WalkFind(h, c.key); }) && got == want, "%s: walk %d", c.what, i);
            CHECK(t_faults == (i < 2 ? 1 : 0), "%s: walk %d faulted %ld times", c.what, i, t_faults);
            CHECK(*f.link == (i < 1 ? f.bad : f.right), "%s: the link after walk %d", c.what, i);
        }
        CHECK(bitflipguard::Repairs() == 2 && bitflipguard::WrittenBack() == 1, "%s: %ld repairs, %ld written", c.what, bitflipguard::Repairs(), bitflipguard::WrittenBack());
    }
    CHECK(WaitLog("corrected there too"), "no line about the write");
}

void Cap() {
    Map m;
    for (uint32_t i = 1; i <= 500; ++i) m[i] = i;
    Node* const a = Head(m)->parent->left;
    bitflipguard::ResetForTest();
    for (long i = 0; i < bitflipguard::kMax; ++i) Case("below the cap", a->left, 1ull << 57, Error::ReadOnce, true, [&] { WalkLeftR12(a); });
    for (int i = 0; i < 3; ++i) Case("above the cap", a->left, 1ull << 57, Error::ReadOnce, false, [&] { WalkLeftR12(a); });
    CHECK(WaitLog("No more repairs this session"), "no line about the cap");
    for (int i = 0; i < 100 && g_told != bitflipguard::kMax; ++i) Sleep(20);
    CHECK(g_told == bitflipguard::kMax && strstr(g_last, "rax") == nullptr && strstr(g_last, "r12 bit 57, memory right on re-read"), "told %ld '%s'", g_told.load(), g_last);
}

// ---- fuzz: any link of any tree, any bit, the compiler's own find / lower_bound / ++ / -- ------------------------------------
__declspec(noinline) bool Walk(int kind, const Map& m, Map::const_iterator from, uint32_t key, uint32_t* out) {
    return Runs([&] {
        switch (kind) {
        case 0: *out = KeyOf(m.find(key), m); break;
        case 1: *out = KeyOf(m.lower_bound(key), m); break;
        case 2: *out = KeyOf(m.upper_bound(key), m); break;
        case 3: *out = KeyOf(std::next(from), m); break;
        case 4: *out = KeyOf(std::prev(from), m); break;
        case 5: { void* p = WalkFind(Head(m), key); *out = p == Head(m) ? ~0u : static_cast<Node*>(p)->key; break; }
        }
    });
}
bool InMap(const Map& m, uint64_t a) {
    for (auto it = m.begin(); it != m.end(); ++it)
        if (reinterpret_cast<uint64_t>(At(it)) == a) return true;
    return reinterpret_cast<uint64_t>(Head(m)) == a;
}
uint64_t ParentAt(uint64_t a) {
    uint64_t p = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a + 8), &p, 8, nullptr) ? p : 0;
}
int OneBit(uint64_t a, uint64_t b) { return a != b && !((a ^ b) & ((a ^ b) - 1)); }
void Fuzz(uint32_t seed) {
    std::mt19937_64 rng(seed);
    static const char* const kKind[6] = {"find", "lower_bound", "upper_bound", "++", "--", "the game's lower_bound"};
    long faults[6] = {}, fixed[6] = {}, two[6] = {}, lost[6] = {}, again[6] = {}, refused[6] = {}, wrong = 0;
    // 15 s, and longer on a busy PC until every kind had enough faults to judge; after 120 s too few of them are a failure (below)
    const DWORD t0 = GetTickCount();
    const auto few = [&] { return *std::min_element(faults, faults + 6) <= 200; };
    g_print = false;
    while (GetTickCount() - t0 < (few() ? 120000u : 15000u)) {
        Map m;
        const uint32_t n = 1 + static_cast<uint32_t>(rng() % (rng() % 4 ? 60 : 3000));
        for (uint32_t i = 0; i < n; ++i) m[static_cast<uint32_t>(rng() % 100000) + 1] = i;
        for (int t = 0; t < 400; ++t) {
            if (t % 32 == 0) bitflipguard::ResetForTest();
            const int kind = static_cast<int>(rng() % 6);
            const uint32_t key = static_cast<uint32_t>(rng() % 100002);
            auto from = m.lower_bound(key);
            if (from == m.end()) from = m.begin();
            if (kind == 4 && from == m.begin()) continue;
            uint32_t want = 0, got = 0;
            if (!Walk(kind, m, from, key, &want)) { CHECK(false, "the whole tree faults"); break; }
            // a link near the path of this walk
            Node* x = kind == 3 || kind == 4 ? At(from) : Head(m);
            for (int up = static_cast<int>(rng() % 4); (kind == 3 || kind == 4) && up && !x->isnil; --up) x = x->parent;
            for (int d = static_cast<int>(rng() % 14); d; --d) {
                Node* nx = x->isnil ? x->parent : kind == 3 ? (x == At(from) ? x->right : x->left) : kind == 4 ? (x == At(from) ? x->left : x->right) : x->key < key ? x->right : x->left;
                if (nx->isnil) break;
                x = nx;
            }
            Node** const links[3] = {&x->left, &x->parent, &x->right};
            const int side = static_cast<int>(rng() % 3), bit = static_cast<int>(rng() % 64);
            const bool once = rng() & 1;
            Flip f(*links[side], 1ull << bit);
            if (!Faults(f.bad)) continue;
            t_faults = 0;
            if (once) t_link = f.link, t_right = f.right;
            const bool ran = Walk(kind, m, from, key, &got);
            t_link = nullptr;
            if (!t_faults) continue;  // not on the path
            ++faults[kind];
            if (!ran) {  // right only when two nodes of this tree are one bit away from the wrong address, or the link was read again
                *f.link = f.right;
                int near_ = OneBit(reinterpret_cast<uint64_t>(Head(m)), f.bad);
                for (auto it = m.begin(); it != m.end(); ++it) near_ += OneBit(reinterpret_cast<uint64_t>(At(it)), f.bad);
                // a freed node of an earlier tree can still say that it belongs below this link
                for (int b = 3; b < 47; ++b) {
                    const uint64_t v = f.bad ^ 1ull << b;
                    if (v != f.right && !(v & 7) && !InMap(m, v) && ParentAt(v) == reinterpret_cast<uint64_t>(x)) ++near_;
                }
                ++(near_ > 1 ? two : once ? lost : t_check ? refused : again)[kind];
                continue;
            }
            if (got == want) ++fixed[kind];
            else ++wrong;
        }
    }
    g_print = true;
    long all = 0, ok = 0;
    for (int i = 0; i < 6; ++i) {
        printf("  %-22s %6ld faults, %6ld went on with the right answer; left to crash: %ld two possible answers, %ld read once, %ld in memory, %ld in memory and read again without a check\n", kKind[i],
               faults[i], fixed[i], two[i], lost[i], refused[i], again[i]);
        CHECK(!refused[i], "%s: %ld errors in memory were not repaired", kKind[i], refused[i]);
        CHECK(!lost[i], "%s: %ld errors that were read once were not repaired", kKind[i], lost[i]);
        all += faults[i], ok += fixed[i];
        CHECK(faults[i] > 200, "%s: only %ld faults", kKind[i], faults[i]);
    }
    printf("  together %ld faults, %ld repaired (%.1f %%), %ld wrong answers\n", all, ok, all ? 100.0 * ok / all : 0, wrong);
    CHECK(!wrong, "%ld walks went on with a wrong answer", wrong);
    // some of the compiler's loops check a link and then read it again, without a check: with the wrong value still in memory that crashes
    CHECK(!again[5], "the game's own search shape reads a link again: %ld", again[5]);
    CHECK(ok > all * 99 / 100, "only %ld of %ld repaired", ok, all);
}

// ---- threads: many walk one tree while one link after another holds a wrong bit ----------------------------------------------
void Threads() {
    Map m;
    for (uint32_t i = 1; i <= 1026; ++i) m[i * 7] = i;
    Node* const h = Head(m);
    std::vector<Node*> nodes;
    for (auto it = m.begin(); it != m.end(); ++it) nodes.push_back(At(it));
    std::atomic<bool> stop{false};
    std::atomic<long> walks{0}, crashed{0}, wrong{0}, faults{0};
    g_print = false;
    std::atomic<long> done[10] = {};
    std::vector<std::thread> th;
    for (int t = 0; t < 10; ++t)
        th.emplace_back([&, t] {
            std::mt19937 rng(t);
            while (!stop) {
                const uint32_t i = rng() % 1026;
                void* got = nullptr;
                if (!Runs([&] { got = WalkFind(h, (i + 1) * 7); })) ++crashed;
                else if (got != nodes[i]) ++wrong;
                ++walks;
                ++done[t];
            }
            faults += t_faults;
        });
    std::mt19937_64 rng(99);
    long rounds = 0, flips = 0;
    const DWORD end = GetTickCount() + 15000;
    while (GetTickCount() < end) {
        // the bad value stays until a thread has written it back or this one takes it away; at most 10 threads x 2 faults on a link
        Node* x = nodes[rng() % nodes.size()];
        volatile LONG64* link = reinterpret_cast<volatile LONG64*>(rng() & 1 ? &x->left : &x->right);
        const LONG64 right = *link, bad = right ^ static_cast<LONG64>(1ull << (rng() % 28 + 36));
        if (!Faults(static_cast<uint64_t>(bad))) continue;
        ++flips;
        InterlockedExchange64(link, bad);
        for (int i = 0; i < 2000 && *link == bad; ++i) YieldProcessor();
        InterlockedCompareExchange64(link, right, bad);
        CHECK(*link == right, "a link holds a third value");
        // one error at a time: every thread ends the walk that may have met this one
        for (auto& d : done)
            for (const long was = d; d < was + 2;) YieldProcessor();
        if (bitflipguard::Repairs() > 40) {
            bitflipguard::ResetForTest();
            ++rounds;
        }
    }
    stop = true;
    for (auto& t : th) t.join();
    g_print = true;
    printf("  10 threads: %ld walks, %ld flipped links, %ld faults, %ld crashed, %ld wrong answers, the repairs were counted from 0 again %ld times\n", walks.load(), flips,
           faults.load(), crashed.load(), wrong.load(), rounds);
    CHECK(faults > 100, "only %ld faults", faults.load());
    CHECK(!crashed && !wrong, "%ld crashed, %ld wrong", crashed.load(), wrong.load());
    // all at the same link at once, like the two threads of 15:19
    g_print = false;
    long together = 0;
    for (int round = 0; round < 200; ++round) {
        bitflipguard::ResetForTest();
        Node* const a = h->parent->left->right;
        Flip f(a->right, 1ull << 57);
        std::atomic<int> ready{0}, ok{0};
        std::vector<std::thread> tt;
        for (int t = 0; t < 8; ++t)
            tt.emplace_back([&] {
                ++ready;
                while (ready < 8) YieldProcessor();
                void* got = nullptr;
                if (Runs([&] { got = WalkFind(h, reinterpret_cast<Node*>(f.right)->key); }) && got == reinterpret_cast<Node*>(f.right)) ++ok;
            });
        for (auto& t : tt) t.join();
        CHECK(ok == 8, "%d of 8 threads came through", ok.load());
        together += bitflipguard::Repairs() > 1;
    }
    printf("  8 threads on one wrong link, 200 rounds: more than one thread faulted in %ld\n", together);
    CHECK(together > 0, "the threads never faulted together");
}

void Speed() {
    Map m;
    for (uint32_t i = 1; i <= 1026; ++i) m[i] = i;
    Node* const a = Head(m)->parent->left;
    g_print = false;
    for (int bit : {57, 40}) {
        LARGE_INTEGER f, s, e;
        QueryPerformanceFrequency(&f);
        LONGLONG sum = 0;
        for (int i = 0; i < 2000; ++i) {
            if (i % 50 == 0) bitflipguard::ResetForTest();
            Flip fl(a->left, 1ull << bit);
            t_link = fl.link, t_right = fl.right;
            QueryPerformanceCounter(&s);
            Runs([&] { WalkLeftR12(a); });
            QueryPerformanceCounter(&e);
            sum += e.QuadPart - s.QuadPart;
        }
        printf("  one repair of bit %d takes %.0f us\n", bit, 1e6 * static_cast<double>(sum) / static_cast<double>(f.QuadPart) / 2000);
    }
    g_print = true;
}

void Off() {
    const std::wstring off = WriteIni(L"bfg_off.ini", "[General]\r\nBitFlipGuard = 0\r\n");
    bitflipguard::StartInfo si;
    si.log = &Log, si.iniPath = off.c_str(), si.base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    bitflipguard::Start(si);
    _wremove(off.c_str());
    CHECK(!bitflipguard::Installed() && WaitLog("BITFLIPGUARD: off"), "ini 0 installed it");
    Map m;
    for (uint32_t i = 1; i <= 50; ++i) m[i] = i;
    Flip f(Head(m)->parent->left, 1ull << 57);
    CHECK(!Runs([&] { WalkFind(Head(m), 1); }), "without the guard the walk has to crash");
}

// ---- the game's own code -----------------------------------------------------------------------------------------------------
int Dump(const char* path) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER sz{};
    if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &sz)) return printf("FAIL cannot open %s\n", path), 2;
    auto* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, static_cast<size_t>(sz.QuadPart), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD got = 0;
    if (!img || !ReadFile(f, img, static_cast<DWORD>(sz.QuadPart), &got, nullptr) || got != sz.QuadPart) return printf("FAIL cannot read %s\n", path), 2;
    CloseHandle(f);
    Install(reinterpret_cast<uintptr_t>(img));
    // every byte position of the code sections, for the runner: it checks which of them are instructions
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img + reinterpret_cast<const IMAGE_DOS_HEADER*>(img)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    // the iterator function of the crash at 00:40 and the search of 15:19, by their bytes
    const uint8_t it[] = {0x48, 0x8B, 0x01, 0x45, 0x33, 0xC9, 0x48, 0x8B, 0x50, 0x10, 0x44, 0x38, 0x4A, 0x19, 0x74, 0x1C, 0x48, 0x8B, 0x50, 0x08,
                          0x44, 0x38, 0x4A, 0x19, 0x75, 0x2A, 0x48, 0x3B, 0x42, 0x10, 0x75, 0x24, 0x48, 0x89, 0x11};
    const uint8_t find[] = {0x48, 0x8B, 0xD0, 0x48, 0x8B, 0x00, 0x80, 0x78, 0x19, 0x00, 0x74, 0xE7};
    uint8_t* fn = nullptr;
    int searches = 0;
    printf("SITES");
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint32_t end = s[i].VirtualAddress + s[i].Misc.VirtualSize;
        for (uint32_t a = s[i].VirtualAddress; a + 40 < end && a + 40 < static_cast<uint32_t>(sz.QuadPart); ++a) {
            bitflipguard::NilCheck k;
            if (bitflipguard::Decode(img + a, 8, &k)) printf(" %X:%d", a, k.base);
            if (img[a] == 0x48 && !memcmp(img + a, it, sizeof it)) fn = img + a;
            if (img[a] == 0x48 && !memcmp(img + a, find, sizeof find)) ++searches;
        }
    }
    printf("\n");
    printf("  the search loop of 15:19 is in the code %d times\n", searches);
    CHECK(fn != nullptr, "the game's iterator function was not found");
    if (!fn) return 1;
    Map m;
    for (uint32_t i = 1; i <= 700; ++i) m[i] = i;
    std::vector<Node*> nodes;
    for (auto i = m.begin(); i != m.end(); ++i) nodes.push_back(At(i));
    const auto step = reinterpret_cast<void* (*)(void**)>(fn);
    g_print = false;
    long faults = 0, ok = 0;
    for (size_t i = 0; i + 1 < nodes.size(); ++i)
        for (int bit : kBits) {
            for (Node** link : {&nodes[i]->right, &nodes[i]->parent, &nodes[i]->right->left, &nodes[i]->right->left->left}) {
                if (nodes[i]->right->isnil && link != &nodes[i]->right && link != &nodes[i]->parent) continue;
                if (*link == &*nodes[i]) continue;
                bitflipguard::ResetForTest();
                Flip fl(*link, 1ull << bit);
                if (!Faults(fl.bad)) continue;
                t_faults = 0;
                void* p = nodes[i];
                const bool ran = Runs([&] { step(&p); });
                if (!t_faults) continue;
                ++faults;
                if (ran && p == nodes[i + 1]) ++ok;
            }
        }
    g_print = true;
    printf("  the game's own iterator function: %ld faults, %ld went on with the right answer\n", faults, ok);
    CHECK(faults > 1000 && ok == faults, "%ld of %ld", ok, faults);
    return g_fail ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string part = argc > 1 ? argv[1] : "rules";
    if (part == "dump") {
        if (argc < 3) return 2;
        Dump(argv[2]);
    } else {
        if (part == "rules") Off();
        Install(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
        if (part == "rules") {
            Decoding();
            g_print = false;
            Shapes();
            MoreBits();
            BrokenTrees();
            TwoAnswers();
            Persistent();
            Cap();
            Speed();
            AcquireSRWLockShared(&g_logLock);
            printf("  first lines of the log:\n%.1500s\n", g_log.c_str());
            ReleaseSRWLockShared(&g_logLock);
        } else if (part == "fuzz") Fuzz(argc > 2 ? static_cast<uint32_t>(atoi(argv[2])) : 1);
        else if (part == "threads") Threads();
    }
    if (g_fail) return printf("%d FAILED\n", g_fail.load()), 1;
    printf("ALL OK\n");
    return 0;
}

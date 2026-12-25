// uimirror_harness.cpp - UQ: runs the game's own UiQuadBuild (3.00.02: 470398), stock and with uimirror's hooks, and compares the vertex
// buffer. What the builder calls (buffers, UI elements) is played by the functions below. Run by run_uimirror_harness.py. Not a game test.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../../perf/uimirror.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"

namespace {
int g_fail = 0;
#define CHECK(c) do { if (!(c)) { if (g_fail++ < 10) printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
std::string g_text;
void Log(const char* f, ...) {
    char b[2048];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_text += std::string(b) + "\n";
}

constexpr uint32_t kQuad = 0xB0, kSize = 4u << 20;
template <class T> void Put(uint8_t* p, size_t at, T v) { memcpy(p + at, &v, sizeof v); }
template <class T> T Get(const uint8_t* p, size_t at) { T v; memcpy(&v, p + at, sizeof v); return v; }

struct Scene;
struct Element {           // one UI element = one quad; also its own list node and producer
    void** vt;
    float opacity;
    uint32_t seed;
    bool fails;
};
struct Node { uint8_t* prev; void* next; Element* element; void* producer; };
struct Producer { void** vt; Element* element; Scene* scene; };
struct Group { uint32_t zero, count; };

struct Scene {
    alignas(16) uint8_t obj[0x400] = {};
    alignas(16) uint8_t vb[0x100] = {}, ib[0x100] = {};
    void* pair[2];
    uint8_t* gpu = nullptr;    // the vertex buffer: write-combined, like the game's
    std::vector<uint8_t> index = std::vector<uint8_t>(4096);
    std::vector<Element> elements;
    std::vector<Node> nodes;
    std::vector<Producer> producers;
    std::vector<Group> groups;
    bool noIndex = false, noCount = false;
    Scene() { gpu = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!gpu) exit(2); }
    ~Scene() { VirtualFree(gpu, 0, MEM_RELEASE); }
    Scene(const Scene&) = delete;
};

// ---- the game's side
void* BufferPair(void** p) { return p; }                                                     // 77D634([obj+1E0])
Scene* Of(void* buffer) { return *(Scene**)((uint8_t*)buffer + 0x80); }
uint64_t MapVertex(void* b, void** out, uint64_t, uint64_t, uint64_t) { *out = Of(b)->gpu; return 1; }
uint64_t MapIndex(void* b, void** out, uint64_t, uint64_t, uint64_t) { Scene* s = Of(b); *out = s->noIndex ? nullptr : s->index.data(); return 1; }
uint64_t Unmap(void*, uint64_t, uint64_t, uint64_t) { return 1; }
Scene* SceneOf(uint8_t* container) { return Get<Scene*>(container, 8); }                      // [obj+108h]: the builder does not read it
uint32_t GroupCount(uint8_t* container) { return (uint32_t)SceneOf(container)->groups.size(); }
void* GroupAt(uint8_t* container, uint32_t i) { return &SceneOf(container)->groups[i]; }
uint32_t ElementKind(Element*) { return 0; }
float ElementOpacity(Element* e) { return e->opacity; }
bool Produce(Producer* p, void*) {
    if (p->element->fails) return false;
    Scene* s = p->scene;
    uint8_t* at = Get<uint8_t*>(s->obj, 0x358);
    uint32_t v = p->element->seed;
    for (uint32_t i = 0; i < kQuad; i += 4) { v = v * 1664525u + 1013904223u; Put(at, i, v); }
    Put(s->obj, 0x358, at + kQuad);
    if (!s->noCount) Put(s->obj, 0x39C, Get<uint32_t>(s->obj, 0x39C) + kQuad);
    return true;
}
void* g_containerVt[4] = {nullptr, (void*)&GroupAt, nullptr, (void*)&GroupCount};
void* g_elementVt[0x13];
void* g_producerVt[1] = {(void*)&Produce};

void Fill(Scene& s, uint32_t seed, uint32_t quads, bool fails) {
    std::mt19937 r(seed);
    s.elements.assign(quads, {}); s.nodes.assign(quads, {}); s.producers.assign(quads, {}); s.groups.clear();
    for (uint32_t left = quads; left;) { const uint32_t n = 1 + (uint32_t)(r() % left); s.groups.push_back({0, n}); left -= n; }
    for (uint32_t i = 0; i < quads; ++i) {
        s.elements[i] = {g_elementVt, r() % 3 ? (float)(r() % 256) / 255.0f : 1.0f, (uint32_t)r(), fails && i == quads / 2};
        s.producers[i] = {g_producerVt, &s.elements[i], &s};
        s.nodes[i] = {nullptr, i + 1 < quads ? (void*)&s.nodes[i + 1] : (void*)(s.obj + 0x60), &s.elements[i], &s.producers[i]};
    }
}
bool Build(Scene& s, uint8_t* fn) {
    memset(s.obj, 0, sizeof s.obj);
    Put(s.obj, 0x28, s.nodes.empty() ? (void*)(s.obj + 0x60) : (void*)s.nodes.data());
    Put(s.obj, 0x100, (void*)g_containerVt);
    Put(s.obj, 0x108, &s);
    s.pair[0] = s.vb; s.pair[1] = s.ib;
    Put(s.obj, 0x1E0, (void*)s.pair);
    Put(s.vb, 0x58, (uint64_t)kSize); Put(s.vb, 0x80, &s);
    Put(s.ib, 0x48, (uint32_t)4096); Put(s.ib, 0x80, &s);
    return ((bool (*)(void*, void*))(void*)fn)(s.obj, nullptr);
}

uint8_t* Load(const char* path) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") || !f) exit(2);
    _fseeki64(f, 0, SEEK_END);
    const size_t n = (size_t)_ftelli64(f);
    rewind(f);
    uint8_t* m = (uint8_t*)VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m || fread(m, 1, n, f) != n) exit(2);
    fclose(f);
    return m;
}
void Replace(uint8_t* fn, const void* with) {
    memcpy(fn, "\xFF\x25\0\0\0\0", 6);
    memcpy(fn + 6, &with, 8);
}
uint8_t* Callee(uint8_t* call) { CHECK(call[0] == 0xE8); return call + 5 + Get<int32_t>(call, 1); }

uint8_t g_ui[0x400];  // [the UI global]: +368h = opacity pass on
uint8_t* Prepare(uint8_t* img) {
    uint8_t* map = img + Grva(0x1CD74A);
    uint8_t* fn = map - 0xB7;
    CHECK(!memcmp(fn, "\x48\x89\x5C\x24\x18\x48\x89\x4C\x24\x08", 10));
    Replace(Callee(fn + 0x34), (void*)&BufferPair);
    Replace(Callee(fn + 0xF0), (void*)&MapIndex);
    Replace(Callee(fn + 0x331), (void*)&Unmap);
    Replace(Callee(map), (void*)&MapVertex);
    Replace(Callee(img + Grva(0x1CD949)), (void*)&Unmap);
    void* ui = g_ui;
    memcpy(img + Grva(0x4BD0AC0), &ui, 8);
    return fn;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    for (void*& f : g_elementVt) f = (void*)&ElementKind;
    g_elementVt[8] = (void*)&ElementOpacity;
    g_ui[0x368] = 1;
    uint8_t *stockImg = Load(argv[1]), *img = Load(argv[1]);
    gamerva::Init((uintptr_t)img, false, &Log);  // every address by pattern
    for (uint32_t a : {0x4FD84u, 0x4FBD4u, 0x1CD74Au, 0x1CD949u, 0x4BD0AC0u}) CHECK(Grva(a) != 0);
    if (g_fail) return 1;
    uint8_t *stock = Prepare(stockImg), *mine = Prepare(img);
    wchar_t ini[MAX_PATH], dir[MAX_PATH], skip[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, ini, MAX_PATH);
    GetTempPathW(MAX_PATH, dir);
    swprintf(skip, MAX_PATH, L"%suq_%lu.txt", dir, GetCurrentProcessId());
    PSkip_SetPathForTest(skip);

    // the calls are changed while a thread runs the builder
    std::atomic<bool> stop{false};
    std::atomic<uint32_t> runs{0}, wrong{0};
    std::thread busy([&] {
        Scene s, t;
        for (uint32_t k = 1; !stop; ++k) {
            Fill(s, k, 40, k % 5 == 0); Fill(t, k, 40, k % 5 == 0);
            const bool a = Build(s, stock), b = Build(t, mine);
            if (a != b || (a && memcmp(s.gpu, t.gpu, 40 * kQuad))) ++wrong;
            ++runs;
        }
    });
    while (runs < 200) Sleep(1);
    g_text.clear();
    uimirror::StartInfo si;
    si.log = &Log; si.iniPath = ini; si.base = (uintptr_t)img; si.knownBuild = false;
    CHECK(uimirror::Start(si));
    CHECK(g_text.find("1 of 1") != std::string::npos);
    const uint32_t at = runs;
    while (runs < at + 200) Sleep(1);
    stop = true;
    busy.join();
    CHECK(wrong == 0);
    printf("%s%u builds while the calls were changed, %u wrong\n", g_text.c_str(), runs.load(), wrong.load());

    Scene s, t;
    uint32_t good = 0, bad = 0, past = 0;
    for (uint32_t k = 1; k <= 3000; ++k) {
        const uint32_t quads = k % 400;
        const bool fails = k % 7 == 0 && quads, noIndex = k % 11 == 0;
        g_ui[0x368] = k % 13 != 0;
        s.noIndex = t.noIndex = noIndex;
        Fill(s, k, quads, fails); Fill(t, k, quads, fails);
        memset(s.gpu, 0xA5, 500 * kQuad); memset(t.gpu, 0xA5, 500 * kQuad);
        const bool a = Build(s, stock), b = Build(t, mine);
        CHECK(a == b && a == !(fails || noIndex));
        (a ? good : bad)++;
        if (a) {
            CHECK(!memcmp(s.gpu, t.gpu, 500 * kQuad));  // the quads, and nothing after them
            for (uint32_t i = quads * kQuad; i < 500 * kQuad; i += kQuad) past += t.gpu[i] != 0xA5;
        }
    }
    CHECK(past == 0);
    s.noIndex = t.noIndex = false;
    g_ui[0x368] = 1;
    // an object whose byte count is somewhere else: the whole buffer, as before
    t.noCount = true;
    Fill(s, 9, 77, false); Fill(t, 9, 77, false);
    t.gpu[kSize - 1] = 0xA5;
    CHECK(Build(s, stock) && Build(t, mine) && !memcmp(s.gpu, t.gpu, 77 * kQuad) && t.gpu[kSize - 1] == 0);
    t.noCount = false;
    printf("%u builds the same as the game's, %u refused like the game's\n", good, bad);

    LARGE_INTEGER q, a, b;
    QueryPerformanceFrequency(&q);
    for (uint32_t quads : {200u, 1500u}) {
        Fill(s, 5, quads, false);
        double best[2] = {1e9, 1e9};
        for (int k = 0; k < 400; ++k)
            for (int w = 0; w < 2; ++w) {
                QueryPerformanceCounter(&a);
                Build(s, w ? mine : stock);
                QueryPerformanceCounter(&b);
                best[w] = std::min(best[w], 1e6 * (double)(b.QuadPart - a.QuadPart) / (double)q.QuadPart);
            }
        printf("%u quads into write-combined memory: game %.1f us, UQ %.1f us\n", quads, best[0], best[1]);
    }
    DeleteFileW(skip);
    printf(g_fail ? "FAILED: %d\n" : "uimirror_harness: ALL OK\n", g_fail);
    fflush(stdout);
    _exit(g_fail != 0);
}

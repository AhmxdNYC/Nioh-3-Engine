// differential driver for the SerStream split (cx-pc #161012): random D3D12 pipeline state streams through
// pj::detail::SerStream, prints return value, failure reason and a hash of the encoded record (Encode) for every stream.
// Build twice with build.bat's cl flags against the base and the split src/psojournal*.cpp (run_split_diff_161012.py);
// the two outputs must be byte-identical.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include "../../common/d3dpso.h"
#include "psojournal_internal.h"

using namespace pj::detail;
namespace skipfx {
bool IniWants(const wchar_t*) { return false; }  // psocfg's [SkipFx] probe: not part of the serializer
}  // namespace skipfx

static uint64_t Fnv(const void* p, size_t n, uint64_t h = 1469598103934665603ull) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

int main() {
    // shader blobs: some with a DXBC container digest, some raw (hashed), one zero digest
    static uint8_t blobs[6][256];
    std::mt19937_64 g(7);
    for (auto& b : blobs)
        for (auto& x : b) x = (uint8_t)g();
    memcpy(blobs[0], "DXBC", 4);
    memcpy(blobs[1], "DXBC", 4);
    memcpy(blobs[2], "DXBC", 4);
    memset(blobs[2] + 4, 0, 16);
    static uint8_t rsObj[3];
    g_rsPtr[&rsObj[0]] = Key{0x1111, 0x2222};
    g_rsPtr[&rsObj[1]] = Key{0x3333, 0x4444};
    static const char* sems[] = {"POSITION", "TEXCOORD", "NORMAL", "COLOR"};
    static D3D12_INPUT_ELEMENT_DESC ils[4][8];
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 8; ++i) {
            D3D12_INPUT_ELEMENT_DESC& e = ils[k][i];
            e.SemanticName = (k == 3 && i == 2) ? nullptr : sems[(k + i) % 4];
            e.SemanticIndex = i;
            e.Format = (DXGI_FORMAT)(2 + (k * 7 + i) % 60);
            e.InputSlot = i % 3;
            e.AlignedByteOffset = 16 * i;
            e.InputSlotClass = (D3D12_INPUT_CLASSIFICATION)(i & 1);
            e.InstanceDataStepRate = i & 1;
        }
    static uint32_t types[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 40};
    std::vector<uint64_t> stream(64 * 1024 / 8 + 16);
    uint64_t total = 0;
    for (int seed = 1; seed <= 20000; ++seed) {
        std::mt19937_64 r(seed);
        uint8_t* base = reinterpret_cast<uint8_t*>(stream.data());
        memset(base, 0, stream.size() * 8);
        size_t pos = 0;
        uint64_t tmask = 0;  // subobject types in this stream
        const int nsub = 1 + (int)(r() % 14);
        for (int k = 0; k < nsub; ++k) {
            uint32_t type = types[r() % (sizeof(types) / sizeof(types[0]))];
            if (r() % 3 == 0) type = (uint32_t)(r() % 7) + 1;  // more shaders
            size_t isz = 8, ial = 8;
            const bool known = d3dpso::InnerLayout(type, isz, ial, false);
            if (!known) isz = 8, ial = 8;
            memcpy(base + pos, &type, 4);
            tmask |= 1ull << (type & 63);
            const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
            uint8_t* in = base + inner;
            for (size_t i = 0; i < isz; ++i) in[i] = (uint8_t)r();
            const int m = (int)(r() % 4);
            if (type == 0) {
                void* rs = m == 0 ? nullptr : m == 3 ? (void*)&rsObj[2] : (void*)&rsObj[m - 1];
                memcpy(in, &rs, sizeof rs);
            } else if ((type >= 1 && type <= 6) || type == 24 || type == 25) {
                D3D12_SHADER_BYTECODE bc{};
                if (m != 0) {
                    bc.pShaderBytecode = blobs[r() % 6];
                    bc.BytecodeLength = r() % 9 == 0 ? (size_t)(r() % 4) : 20 + (size_t)(r() % 236);
                }
                if (r() % 23 == 0) bc.pShaderBytecode = nullptr, bc.BytecodeLength = 64;
                memcpy(in, &bc, sizeof bc);
            } else if (type == 7 || type == 22) {
                if (m != 0) memset(in, 0, isz - 4);  // mostly a valid (empty) SO / view instancing desc
            } else if (type == 12) {
                D3D12_INPUT_LAYOUT_DESC il{};
                if (m != 0) {
                    il.pInputElementDescs = ils[r() % 4];
                    il.NumElements = 1 + (UINT)(r() % 8);
                }
                if (r() % 29 == 0) il.pInputElementDescs = nullptr, il.NumElements = 2;
                memcpy(in, &il, sizeof il);
            }
            pos = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        }
        size_t size = pos;
        const int cut = (int)(r() % 11);
        if (cut == 0 && size > 12) size -= 1 + (size_t)(r() % 8);  // truncated last subobject
        if (cut == 1) size = (size_t)(r() % 12);                    // too small
        D3D12_PIPELINE_STATE_STREAM_DESC sd{};
        sd.SizeInBytes = size;
        sd.pPipelineStateSubobjectStream = cut == 2 && r() % 4 == 0 ? nullptr : base;
        Ser s;
        const bool ok = SerStream(&sd, s);
        const std::vector<uint8_t> enc = Encode(s);
        uint64_t h = Fnv(enc.data(), enc.size());
        h = Fnv(&s.why, sizeof s.why, h);
        for (int i = 0; i < s.nSh; ++i) {
            const ptrdiff_t at = static_cast<const uint8_t*>(s.sh[i].ptr) - &blobs[0][0];
            h = Fnv(&at, sizeof at, h);
        }
        total = Fnv(&h, sizeof h, total);
        printf("%d %llx %zu ok%d why%d kind%u nSh%d il%zu rsOff%u ilOff%u enc%zu %016llx\n", seed, (unsigned long long)tmask, size, ok, s.why, s.kind, s.nSh, s.il.size(),
               s.rsOff, s.ilOff, enc.size(), (unsigned long long)h);
    }
    printf("total %016llx\n", (unsigned long long)total);
    return 0;
}

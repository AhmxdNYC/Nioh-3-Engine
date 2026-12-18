// extraperf_install.cpp - Extra performance patch-site wiring (rewrite M5 F3; was dllmain.cpp). See extraperf_install.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "extraperf.h"
#include "extraperf_install.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace extraperf {
using patcher::Item;
namespace {
uintptr_t CalleeOf(uint8_t* a) { return (uintptr_t)(a + 5 + *(int32_t*)(a + 1)); }  // E8 rel32 at a
}  // namespace

void InstallSsr(const InstallHost& h) {
    extraperf::SetRcoInstalled();
    // #67772 XSSR: ApplySsrQuality 39B0E8 finds the RLR parameter object with 2386FC([[4759910]+530], 0xEF3D849D)
    // and writes its +B8 half-size flag every tick; XSSR repeats that lookup in the RCO cave. Byte-checked here
    // (mov rcx,[rip+g] / mov edx,EF3D849D / mov rcx,[rcx+530h] / call 2386FC + the callee prologue); a mismatch
    // only drops the half-size flag (XSSR 2 still scales the ray steps).
    static const uint8_t kSsrSig[] = {0xBA, 0x9D, 0x84, 0x3D, 0xEF, 0x48, 0x8B, 0x89, 0x38, 0x05, 0x00, 0x00, 0xE8};
    static const uint8_t kLookSig[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57};
    const uintptr_t site = (h.base + Grva(0x39B0F7));
    bool ssrOk = false;
    if (h.inModule(site) && h.inModule(site + 32) && memcmp((const void*)site, "\x48\x8B\x0D", 3) == 0 &&
        memcmp((const void*)(site + 7), kSsrSig, sizeof kSsrSig) == 0) {
        const uintptr_t glob = site + 7 + *(const int32_t*)(site + 3);
        const uintptr_t look = site + 24 + *(const int32_t*)(site + 20);
        if (h.inModule(glob) && h.inModule(look) && memcmp((const void*)look, kLookSig, sizeof kLookSig) == 0) {
            extraperf::SetSsrInstalled(reinterpret_cast<void* const*>(glob), look);
            ssrOk = true;
        }
    }
    if (!ssrOk) {
        h.log("XSSR: ApplySsrQuality bytes differ from v2.02 - SSR half-size flag NOT installed (ray-step scale only)");
        PSkip_Off("EngineFix", "XSSR SSR half-size flag", "XSSR");  // #163749
    }
}

// 1.7.59 Extra performance (extraperf.cpp, notes\extra-performance-settings.md): GI gather scale, meshlet LOD scale, GPU
// particle share. All levels 0 = pass-through; the menu rows switch them live. Callees verified against the v2.02 RVAs.
void InstallSites(const InstallHost& h) {
    const bool gi = h.group("GIS", true, [&]() {
        const char* ids[4] = {"GIS1", "GIS2", "GIS3", "GIS4"};
        for (const char* id : ids) {
            Item* it = h.item(id);
            if (CalleeOf(it->addr) != (h.base + it->s->expectRva)) {
                h.log("XGI: %s callee differs from v2.02", id);
                PSkip_Off("EngineFix", "XGI", "XGI");  // #163749
                return false;
            }
        }
        extraperf::SetGiInstalled(CalleeOf(h.item("GIS1")->addr));
        return true;
    });
    if (!gi) h.log("XGI: GI gather scale NOT installed");
    const bool lod = h.group("EPL", true, [&]() {
        Item* it = h.item("EPL1");
        const uintptr_t t = CalleeOf(it->addr);
        if (t != (h.base + it->s->expectRva)) {
            h.log("XLOD: EPL1 callee differs from v2.02");
            PSkip_Off("EngineFix", "XLOD", "XLOD");  // #163749
            return false;
        }
        extraperf::SetLodInstalled(t);
        return true;
    });
    if (!lod) h.log("XLOD: meshlet LOD scale NOT installed");
    const bool fx = h.group("EPF", true, [&]() {
        // movss dword ptr [rip+disp32], xmmN (F3 0F 11 /r, 8 bytes): the global = site + 8 + disp32
        uint8_t* a = h.item("EPF1")->addr;
        uint8_t* b = h.item("EPF2")->addr;
        void* sim = a + 8 + *(int32_t*)(a + 4);
        void* draw = b + 8 + *(int32_t*)(b + 4);
        if (sim != (void*)(h.base + Grva(0x4566008)) || draw != (void*)(h.base + Grva(0x4566000))) {
            h.log("XPRT: fraction globals differ from v2.02");
            PSkip_Off("EngineFix", "XPRT", "XPRT");  // #163749
            return false;
        }
        extraperf::SetFxInstalled(sim, draw);
        return true;
    });
    if (!fx) h.log("XPRT: GPU particle share NOT installed");
    // XPRT even thinning: the 4 budget compares in the GPU effect sim / draw passes (EPK1-4, 10 bytes each -> call + nop)
    extraperf::SetFxKeepInstalled(fx && h.group("EPK", true, [&]() { return true; }));
    // #151195 ParticleAmount: PAM1 is matched by its 18-byte pattern (unique in v2.02); the cave is a pass-through at 100.
    extraperf::SetPamInstalled(h.group("PAM", true, [&]() { return true; }));
    // #67206 XRES (Extreme preset / [ExtraPerf] XRES >= 1 at start only: level 0 users get no hook at all)
    if (extraperf::ResLevel() > 0) {
        const bool rs = h.group("XRS", true, [&]() {
            const char* ids[4] = {"XRS1", "XRS2", "XRS3", "XRS4"};
            for (const char* id : ids) {
                Item* it = h.item(id);
                if (CalleeOf(it->addr) != (h.base + it->s->expectRva)) {
                    h.log("XRES: %s callee differs from v2.02", id);
                    PSkip_Off("EngineFix", "XRES", "XRES");  // #163749
                    return false;
                }
            }
            extraperf::SetResInstalled(CalleeOf(h.item("XRS1")->addr));
            return true;
        });
        if (!rs) h.log("XRES: render size scale NOT installed");
    }
    // #67225 Render distance. Not a preset. Hooks stay in at 1.00 so the slider can move live.
    // No patches.json deps (those pin v2.02 RVAs). A known build also requires the v2.02 callee;
    // any other build is accepted when every site shares one in-module callee whose prologue matches.
    auto prefixOk = [&](uintptr_t a, const uint8_t* sig, size_t n) -> bool {
        if (!h.inModule(a) || !sig || !n) return false;
        return memcmp(reinterpret_cast<const void*>(a), sig, n) == 0;
    };
    auto sharedCallee = [&](const char* tag, const char* const* ids, int n, uintptr_t& out) -> bool {
        out = 0;
        for (int i = 0; i < n; ++i) {
            Item* it = h.item(ids[i]);
            if (!it || !it->found) return false;
            const uintptr_t c = CalleeOf(it->addr);
            if (!out) out = c;
            else if (c != out) {
                h.log("%s: %s callee is not the shared one", tag, ids[i]);
                PSkip_Off("EngineFix", tag, "RenderDistance");  // #163749
                return false;
            }
            if (h.known && c != (h.base + it->s->expectRva)) {
                h.log("%s: %s callee differs from v2.02", tag, ids[i]);
                PSkip_Off("EngineFix", tag, "RenderDistance");  // #163749
                return false;
            }
        }
        return out != 0 && h.inModule(out);
    };
    static const char* kDrawIds[] = {"RDD1", "RDD2", "RDD3", "RDD4", "RDD5"};
    static const char* kPlaceIds[] = {"RDP1", "RDP2", "RDP3", "RDP4", "RDP5", "RDP6", "RDP7", "RDP8", "RDP9", "RDP10"};
    static const uint8_t kPlacePro[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x08, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9};
    const bool rdDraw = h.group("RDD", true, [&]() {
        uintptr_t cal = 0;
        if (!sharedCallee("RDD", kDrawIds, 5, cal)) return false;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(cal);
        // test rdx, rdx / je rel8 / movss xmm0, [rdx+118h]. The je displacement is the wildcard.
        const bool pro = p[0] == 0x48 && p[1] == 0x85 && p[2] == 0xD2 && p[3] == 0x74 && p[5] == 0xF3 && p[6] == 0x0F &&
                         p[7] == 0x10 && p[8] == 0x82 && p[9] == 0x18 && p[10] == 0x01 && p[11] == 0x00 && p[12] == 0x00;
        if (!pro) {
            h.log("RDD: draw-distance prologue mismatch");
            PSkip_Off("EngineFix", "RDD", "RenderDistance");  // #163749
            return false;
        }
        extraperf::SetRdDraw(cal);
        return true;
    });
    const bool rdPlace = h.group("RDP", true, [&]() {
        uintptr_t cal = 0;
        if (!sharedCallee("RDP", kPlaceIds, 10, cal)) return false;
        if (!prefixOk(cal, kPlacePro, sizeof kPlacePro)) {
            h.log("RDP: placeable prologue mismatch");
            PSkip_Off("EngineFix", "RDP", "RenderDistance");  // #163749
            return false;
        }
        extraperf::SetRdPlace(cal);
        return true;
    });
    const bool rdChar = h.group("RDC", extraperf::RdChars(), [&]() {  // GH #142: off by default
        Item* it = h.item("RDC1");
        if (!it || !it->found) return false;
        uint8_t* s = it->addr;
        if (s[0] != 0x41 || s[1] != 0x0F || s[2] != 0x2F || s[3] != 0xF0 || s[4] != 0x77) {
            PSkip_Off("EngineFix", "RDC", "RenderDistanceCharacters");  // #163749
            return false;
        }
        const uintptr_t fall = (uintptr_t)(s + 6);
        const uintptr_t take = (uintptr_t)(s + 6 + (int8_t)s[5]);
        if (!h.inModule(fall) || !h.inModule(take)) {
            h.log("RDC: character LOD branch leaves the module");
            PSkip_Off("EngineFix", "RDC", "RenderDistanceCharacters");  // #163749
            return false;
        }
        extraperf::SetRdChar(fall, take);
        return true;
    });
    const bool rdProp = h.group("RDF", true, [&]() {
        Item* it = h.item("RDF1");
        if (!it || !it->found) return false;
        uint8_t* s = it->addr;
        if (!h.inModule((uintptr_t)(s - 19)) || s[-19] != 0x39 || s[-18] != 0x06) {
            h.log("RDF: property hash compare is not in front of the copy");
            PSkip_Off("EngineFix", "RDF", "RenderDistance");  // #163749
            return false;
        }
        const uintptr_t c = CalleeOf(s);
        static const uint8_t kCopyPro[] = {0x48, 0x8B, 0xC1};  // mov rax, rcx
        if (!prefixOk(c, kCopyPro, sizeof kCopyPro)) {
            h.log("RDF: property-copy prologue mismatch");
            PSkip_Off("EngineFix", "RDF", "RenderDistance");  // #163749
            return false;
        }
        if (h.known && c != (h.base + it->s->expectRva)) {
            h.log("RDF: callee differs from v2.02");
            PSkip_Off("EngineFix", "RDF", "RenderDistance");  // #163749
            return false;
        }
        extraperf::SetRdProp(c);
        return true;
    });
    h.log("RenderDistance: entities %s, placeables %s, characters %s, foliage %s (x%.2f)",
        rdDraw ? "on" : "off", rdPlace ? "on" : "off", rdChar ? "on" : "off", rdProp ? "on" : "off",
        (double)extraperf::RdMul());
}

}  // namespace extraperf

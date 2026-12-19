// stallip_test.cpp - #292: STALL spin line (stallip_calc.h): which thread is sampled, return-address check, labels, grouping.
#include "../src/stallip_calc.h"
#include <cstdio>
#include <string>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static stall::Thr T(unsigned long tid, const char* name, float pct) {
    stall::Thr t;
    t.tid = tid;
    snprintf(t.name, sizeof t.name, "%s", name);
    t.pct = pct;
    return t;
}

int main() {
    using namespace stallip;
    {  // #292: KIDSTaskScheduler0 at ~100% is the target; the heartbeat thread and the mod's own threads never are
        stall::Thr t[] = {T(10, "[App]Game", 30), T(11, "KIDSTaskScheduler0", 99.6f), T(12, "Nioh3EngineFix heartbeat", 100),
                          T(13, "KIDSTaskScheduler1", 60), T(14, "Nioh3Streaming io", 120)};
        CHECK(PickTarget(t, 5, 99) == 1);
        CHECK(PickTarget(t, 5, 11) == 3);  // self excluded -> next busiest non-mod thread
        stall::Thr idle[] = {T(10, "[App]Game", 30), T(11, "KIDSTaskScheduler0", 49)};
        CHECK(PickTarget(idle, 2, 99) == -1);  // nothing spinning: no samples, no line
        CHECK(PickTarget(t, 0, 99) == -1);
    }
    {  // return-address check: the 6 bytes before v end in a call
        const uint8_t rel32[6] = {0x90, 0xE8, 1, 2, 3, 4}, ripind[6] = {0xFF, 0x15, 1, 2, 3, 4}, reg[6] = {0, 0, 0, 0, 0xFF, 0xD0},
                      d8[6] = {0, 0, 0, 0xFF, 0x50, 0x08}, d32[6] = {0xFF, 0x90, 1, 2, 3, 4}, no[6] = {0x48, 0x8B, 0x05, 1, 2, 3},
                      mov[6] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57};
        CHECK(EndsInCall(rel32) && EndsInCall(ripind) && EndsInCall(reg) && EndsInCall(d8) && EndsInCall(d32));
        CHECK(!EndsInCall(no) && !EndsInCall(mov));
    }
    {  // module base names
        char m[24];
        BaseName("C:\\Games\\Nioh_3\\Nioh3.exe", m, sizeof m);
        CHECK(std::string(m) == "Nioh3");
        BaseName("C:\\Windows\\SYSTEM32\\ntdll.dll", m, sizeof m);
        CHECK(std::string(m) == "ntdll");
        BaseName("Z:/x/amd_fidelityfx_dx12.dll", m, sizeof m);
        CHECK(std::string(m) == "amd_fidelityfx_dx12");
        BaseName("", m, sizeof m);
        CHECK(std::string(m) == "?");
        BaseName("averyveryveryverylongmodulename.dll", m, 8);
        CHECK(std::string(m) == "averyve");
    }
    {  // the line: identical places grouped, most frequent first, labels with fn / caller
        stall::Thr k = T(4242, "KIDSTaskScheduler0", 99.4f);
        Hit h[5];
        for (int i = 0; i < 4; ++i) { snprintf(h[i].mod, sizeof h[i].mod, "Nioh3"); h[i].off = 0x1A2B3C; h[i].fn = 0x1A2B00; }
        snprintf(h[4].mod, sizeof h[4].mod, "ntdll");
        h[4].off = 0x9D0E4;
        h[4].caller = 0x55AA;
        char b[300];
        Line(b, 280, k, h, 5, 5);
        CHECK(std::string(b) == "spin KIDSTaskScheduler0(4242) 99%: Nioh3+1A2B3C (fn +1A2B00) x4, ntdll+9D0E4 <- Nioh3+55AA x1");
        Line(b, 280, k, h + 4, 1, 3);  // two samples failed
        CHECK(std::string(b) == "spin KIDSTaskScheduler0(4242) 99%: ntdll+9D0E4 <- Nioh3+55AA x1 (1/3 samples)");
        Line(b, 280, k, h, 0, 5);
        CHECK(std::string(b) == "spin KIDSTaskScheduler0(4242) 99%: no sample (0/5 samples)");
        // five different long labels still fit the report's 300-char key-line cut
        Hit w[5];
        for (int i = 0; i < 5; ++i) {
            snprintf(w[i].mod, sizeof w[i].mod, "amd_fidelityfx_dx12_%d", i);
            w[i].off = 0x7FFFFFF0u - (uint32_t)i;
            w[i].fn = 0x12345678;
            w[i].caller = 0x3BEEEEE;
        }
        const int n = Line(b, 280, k, w, 5, 5);
        CHECK(n > 0 && n < 280 && strlen(b) < 280);
    }
    printf("stallip_test: ALL PASSED\n");
    return 0;
}

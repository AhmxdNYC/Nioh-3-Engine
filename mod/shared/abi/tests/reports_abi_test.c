// reports_abi_test.c - layout locks (x64) of reports_abi.h and the append rule. Also built as C++.
#include <stdio.h>
#include "../reports_abi.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
#ifdef __cplusplus
#define LAYOUT(c) static_assert(c, #c)
#else
#define LAYOUT(c) _Static_assert(c, #c)
#endif
#define AT(T, f, n) LAYOUT(offsetof(T, f) == (n))

int main(void) {
    N3ReportsApi rp = {N3_SVC_HDR(N3ReportsApi, N3_REPORTS_VERSION), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    AT(N3ReportsApi, note_log, 8); AT(N3ReportsApi, state_set, 16); AT(N3ReportsApi, section_add, 24); AT(N3ReportsApi, section_remove, 32);
    AT(N3ReportsApi, load_fault, 40); AT(N3ReportsApi, submit, 48); AT(N3ReportsApi, gpu_removed_text, 56); AT(N3ReportsApi, snapshot, 64);
    AT(N3ReportsApi, send, 72); AT(N3ReportsApi, status, 80); AT(N3ReportsApi, status_clear, 88); AT(N3ReportsApi, share_get, 96);
    AT(N3ReportsApi, share_set, 104); AT(N3ReportsApi, source_set, 112); AT(N3ReportsApi, site_url, 120); AT(N3ReportsApi, site_copy, 128);
    AT(N3ReportsApi, site_open, 136); AT(N3ReportsApi, folder_open, 144); AT(N3ReportsApi, sent_log, 152);
    AT(N3ReportsApi, share_asked, 160); AT(N3ReportsApi, share_ask, 168); AT(N3ReportsApi, reports_open, 176); LAYOUT(sizeof(N3ReportsApi) == 184);
    AT(N3ReportSection, owner, 8); AT(N3ReportSection, title, 16); AT(N3ReportSection, write, 24); AT(N3ReportSection, ctx, 32);
    LAYOUT(sizeof(N3ReportSection) == 40);
    AT(N3ReportFault, module, 8); AT(N3ReportFault, code, 16); AT(N3ReportFault, record, 24); AT(N3ReportFault, context, 32);
    LAYOUT(sizeof(N3ReportFault) == 40);
    AT(N3ReportCrash, module, 8); AT(N3ReportCrash, reason, 16); AT(N3ReportCrash, record, 24); AT(N3ReportCrash, context, 32);
    LAYOUT(sizeof(N3ReportCrash) == 40);
    AT(N3ReportMessage, text, 8); AT(N3ReportMessage, via, 16); AT(N3ReportMessage, anchor_ms, 24); LAYOUT(sizeof(N3ReportMessage) == 32);
    // a provider built before a field, and no provider at all
    rp.hdr.size = (uint32_t)offsetof(N3ReportsApi, share_set);
    CHECK(!N3_SVC_HAS(&rp, N3ReportsApi, share_set) && N3_SVC_HAS(&rp, N3ReportsApi, share_get));
    {
        const N3ReportsApi* none = 0;
        CHECK(!N3_SVC_HAS(none, N3ReportsApi, note_log));
    }
    printf(g_fail ? "reports_abi_test: %d FAILED\n" : "reports_abi_test: ok\n", g_fail);
    return g_fail != 0;
}

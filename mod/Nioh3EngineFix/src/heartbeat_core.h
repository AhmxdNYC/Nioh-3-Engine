// heartbeat_core.h - pure parts of the freeze heartbeat (heartbeat.cpp, #192866): the fixed-size line ring kept on disk and in
// memory, its line / header format and the oldest-first order. No Windows calls, no heap: tests/heartbeat_test.cpp runs it.
//
// File layout (Nioh3EngineFix-heartbeat.txt, plain text, opens in Notepad): one kHdr-byte header line, then kSlots lines of
// exactly kRec bytes each (space padded, "\r\n" last). Line N (0-based, N = lines written before it) lives in slot N % kSlots;
// the header carries "written=N", so a reader finds the oldest line without timestamps. The file never changes size: every
// write overwrites bytes in place, so a hard hang / reset loses at most the line being written.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace hbcore {

constexpr int kSlots = 64;       // ~64 s at 1 line/s
constexpr int kRec = 256;        // bytes per line, "\r\n" included
constexpr int kHdr = 128;        // header line bytes, "\r\n" included
constexpr int kFileBytes = kHdr + kSlots * kRec;
constexpr int kTop = 3;          // busiest threads per line
constexpr int kNameLen = 24;     // thread name chars kept (incl. NUL)

inline int SlotOf(uint32_t seq) { return (int)(seq % (uint32_t)kSlots); }
inline long long SlotOffset(uint32_t seq) { return kHdr + (long long)SlotOf(seq) * kRec; }
inline int Count(uint32_t written) { return written < (uint32_t)kSlots ? (int)written : kSlots; }
// slot of the i-th oldest valid line (i < Count(written))
inline int OldestSlot(uint32_t written, int i) { return SlotOf(written - (uint32_t)Count(written) + (uint32_t)i); }

struct Thread {
    unsigned long tid = 0;
    float pct = 0;            // % of one core over the last interval
    char name[kNameLen] = {};
};
struct Sample {
    unsigned short y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, ms = 0;  // local time
    uint32_t seq = 0;
    int gapMs = 0;            // wall ms since the previous line (~1000; more = this thread was starved or the system stalled)
    float cpuPct = 0;         // process CPU, % of one core (4 busy cores = 400)
    float sysPct = -1;        // whole-system CPU busy %, -1 = unknown
    int cpus = 0;
    int nThreads = 0;         // threads tracked in the process
    int nTop = 0;
    Thread top[kTop];
    unsigned long long privMB = 0, wsMB = 0;                       // process private (commit) bytes, working set
    unsigned long long availMB = 0, totalMB = 0;                   // system physical RAM
    unsigned long long commitMB = 0, commitLimitMB = 0;            // system commit charge / limit
    unsigned memLoad = 0;
    bool frame = false;       // a game frame time is known
    float frameMs = 0;
    int frameAgeMs = 0;       // ms since the newest game Present
};

// Thread names go into one '|'-separated line: control chars, '|' and non-ASCII become '_', at most kNameLen - 1 chars.
inline void CleanName(const char* in, char* out) {
    int n = 0;
    for (; in && in[n] && n < kNameLen - 1; ++n) {
        const unsigned char c = (unsigned char)in[n];
        out[n] = (c < 0x20 || c > 0x7E || c == '|') ? '_' : (char)c;
    }
    out[n] = 0;
    if (!n) { out[0] = '-'; out[1] = 0; }
}

// Pads tail with spaces and ends it "\r\n" so dst holds exactly len bytes; CR/LF/NUL inside become spaces.
inline void FixLen(char* dst, int len) {
    int n = 0;
    while (n < len - 2 && dst[n]) ++n;
    for (int i = 0; i < n; ++i)
        if (dst[i] == '\r' || dst[i] == '\n') dst[i] = ' ';
    for (int i = n; i < len - 2; ++i) dst[i] = ' ';
    dst[len - 2] = '\r';
    dst[len - 1] = '\n';
}

// One line, exactly kRec bytes (out must hold kRec + 1; out[kRec] = 0 for convenience). Returns kRec.
inline int FormatRecord(const Sample& s, char* out) {
    char* p = out;
    int left = kRec - 2;  // room before "\r\n"
    auto add = [&](const char* fmt, auto... a) {
        if (left <= 1) return;
        int n = snprintf(p, (size_t)left, fmt, a...);
        if (n < 0) n = 0;
        if (n >= left) n = left - 1;
        p += n;
        left -= n;
    };
    add("%04u-%02u-%02u %02u:%02u:%02u.%03u #%06lu gap %d", (unsigned)s.y, (unsigned)s.mo, (unsigned)s.d, (unsigned)s.h,
        (unsigned)s.mi, (unsigned)s.s, (unsigned)s.ms, (unsigned long)(s.seq % 1000000u), s.gapMs);
    add(" | cpu %.0f%%/%d", s.cpuPct, s.cpus);
    if (s.sysPct >= 0) add(" sys %.0f%%", s.sysPct);
    add(" | thr %d:", s.nThreads);
    for (int i = 0; i < s.nTop && i < kTop; ++i) {
        char nm[kNameLen];
        CleanName(s.top[i].name, nm);
        add("%s %lu %s %.0f%%", i ? "," : "", s.top[i].tid, nm, s.top[i].pct);
    }
    add(" | priv %lluM ws %lluM", s.privMB, s.wsMB);
    add(" | ram %llu/%lluM load %u%% commit %llu/%lluM", s.availMB, s.totalMB, s.memLoad, s.commitMB, s.commitLimitMB);
    if (s.frame) add(" | frame %.1fms age %d", s.frameMs, s.frameAgeMs);
    else add(" | frame -");
    *p = 0;
    FixLen(out, kRec);
    out[kRec] = 0;
    return kRec;
}

// Header line, exactly kHdr bytes (out must hold kHdr + 1). start = "YYYY-MM-DD hh:mm:ss"; exited = the session ended cleanly.
inline int FormatHeader(uint32_t written, unsigned long pid, const char* start, bool exited, char* out) {
    snprintf(out, (size_t)kHdr - 1, "NIOH3HB v1 written=%010lu slots=%d rec=%d pid=%lu start=%s state=%s", (unsigned long)written,
             kSlots, kRec, pid, start ? start : "?", exited ? "exit" : "run");
    FixLen(out, kHdr);
    out[kHdr] = 0;
    return kHdr;
}

// Parses a header written by FormatHeader. False when it is not one (other version / garbage).
inline bool ParseHeader(const char* hdr, size_t len, uint32_t& written, bool& exited) {
    if (!hdr || len < (size_t)kHdr || memcmp(hdr, "NIOH3HB v1 written=", 19) != 0) return false;
    char line[kHdr + 1];
    memcpy(line, hdr, kHdr);
    line[kHdr] = 0;
    char* p = line + 19;
    const unsigned long w = strtoul(p, &p, 10);
    if (strncmp(p, " slots=", 7) != 0 || strtol(p + 7, &p, 10) != kSlots) return false;
    if (strncmp(p, " rec=", 5) != 0 || strtol(p + 5, &p, 10) != kRec) return false;
    written = (uint32_t)w;
    exited = strstr(line, " state=exit") != nullptr;
    return true;
}

// Copies the newest maxLines lines of a ring body (kSlots x kRec bytes) oldest first into out, each "  <line, trailing spaces
// cut>\r\n". live = true skips the oldest slot once the ring has wrapped: the writer overwrites that slot next, so a reader
// racing it could see half a line. Always NUL-terminates; returns the bytes written (whole lines only).
inline size_t Render(const char* body, uint32_t written, int maxLines, bool live, char* out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!body) return 0;
    int n = Count(written), skip = 0;
    if (live && n == kSlots) skip = 1;
    if (maxLines >= 0 && n - skip > maxLines) skip = n - maxLines;
    size_t pos = 0;
    for (int i = skip; i < n; ++i) {
        const char* r = body + (size_t)OldestSlot(written, i) * kRec;
        int len = kRec - 2;
        while (len > 0 && (r[len - 1] == ' ' || r[len - 1] == 0)) --len;
        if (!len) continue;
        if (pos + (size_t)len + 5 > cap) break;
        out[pos++] = ' ';
        out[pos++] = ' ';
        for (int k = 0; k < len; ++k) out[pos++] = (r[k] == '\r' || r[k] == '\n' || r[k] == 0) ? ' ' : r[k];
        out[pos++] = '\r';
        out[pos++] = '\n';
    }
    out[pos] = 0;
    return pos;
}

}  // namespace hbcore

// psojournal_file.cpp - PJ journal file + writer thread (rewrite M5 F10 split of psojournal.cpp; format: psojournal.cpp
// header).

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../shared/gamerva.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "psojournal_internal.h"

namespace pj {
namespace detail {

// ---- journal file --------------------------------------------------------------------------------------------------------
bool ReadAt(HANDLE h, uint64_t off, void* buf, uint32_t n) {
    OVERLAPPED ov{};
    ov.Offset = (DWORD)off;
    ov.OffsetHigh = (DWORD)(off >> 32);
    DWORD got = 0;
    return ReadFile(h, buf, n, &got, &ov) && got == n;
}
// low I/O priority for one handle (#160246): below the game's normal reads, but never starved like very-low (background mode)
void LowIo(HANDLE h) {
    FILE_IO_PRIORITY_HINT_INFO hint{};
    hint.PriorityHint = IoPriorityHintLow;
    SetFileInformationByHandle(h, FileIoPriorityHintInfo, &hint, sizeof hint);
}
bool WriteAll(HANDLE h, uint64_t off, const void* buf, size_t n) {
    OVERLAPPED ov{};
    ov.Offset = (DWORD)off;
    ov.OffsetHigh = (DWORD)(off >> 32);
    DWORD put = 0;
    return WriteFile(h, buf, (DWORD)n, &put, &ov) && put == n;
}

Header MakeHeader(const char* devClass) {
    Header h{};
    h.magic = kMagic;
    h.version = kVersion;
    auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    h.exeStamp = nt->FileHeader.TimeDateStamp;
    h.exeSize = nt->OptionalHeader.SizeOfImage;
    strncpy_s(h.devClass, devClass, _TRUNCATE);
    return h;
}

// device class: OS layer, UMA (APU) or not, highest shader model. One journal per class: a journal copied between
// different machines only costs failed / useless prewarm creates, never a wrong PSO. The raw UMA flag, not gpuclass.h: it is part of
// the file's name, and under Proton a handheld reads "dgpu" here; another answer would drop the journals players already have.
void DevClass(ID3D12Device* d, char* out, size_t n) {
    D3D12_FEATURE_DATA_ARCHITECTURE a{};
    const bool uma = SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &a, sizeof a)) && a.UMA;
    const D3D_SHADER_MODEL try_[] = {(D3D_SHADER_MODEL)0x69, (D3D_SHADER_MODEL)0x68, D3D_SHADER_MODEL_6_7, D3D_SHADER_MODEL_6_6,
                                     D3D_SHADER_MODEL_6_5, D3D_SHADER_MODEL_6_4, D3D_SHADER_MODEL_6_3, D3D_SHADER_MODEL_6_2,
                                     D3D_SHADER_MODEL_6_1, D3D_SHADER_MODEL_6_0, D3D_SHADER_MODEL_5_1};
    unsigned sm = 0;
    for (D3D_SHADER_MODEL t : try_) {
        D3D12_FEATURE_DATA_SHADER_MODEL q{t};
        if (SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &q, sizeof q))) {
            sm = (unsigned)q.HighestShaderModel;
            break;
        }
    }
    snprintf(out, n, "pj_%s_%s_sm%02x", g_cfg.wine ? "proton" : "win", uma ? "apu" : "dgpu", sm);
}

// Opens / validates the journal and indexes it. Writer thread, once.
void OpenJournal(ID3D12Device* dev) {
    char cls[32];
    DevClass(dev, cls, sizeof cls);
    CreateDirectoryW(g_cfg.folder.c_str(), nullptr);
    wchar_t wcls[32];
    MultiByteToWideChar(CP_UTF8, 0, cls, -1, wcls, 32);
    g_path = g_cfg.folder + L"\\" + wcls + L".bin";
    g_file = CreateFileW(g_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file != INVALID_HANDLE_VALUE) LowIo(g_file);
    if (g_file == INVALID_HANDLE_VALUE) {
        LOG("cannot open %ls (error %lu) - journal off for this session", g_path.c_str(), GetLastError());
        g_full = true;
        return;
    }
    const int64_t t0 = Qpc();
    const Header want = MakeHeader(cls);
    LARGE_INTEGER sz{};
    GetFileSizeEx(g_file, &sz);
    Header have{};
    const bool read = (uint64_t)sz.QuadPart >= kHeaderSize && ReadAt(g_file, 0, &have, sizeof have);
    // PJ_KeepOverUpdate: a game update changes only the exe fields. A record carries its own shader and root signature bytes
    // and is matched by its full content, so one the new build no longer uses is created once per start and never handed over.
    Header sameExe = have;
    sameExe.exeStamp = want.exeStamp;
    sameExe.exeSize = want.exeSize;
    const bool updated = read && memcmp(&have, &want, sizeof have) != 0 && memcmp(&sameExe, &want, sizeof want) == 0;
    // records of old builds are never removed one by one: over half of the size limit, a full file would learn nothing new
    const bool roomLeft = (uint64_t)sz.QuadPart <= g_cfg.maxBytes / 2;
    bool fresh = !read || (memcmp(&have, &want, sizeof have) != 0 && !(updated && g_cfg.keepOverUpdate && roomLeft));
    if (updated && !fresh) {
        LOG("the game was updated (exe %08X/%X -> %08X/%X): the learned pipelines are kept", have.exeStamp,
            have.exeSize, want.exeStamp, want.exeSize);
        if (!WriteAll(g_file, 0, &want, sizeof want)) LOG("the journal header could not be written: kept for this session only");
    }
    if (fresh && sz.QuadPart)
        LOG("%ls does not fit this game build, device class or format, or is over half full (exe %08X/%X, class %.32s) - starting a new journal",
            g_path.c_str(), have.exeStamp, have.exeSize, have.devClass);
    uint64_t off = kHeaderSize, end = (uint64_t)sz.QuadPart;
    uint32_t recs = 0, nSh = 0, nRs = 0, bad = 0;
    std::vector<uint8_t> buf;
    while (!fresh && off + 16 <= end) {
        uint32_t hd[4];
        if (!ReadAt(g_file, off, hd, 16)) break;
        const uint32_t tag = hd[0], len = hd[1];
        uint64_t sum;
        memcpy(&sum, hd + 2, 8);
        if (off + 16 + len > end || len < 16) break;  // truncated tail
        if (tag == kTagPso) {
            if (len > kMaxRecord) break;
            buf.resize(len);
            if (!ReadAt(g_file, off + 16, buf.data(), len) || Hash128(buf.data(), len).a != sum) {
                ++bad;
                break;
            }
            const Key id = Hash128(buf.data(), len);
            if (g_fileRecIds.insert(id).second) {
                g_startRecs.push_back(buf);
                ++recs;
            }
        } else if (tag == kTagShader || tag == kTagRootSig) {
            if (len > kMaxBlob + 24) break;
            Key k;
            if (!ReadAt(g_file, off + 16, &k, 16)) break;
            Loc l{off + 16, len, sum};
            if (tag == kTagShader ? g_fileSh.emplace(k, l).second : g_fileRs.emplace(k, l).second) ++(tag == kTagShader ? nSh : nRs);
        } else {
            ++bad;
            break;
        }
        off += 16 + len;
    }
    if (fresh) {
        off = 0;
        SetFilePointer(g_file, 0, nullptr, FILE_BEGIN);
        SetEndOfFile(g_file);
        WriteAll(g_file, 0, &want, sizeof want);
        off = kHeaderSize;
    } else if (off < end) {
        LOG("journal tail cut at %llu of %llu bytes (%s)", (unsigned long long)off, (unsigned long long)end,
            bad ? "bad chunk" : "incomplete chunk");
        LARGE_INTEGER p;
        p.QuadPart = (LONGLONG)off;
        SetFilePointerEx(g_file, p, nullptr, FILE_BEGIN);
        SetEndOfFile(g_file);
    }
    g_end = off;
    g_fileBytes = off;
    g_fileRecs = recs;
    g_shaders = nSh;
    g_rootSigs = nRs;
    // what is in the file is known: the hooks stop copying it from now on
    AcquireSRWLockExclusive(&g_lock);
    for (auto& e : g_fileSh) g_shKnown.insert(e.first);
    for (auto& e : g_fileRs) g_rsKnown.insert(e.first);
    for (const Key& id : g_fileRecIds)
        if (g_rec.size() < kMaxRecKeys || g_rec.count(id)) g_rec[id] |= kKnown;
    ReleaseSRWLockExclusive(&g_lock);
    if (recs >= kMaxRecords || g_end >= g_cfg.maxBytes) g_full = true;
    LOG("journal %ls: %u PSOs, %u shaders, %u root signatures, %.1f MB, indexed in %.0f ms%s", g_path.c_str(), recs, nSh, nRs,
        (double)g_end / 1048576.0, (double)(Qpc() - t0) * g_qpcMs, g_full ? " - FULL, nothing new is journaled" : "");
}

// ---- migration at the boot gate (journal v2 files from the quiet gate that opened inside the boot list) --------------------
std::atomic<int> g_migState{0};
HANDLE g_migDoneEvent = nullptr;
std::atomic<uint32_t> g_migRecs{0}, g_migShaders{0};
namespace {
std::atomic<bool> g_migWanted{false};
std::unordered_set<Key, KeyHash> g_migShDrop;  // writer thread only: shader blobs the migration removed
struct Pending {
    Item it;
    ULONGLONG since;
};
std::vector<Pending> g_pending;  // writer thread only: PSO records waiting for a removed shader to be journaled again
constexpr ULONGLONG kPendingMs = 30000;

Key ToKey(const gate::K& k) { return Key{k.a, k.b}; }

void MigDone() {
    g_migState = 2;
    if (g_migDoneEvent) SetEvent(g_migDoneEvent);
}

// Rewrites the journal without the PSO records the engine created before the gate (kBoot: boot-list descs, made in every
// launch) and without the shader blobs no kept record uses. Root signatures are kept. The new file is written next to the
// old one and renamed over it; the index (g_fileSh / g_fileRs / g_fileRecIds), the hook-side known sets and the prewarm
// list are rebuilt to match. Any failure keeps the old file (its boot-list records stay; the prewarm skips them anyway).
void Migrate() {
    if (g_file == INVALID_HANDLE_VALUE) return;
    const int64_t t0 = Qpc();
    std::unordered_set<Key, KeyHash> drop;
    AcquireSRWLockShared(&g_lock);
    for (const Key& id : g_fileRecIds) {
        auto it = g_rec.find(id);
        if (it != g_rec.end() && (it->second & kBoot)) drop.insert(id);
    }
    ReleaseSRWLockShared(&g_lock);
    if (drop.empty()) {
        LOG("journal: no boot-list records in it (nothing to migrate)");
        return;
    }
    // index every chunk of the file
    struct At {
        uint64_t off;
        uint32_t len;
        uint64_t sum;
    };
    std::vector<gate::Chunk> ch;
    std::vector<At> at;
    std::vector<uint8_t> buf;
    for (uint64_t off = kHeaderSize; off + 16 <= g_end;) {
        uint32_t hd[4];
        if (!ReadAt(g_file, off, hd, 16)) break;
        uint64_t sum;
        memcpy(&sum, hd + 2, 8);
        gate::Chunk c;
        c.tag = hd[0];
        const uint32_t len = hd[1];
        if (off + 16 + len > g_end || len < 16) break;
        if (c.tag == kTagPso) {
            buf.resize(len);
            if (!ReadAt(g_file, off + 16, buf.data(), len)) break;
            const Key id = Hash128(buf.data(), len);
            c.key = {id.a, id.b};
            c.drop = drop.count(id) != 0;
            gate::RecordShaders(buf.data(), len, c.sh);
        } else {
            Key k;
            if (!ReadAt(g_file, off + 16, &k, 16)) break;
            c.key = {k.a, k.b};
        }
        ch.push_back(std::move(c));
        at.push_back({off, len, sum});
        off += 16 + len;
    }
    const size_t nDrop = gate::PlanCompact(ch);
    // write the kept chunks to <journal>.tmp; the new index is built on the way
    const std::wstring tmp = g_path + L".tmp";
    HANDLE out = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        LOG("journal migration: cannot create %ls (error %lu) - boot-list records stay (the prewarm skips them)", tmp.c_str(),
            GetLastError());
        return;
    }
    LowIo(out);
    std::unordered_map<Key, Loc, KeyHash> nSh, nRs;
    std::unordered_set<Key, KeyHash> nRec;
    std::vector<Key> shGone;
    Header h{};
    bool ok = ReadAt(g_file, 0, &h, sizeof h);
    std::vector<uint8_t> wb;
    wb.insert(wb.end(), reinterpret_cast<uint8_t*>(&h), reinterpret_cast<uint8_t*>(&h) + sizeof h);
    uint64_t wOff = 0, nEnd = kHeaderSize;
    for (size_t i = 0; ok && i < ch.size(); ++i) {
        const Key k = ToKey(ch[i].key);
        if (ch[i].drop) {
            if (ch[i].tag == kTagShader) shGone.push_back(k);
            continue;
        }
        const size_t o = wb.size();
        wb.resize(o + 16 + at[i].len);
        ok = ReadAt(g_file, at[i].off, wb.data() + o, 16 + at[i].len);
        const Loc l{nEnd + 16, at[i].len, at[i].sum};
        if (ch[i].tag == kTagShader) nSh.emplace(k, l);
        else if (ch[i].tag == kTagRootSig) nRs.emplace(k, l);
        else if (ch[i].tag == kTagPso) nRec.insert(k);
        nEnd += 16 + at[i].len;
        if (ok && wb.size() >= (1u << 20)) {
            ok = WriteAll(out, wOff, wb.data(), wb.size());
            wOff += wb.size();
            wb.clear();
        }
    }
    if (ok && !wb.empty()) ok = WriteAll(out, wOff, wb.data(), wb.size());
    if (ok) ok = FlushFileBuffers(out) != 0;
    CloseHandle(out);
    if (!ok) {
        LOG("journal migration: writing %ls failed (error %lu) - boot-list records stay (the prewarm skips them)", tmp.c_str(),
            GetLastError());
        DeleteFileW(tmp.c_str());
        return;
    }
    const uint64_t before = g_end;
    CloseHandle(g_file);
    g_file = INVALID_HANDLE_VALUE;
    const bool moved = MoveFileExW(tmp.c_str(), g_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    const DWORD moveErr = moved ? 0 : GetLastError();
    if (!moved) DeleteFileW(tmp.c_str());
    g_file = CreateFileW(g_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                         nullptr);
    if (g_file == INVALID_HANDLE_VALUE) {
        LOG("journal migration: cannot reopen %ls (error %lu) - journal off for this session", g_path.c_str(), GetLastError());
        g_full = true;
        return;
    }
    LowIo(g_file);
    if (!moved) {
        LOG("journal migration: renaming over %ls failed (error %lu) - boot-list records stay (the prewarm skips them)",
            g_path.c_str(), moveErr);
        return;
    }
    // the new file is in place: its index, the known sets and the prewarm list follow it
    AcquireSRWLockExclusive(&g_idxLock);
    g_fileSh.swap(nSh);
    g_fileRs.swap(nRs);
    g_fileRecIds.swap(nRec);
    ReleaseSRWLockExclusive(&g_idxLock);
    g_end = nEnd;
    g_fileBytes = nEnd;
    AcquireSRWLockExclusive(&g_lock);
    for (const Key& k : shGone) g_shKnown.erase(k);  // a runtime PSO using one of them journals it again
    for (const Key& id : drop) {
        auto it = g_rec.find(id);
        if (it != g_rec.end()) it->second &= (uint8_t)~kKnown;
    }
    ReleaseSRWLockExclusive(&g_lock);
    g_migShDrop.insert(shGone.begin(), shGone.end());
    size_t kept = 0;
    for (auto& r : g_startRecs)
        if (!drop.count(Hash128(r.data(), r.size()))) g_startRecs[kept++].swap(r);
    g_startRecs.resize(kept);
    g_fileRecs = (uint32_t)g_fileRecIds.size();
    g_shaders = (uint32_t)g_fileSh.size();
    g_rootSigs = (uint32_t)g_fileRs.size();
    g_migRecs = (uint32_t)nDrop;
    g_migShaders = (uint32_t)shGone.size();
    g_full = g_fileRecIds.size() >= kMaxRecords || g_end >= g_cfg.maxBytes;
    LOG("journal migrated (the boot gate came from the game's boot list): %zu boot-list PSO records and %zu shader blobs only "
        "they used removed, %.1f -> %.1f MB, %zu runtime PSOs kept, in %.0f ms%s",
        nDrop, shGone.size(), (double)before / 1048576.0, (double)nEnd / 1048576.0, g_fileRecIds.size(),
        (double)(Qpc() - t0) * g_qpcMs, g_full ? " - still FULL" : "");
}

// a PSO record that uses a shader the migration removed, not journaled again yet: wait for it (another thread may be
// copying it right now); true = write now
bool ShadersReady(const Item& it) {
    if (it.tag != kTagPso || g_migShDrop.empty()) return true;
    std::vector<gate::K> sh;
    if (!gate::RecordShaders(it.data.data(), it.data.size(), sh)) return true;
    for (const gate::K& k : sh) {
        const Key key = ToKey(k);
        if (g_migShDrop.count(key) && !g_fileSh.count(key)) return false;
    }
    return true;
}
}  // namespace

void RequestMigration() {
    if (g_migState.exchange(1) != 0) return;
    g_migWanted = true;
    SetEvent(g_qEvent);
}

void WriteItem(const Item& it, std::vector<uint8_t>& wbuf) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    AcquireSRWLockExclusive(&g_idxLock);
    bool dup = false;
    if (it.tag == kTagShader) dup = g_fileSh.count(it.key) != 0;
    if (it.tag == kTagRootSig) dup = g_fileRs.count(it.key) != 0;
    if (it.tag == kTagPso) dup = g_fileRecIds.count(it.key) != 0;
    ReleaseSRWLockExclusive(&g_idxLock);
    if (dup) return;
    const uint64_t chunk = 16 + it.data.size();
    if ((it.tag == kTagPso && g_fileRecIds.size() >= kMaxRecords) || g_end + wbuf.size() + chunk > g_cfg.maxBytes) {
        if (!g_full.exchange(true)) LOG("journal full (%.1f MB, %zu PSOs) - nothing new is journaled", (double)g_end / 1048576.0,
                                        g_fileRecIds.size());
        g_dropped.fetch_add(1);
        return;
    }
    const uint64_t at = g_end + wbuf.size();
    uint32_t hd[4] = {it.tag, (uint32_t)it.data.size(), 0, 0};
    const uint64_t sum = Hash128(it.data.data(), it.data.size()).a;
    memcpy(hd + 2, &sum, 8);
    wbuf.insert(wbuf.end(), reinterpret_cast<uint8_t*>(hd), reinterpret_cast<uint8_t*>(hd) + 16);
    wbuf.insert(wbuf.end(), it.data.begin(), it.data.end());
    AcquireSRWLockExclusive(&g_idxLock);
    if (it.tag == kTagShader) g_fileSh.emplace(it.key, Loc{at + 16, (uint32_t)it.data.size(), sum}), ++g_shaders;
    if (it.tag == kTagRootSig) g_fileRs.emplace(it.key, Loc{at + 16, (uint32_t)it.data.size(), sum}), ++g_rootSigs;
    if (it.tag == kTagPso) g_fileRecIds.insert(it.key), ++g_newRecs;
    ReleaseSRWLockExclusive(&g_idxLock);
}
void Flush(std::vector<uint8_t>& wbuf) {
    if (wbuf.empty() || g_file == INVALID_HANDLE_VALUE) return;
    if (!WriteAll(g_file, g_end, wbuf.data(), wbuf.size())) {
        LOG("write failed (error %lu) - journal off for this session", GetLastError());
        g_full = true;
        CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    } else {
        g_end += wbuf.size();
        g_fileBytes = g_end;
    }
    wbuf.clear();
}

DWORD WINAPI WriterMain(LPVOID) {
    // Low CPU priority, LOW (not very low) I/O priority (#160246). THREAD_MODE_BACKGROUND_BEGIN puts every I/O of the thread at
    // very-low priority, which Windows serves only when the disk has no other work: on a busy HDD the journal's extending
    // writes waited > 10 s per batch, so queued records were still unwritten at exit (lost) and the next launch prewarmed a
    // partial journal. The journal's writes are a few KB per batch; low priority still yields to the game's own reads.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    while (!g_gameDev) Sleep(50);
    ID3D12Device* dev = static_cast<ID3D12Device*>(g_gameDev);
    dev->AddRef();
    try {
        OpenJournal(dev);
    } catch (...) {
        LOG("out of memory while indexing the journal - journal off for this session");
        g_full = true;
    }
    dev->Release();
    g_loaded = true;
    SetEvent(g_loadedEvent);
    std::vector<uint8_t> wbuf;
    std::vector<Item> batch;
    for (;;) {
        WaitForSingleObject(g_qEvent, 500);
        if (g_migWanted.exchange(false)) {  // the gate: before any runtime record is appended
            Flush(wbuf);
            try {
                Migrate();
            } catch (...) {
                LOG("journal migration: out of memory - boot-list records stay (the prewarm skips them)");
            }
            MigDone();
        }
        AcquireSRWLockExclusive(&g_qLock);
        batch.swap(g_q);
        g_qBytes = 0;
        ReleaseSRWLockExclusive(&g_qLock);
        // records held back for a removed shader first (retried every pass; given up after kPendingMs)
        const ULONGLONG now = GetTickCount64();
        uint64_t resolved = 0;
        for (size_t i = 0; i < g_pending.size();) {
            bool done = ShadersReady(g_pending[i].it);
            if (done) {
                try {
                    WriteItem(g_pending[i].it, wbuf);
                } catch (...) {
                    g_dropped.fetch_add(1);
                }
            } else if (now - g_pending[i].since >= kPendingMs) {
                done = true;
                g_dropped.fetch_add(1);
                AcquireSRWLockExclusive(&g_lock);
                auto f = g_rec.find(g_pending[i].it.key);
                if (f != g_rec.end()) f->second &= (uint8_t)~kKnown;
                ReleaseSRWLockExclusive(&g_lock);
            }
            if (done) {
                g_pending[i] = std::move(g_pending.back());
                g_pending.pop_back();
                ++resolved;
            } else {
                ++i;
            }
        }
        uint64_t held = 0;
        for (Item& it : batch) {
            try {
                if (!ShadersReady(it)) {
                    g_pending.push_back({std::move(it), now});
                    ++held;
                    continue;
                }
                WriteItem(it, wbuf);
            } catch (...) {
                g_dropped.fetch_add(1);
            }
            if (wbuf.size() >= (1u << 20)) Flush(wbuf);
        }
        Flush(wbuf);
        g_done.fetch_add(batch.size() - held + resolved);
        batch.clear();
        batch.shrink_to_fit();
    }
}

}  // namespace detail
}  // namespace pj

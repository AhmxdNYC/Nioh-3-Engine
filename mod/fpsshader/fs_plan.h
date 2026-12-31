// fs_plan.h - replacement shader files and the PSO descs built from them (ShaderSwap: fs_swap.cpp, ShaderHot: fs_hot.cpp).
//
// Safety: game memory (descs, streams, shader blobs) is only read under __try; a fault leaves that PSO alone. A plan is a private
// copy of the game's desc / stream, the caller's own is never written. A PSO is only changed when a replacement file exists for one
// of its shaders, the file declares the same shader stage, and all stages end up as one container kind (DXBC or DXIL). A cached PSO
// blob belongs to the game's bytecode and is dropped from the copy.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "fs_swap_calc.h"

namespace fsplan {

using LogFn = void (*)(const char* fmt, ...);

struct Repl {
    psokey::Key key;  // the file's name: container digest, HASH-part digest, or f+FNV
    std::wstring path;
    std::vector<uint8_t> data;
    psokey::BlobInfo info;
    int state = 0;   // 0 not loaded, 1 ready, -1 unusable file, -2 rejected by the runtime this session
    int hotSet = -1;  // ShaderHot: set index
    int hotPol = 1;   // ShaderHot: 1 = bound while the set is ON, 0 = while it is OFF
};

// Replacement files by shader key. Filled at start; afterwards only state / data change (under the lock), so addresses are stable.
class Store {
  public:
    explicit Store(const char* tag) : tag_(tag) {}
    void SetLog(LogFn log) { log_ = log; }
    const Repl* Add(Repl&& r);  // null = added; else the file that already has this key
    size_t Size() const { return map_.size(); }
    // The ready replacement for this shader (container digest first, then the HASH digest), or null. Loads the file on first use.
    const Repl* Get(const psokey::BlobInfo& orig);
    void Disable(const psokey::Key& k, HRESULT hr, const char* then);  // the runtime refused a PSO with it: off for this session
    uint64_t Skipped() const { return (uint64_t)skipped_; }
    void CountSkip() { InterlockedIncrement64(&skipped_); }
    LogFn Log() const { return log_; }
    const char* Tag() const { return tag_; }

  private:
    std::unordered_map<psokey::Key, Repl, psokey::KeyHash> map_;
    SRWLOCK lock_ = SRWLOCK_INIT;  // never held while game memory is read or files are touched
    volatile LONG64 skipped_ = 0;
    const char* tag_;
    LogFn log_ = nullptr;
};

constexpr int kMaxStages = 8;
struct Plan {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC gfx;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cs;
    D3D12_PIPELINE_STATE_STREAM_DESC stream;
    std::vector<uint64_t> buf;  // the stream's copy, 8-byte aligned
    const void* desc = nullptr;  // the one to create from
    psokey::Key uses[kMaxStages];
    int nUses = 0;
};
// Called for every shader of the desc; returns the replacement to use or null.
using PickFn = const Repl* (*)(void* ctx, const psokey::BlobInfo& bi, const void* bytecode);
// kind = N3PSO_*. true = p.desc holds at least one replacement.
bool Build(uint32_t kind, const void* gameDesc, Store& store, PickFn pick, void* ctx, Plan& p);

bool SafeCopy(void* dst, const void* src, size_t n);
// [sec] Folder: relative to the ini's own folder; no trailing slash.
std::wstring IniFolder(const std::wstring& ini, const wchar_t* sec, const wchar_t* def);

}  // namespace fsplan

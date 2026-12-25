// savelib.cpp - see savelib.h. Save-library operations (port of tools/saves/{saveslot,bootstrap,live_title,real_root}.py) on
// top of savetree (files, JSON, verified copies) and savecrypt (save cipher / validation).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "savelib.h"
#include "savelock_calc.h"
#include "savetree.h"

namespace savelib {

namespace {
using namespace savetree;
using namespace savecrypt;

// The game lists SAVEDATA00..SAVEDATA49 per account (S45: was "50" twice).
constexpr int kGameSlots = 50;
constexpr wchar_t kGameMaxFirstDigit = L'0' + (kGameSlots - 1) / 10;  // '4'
constexpr wchar_t kAnyDigit = 0;
// "SAVEDATAnn" profile folder. S38 (kept): bootstrap copies every two-digit profile (maxFirstDigit = kAnyDigit, iswdigit),
// live import only reads the game-visible ones (maxFirstDigit = kGameMaxFirstDigit, ASCII '0'..'4').
bool IsProfileDir(const std::wstring& p, wchar_t maxFirstDigit) {
    if (p.size() != 10 || p.compare(0, 8, L"SAVEDATA") != 0) return false;
    const bool first = maxFirstDigit == kAnyDigit ? iswdigit(p[8]) != 0 : (p[8] >= L'0' && p[8] <= maxFirstDigit);
    return first && iswdigit(p[9]);
}

char g_last[1024] = "";
std::atomic<bool> g_plain{false};  // g_last is a sentence for the player, not a reason
struct ForPlayer : Refuse { using Refuse::Refuse; };
std::atomic<bool> g_stuck{false};  // this process could not remove its own lock
std::atomic<bool> g_cancel{false};
std::atomic<unsigned> g_settleMs{1000};
const char* kMarker = "NIOH3_COPY_SANDBOX_V1";

std::atomic<LogFn> g_log{nullptr};
void Say(const std::string& s) { if (LogFn f = g_log.load()) f("SaveFiles: %s", s.c_str()); }
void SetLast(const std::string& s) { snprintf(g_last, sizeof g_last, "%s", s.c_str()); }

std::string Identity(const std::wstring& root) {
    const std::wstring data = Plain(root + L"\\Savedata");
    std::vector<std::wstring> all = IsDir(data) ? SubDirs(data) : std::vector<std::wstring>{};
    std::vector<std::wstring> ids;
    for (auto& n : all) if (Digits17(n)) ids.push_back(n);
    if (ids.size() != 1) Fail("Require exactly one 17-digit account under Savedata");
    for (auto& n : all) if (n != ids[0]) Fail("Unexpected account directory");
    const std::wstring acct = data + L"\\" + ids[0];
    for (const wchar_t* rel : {L"SAVEDATA00\\SAVEDATA.BIN", L"SAVEDATA00\\BACKUP.BIN", L"SYSTEMSAVEDATA00\\SAVEDATA.BIN"}) {
        const std::wstring p = Plain(acct + L"\\" + rel);
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (!fa.nFileSizeHigh && !fa.nFileSizeLow))
            Fail("Incomplete save copy: " + RelU8(rel));
    }
    return U8(ids[0]);
}
void NameOk(const std::string& n) { if (!ValidSlotName(n.c_str())) Fail("Invalid slot/transaction name"); }

// ---------------------------------------------------------------- library (saveslot.Slots)
struct Manifest { std::string account; Tree tree; };
struct Lib {
    std::wstring root;
    explicit Lib(const std::wstring& ws) {
        root = SafeRoot(ws);
        J m = ReadJson(root + L"\\sandbox.json");
        const J* f = m.Get("format");
        if (m.t != J::Obj || m.o.size() != 1 || !f || f->t != J::Str || f->s != kMarker) Fail("Not a copy sandbox");
        ScanLinks(root);  // refuse redirected descendants before taking a lock or writing anything
    }
    void Idle() const { if (Exists(root + L"\\pending.json")) Fail("Unfinished transaction; run recover first"); }
    Manifest Verify(const std::string& name) const {
        NameOk(name);
        const std::wstring p = root + L"\\slots\\" + Wd(name);
        J m = ReadJson(p + L"\\manifest.json");
        const J* a = m.Get("account");
        if (!a || a->t != J::Str) Fail("Manifest malformed");
        Manifest out{a->s, TreeFrom(m.Get("tree"))};
        if (Inventory(p + L"\\data") != out.tree || Identity(p + L"\\data") != out.account) Fail("Slot checksum/account mismatch");
        return out;
    }
};
uint64_t Ticks(const FILETIME& t) { return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime; }
savelock::Seen Look(uint32_t pid) {
    savelock::Seen s;
    Handle p;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!h && GetLastError() == ERROR_ACCESS_DENIED) h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) { s.none = GetLastError() == ERROR_INVALID_PARAMETER; return s; }
    p.h = h;
    FILETIME made, end, kernel, user;
    if (GetProcessTimes(p.h, &made, &end, &kernel, &user)) s.start = Ticks(made);
    s.ended = WaitForSingleObject(p.h, 0) == WAIT_OBJECT_0;
    return s;
}
// A crash leaves operation.lock behind. It is removed only when the process that made it is certainly gone. Read, judged and removed
// through one handle nobody else can share, so a lock another process has just made in its place is never the one that goes.
bool DeadLock(HANDLE f, savelock::Owner& o) {
    char b[64]; DWORD n = 0;
    FILETIME written{};
    return f != INVALID_HANDLE_VALUE && ReadFile(f, b, sizeof b, &n, nullptr) && GetFileTime(f, nullptr, nullptr, &written) &&
           savelock::Read(std::string(b, n), o) && savelock::Gone(o, Look(o.pid), Ticks(written));
}
bool DropDeadLock(const std::wstring& path) {
    savelock::Owner o;
    {   // a look that does not get in a living owner's way
        Handle f;
        f.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (!DeadLock(f.h, o)) return false;
    }
    Handle f;
    f.h = CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (!DeadLock(f.h, o)) return false;
    FILE_DISPOSITION_INFO del{TRUE};
    if (!SetFileInformationByHandle(f.h, FileDispositionInfo, &del, sizeof del)) return false;
    Say("removed the lock of an operation that never finished (process " + std::to_string(o.pid) + " is gone)");
    return true;
}
// Removes the lock if it still says it is ours. Read and removed through one handle, as in DropDeadLock. A file someone reads is tried again.
DWORD DropOwnLock(const std::wstring& path, const std::string& mine) {
    return Patiently([&]() -> BOOL {
        Handle f;
        f.h = CreateFileW(path.c_str(), GENERIC_READ | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (f.h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
        char b[64]; DWORD n = 0;
        if (!ReadFile(f.h, b, sizeof b, &n, nullptr)) return FALSE;
        if (std::string(b, n) != mine) { SetLastError(ERROR_INVALID_OWNER); return FALSE; }
        FILE_DISPOSITION_INFO del{TRUE};
        const BOOL ok = SetFileInformationByHandle(f.h, FileDispositionInfo, &del, sizeof del);
        const DWORD e = GetLastError();  // closing the handle must not change it
        CloseHandle(f.h);
        f.h = INVALID_HANDLE_VALUE;
        SetLastError(e);
        return ok;
    });
}
struct Lock {
    std::wstring path;
    std::string mine;
    explicit Lock(const Lib& l) {
        const std::wstring want = l.root + L"\\operation.lock", tmp = want + L"." + RandHex() + L".tmp";
        savelock::Owner me;
        me.pid = GetCurrentProcessId();
        FILETIME made, end, kernel, user;
        if (GetProcessTimes(GetCurrentProcess(), &made, &end, &kernel, &user)) me.start = Ticks(made);
        // written beside it, then renamed without replacing: whoever sees the lock also sees whose it is
        mine = savelock::Text(me);
        try { WriteNew(tmp, mine); } catch (const std::exception&) { DeleteFileW(tmp.c_str()); throw; }
        const auto take = [&] { return MoveFileW(tmp.c_str(), want.c_str()); };
        DWORD e = Patiently(take);
        if (e && DropDeadLock(want)) e = Patiently(take);
        if (e) {
            DeleteFileW(tmp.c_str());
            if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION) throw Held("Library lock failed (" + std::to_string(e) + ")");
            if (g_stuck.load()) throw ForPlayer("The save library is still locked (virus scan?). Your saves are unchanged. Restart the game to free it.");
            Fail("Library is locked by another operation");
        }
        path = want;
        g_stuck.store(false);
    }
    ~Lock() {
        if (path.empty()) return;
        try {
            const DWORD e = DropOwnLock(path, mine);
            if (!e) return;
            if (e == ERROR_INVALID_OWNER) Say("the library's lock names another process now: left alone");
            else Say("the library's lock could not be removed (" + std::to_string(e) + "); the next start of the game does it");
            g_stuck.store(e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION);
        } catch (...) {}
    }
};
// The finished copy gets its real name. Never replaces anything.
void Publish(const std::wstring& stage, const std::wstring& target, const char* what, const std::function<void()>& ready) {
    int tries = 0;
    const DWORD e = Patiently([&] { ++tries; return MoveFileW(stage.c_str(), target.c_str()); }, ready);
    if (tries > 1) Say(std::string(what) + (e ? ": still denied after " : ": worked after ") + std::to_string(tries) + " tries, something had the files open");
    const std::string why = std::string(what) + " failed (" + std::to_string(e) + ")";
    if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION) throw Held(why);
    if (e) Fail(why);
}
bool HasUnfinished(const Lib& l) {
    for (auto& s : SubDirs(l.root + L"\\slots")) if (!s.empty() && s[0] == L'.') return true;
    return false;
}
// Under the lock: copies a crash left half-made in slots go to <library>\unfinished. Nothing is deleted; one that cannot be moved stays.
void SetAside(const Lib& l) {
    const std::wstring slots = l.root + L"\\slots\\", to = l.root + L"\\unfinished";
    const ULONGLONG until = GetTickCount64() + kHeldMs;  // for all of them together
    for (auto& s : SubDirs(l.root + L"\\slots")) {
        if (s.empty() || s[0] != L'.') continue;
        CreateDirectoryW(to.c_str(), nullptr);
        const std::wstring name = s.substr(1) + (Exists(to + L"\\" + s.substr(1)) ? L"-" + RandHex() : L"");
        const ULONGLONG now = GetTickCount64();
        const DWORD e = Patiently([&] { return MoveFileW((slots + s).c_str(), (to + L"\\" + name).c_str()); }, {}, until > now ? until - now : 0);
        if (!e) Say("an unfinished copy was moved to unfinished\\" + U8(name));
        else Say("an unfinished copy could not be moved (" + std::to_string(e) + "): slots\\" + U8(s));
    }
}
// What a crash left in the library. Another operation at work right now (here or in another process) keeps its lock and its copy.
void CleanUp(const Lib& l) {
    if (!Exists(l.root + L"\\operation.lock") && !HasUnfinished(l)) return;
    try {
        Lock lock(l);
        SetAside(l);
    } catch (const std::exception& e) { Say(std::string("nothing cleaned up: ") + e.what()); }
}
void InitLib(const std::wstring& r) {
    const std::wstring root = SafeRoot(r);
    MkdirNew(root);  // must be NEW; cannot designate existing real saves
    for (const wchar_t* n : {L"current", L"slots", L"transactions"}) MkdirNew(root + L"\\" + n);
    WriteAtomic(root + L"\\sandbox.json", Obj().S("format", kMarker).Str());
}
std::string ManifestJson(const std::string& account, const Tree& t) { return "{\"account\": " + Esc(account) + ", \"tree\": " + t.Json() + "}"; }

uint64_t NewestStamp(const std::wstring& accountDir) {
    uint64_t best = 0;
    for (int i = 0; i < kGameSlots; ++i) {
        wchar_t n[32]; swprintf(n, 32, L"\\SAVEDATA%02d\\SAVEDATA.BIN", i);
        const std::wstring f = accountDir + n;
        if (!IsFile(f)) continue;
        std::string h = HeaderPlain(ReadHead(f, kHdr));
        if (h.size() >= kHdr && h.compare(0, 6, "RNNUSR") == 0) best = std::max(best, Rd<uint64_t>(h, 0x20));
    }
    return best;
}

// ---------------------------------------------------------------- gate / cancel (live_title guard)
struct Guard {
    GateFn gate; std::wstring cancel, root;
    void Check() const {
        if (g_cancel.load() || (!cancel.empty() && Exists(cancel))) Fail("Cancelled");
        Plain(root);
        if (gate && !gate()) Fail("Title/save state changed");
    }
    void Settle() const {
        Check();
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < g_settleMs.load()) {
            Sleep(100);
            if (gate && !gate()) Fail("Title changed during 1-second admission");
        }
        Check();
    }
};

// ---------------------------------------------------------------- operations
struct ProfilePick { std::wstring name; std::string blob; uint64_t savedAt = 0; };
// S37: one profile becomes "My current save", several become "My save NN" (NN = the profile folder digits).
std::string SlotNameFor(const ProfilePick& p, size_t profiles) { return profiles == 1 ? "My current save" : "My save " + U8(p.name.substr(8)); }

bool Bootstrap(const std::wstring& sandbox, const std::wstring& saveRoot) {
    const std::wstring root = SafeRoot(sandbox), source = Plain(saveRoot);
    if (IsDriveRoot(root) || !Disjoint(root, source)) Fail("Library and source must be separate non-root directories");
    if (Exists(root)) {  // existing_library()
        Lib lib(root);
        lib.Idle();
        CleanUp(lib);
        for (const wchar_t* n : {L"current", L"slots", L"transactions"}) if (!IsDir(root + L"\\" + n)) Fail("Incomplete library");
        std::vector<std::string> names;
        for (auto& s : SubDirs(root + L"\\slots")) {
            if (!s.empty() && s[0] == L'.') continue;  // an unfinished copy is not a save
            lib.Verify(U8(s));
            names.push_back(U8(s));
        }
        SetLast("{\"state\": \"existing\", \"slots\": " + std::to_string(names.size()) + ", \"changed\": false}");
        return true;
    }
    const Tree before = Inventory(source);
    const std::wstring accounts = source + L"\\Savedata";
    std::vector<std::wstring> ids = IsDir(accounts) ? SubDirs(accounts) : std::vector<std::wstring>{};
    if (ids.size() != 1 || !Digits17(ids[0])) Fail("Require exactly one Steam account");
    const std::wstring accountW = ids[0];
    const std::string account = U8(accountW);
    std::vector<std::wstring> profiles;
    for (auto& p : SubDirs(accounts + L"\\" + accountW))
        if (IsProfileDir(p, kAnyDigit)) profiles.push_back(p);
    if (profiles.empty()) Fail("No user saves to copy");
    if (!IsFile(accounts + L"\\" + accountW + L"\\SYSTEMSAVEDATA00\\SAVEDATA.BIN")) Fail("Missing system save");
    MkdirP(Parent(root));
    Plain(Parent(root));
    const std::wstring stage = root + L".bootstrap-" + RandHex();
    InitLib(stage);
    const std::wstring backup = stage + L"\\backups";
    MkdirNew(backup);
    if (CopyVerified(source, backup + L"\\initial") != before) Fail("Source changed before backup");
    const std::wstring snap = backup + L"\\initial\\Savedata\\" + accountW;
    std::vector<ProfilePick> picks;
    std::string meta = "{";
    for (auto& p : profiles) {
        ProfilePick pk{p, ReadAll(snap + L"\\" + p + L"\\SAVEDATA.BIN"), 0};
        std::string err;
        if (!ValidateSave(pk.blob, account, &pk.savedAt, &err)) Fail(U8(p) + ": " + err);
        meta += (picks.empty() ? "" : ", ") + Esc(U8(p)) + ": " + Obj().N("savedAt", pk.savedAt).S("sha256", ShaOf(pk.blob)).Str();
        picks.push_back(std::move(pk));
    }
    meta += "}";
    std::vector<std::string> names;
    Lib stageLib(stage);
    for (auto& pk : picks) {
        const std::string name = SlotNameFor(pk, picks.size());
        const std::wstring slot = stage + L"\\slots\\" + Wd(name), data = slot + L"\\data", dest = data + L"\\Savedata\\" + accountW;
        MkdirNew(slot);
        MkdirP(dest);
        MkdirNew(dest + L"\\SAVEDATA00");  // normalize the profile to slot 00 so each snapshot is unambiguous
        for (const wchar_t* fn : {L"SAVEDATA.BIN", L"BACKUP.BIN"}) WriteNew(dest + L"\\SAVEDATA00\\" + fn, pk.blob);
        CopyVerified(snap + L"\\SYSTEMSAVEDATA00", dest + L"\\SYSTEMSAVEDATA00");
        WriteAtomic(slot + L"\\manifest.json", ManifestJson(account, Inventory(data)));
        stageLib.Verify(name);
        names.push_back(name);
    }
    const auto newest = std::max_element(picks.begin(), picks.end(), [](const ProfilePick& a, const ProfilePick& b) { return a.savedAt < b.savedAt; });
    const std::string selected = SlotNameFor(*newest, picks.size());
    const std::wstring selData = stage + L"\\slots\\" + Wd(selected) + L"\\data";
    CopyTreeInto(selData, stage + L"\\current", Inventory(selData));  // current is a separate normalized copy
    Identity(stage + L"\\current");
    std::string slotsJson = "[";
    for (size_t i = 0; i < names.size(); ++i) slotsJson += (i ? ", " : "") + Esc(names[i]);
    slotsJson += "]";
    WriteAtomic(stage + L"\\bootstrap.json", Obj().S("source", U8(source)).S("backup", "backups/initial").Raw("tree", before.Json())
                                                 .Raw("profiles", meta).Raw("slots", slotsJson).Str());
    Publish(stage, root, "Library publication", [&] {
        if (Inventory(source) != before || Inventory(backup + L"\\initial") != before) Fail("Source or backup changed; refusing publication");
        if (Exists(root)) Fail("Library appeared during preparation; nothing overwritten");
    });
    SetLast(Obj().S("state", "created").Raw("slots", slotsJson).S("backup", U8(root + L"\\backups\\initial"))
                .N("source_files", before.files.size()).B("changed", true).Str());
    return true;
}

bool LiveImport(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token,
                bool makeNewest, GateFn gate) {
    Lib lib(sandbox);
    NameOk(slot);
    NameOk(U8(token));
    const std::wstring root = Plain(saveRoot);
    if (IsDriveRoot(root) || !Disjoint(root, lib.root)) Fail("Save root and library must be disjoint, non-root directories");
    const std::wstring request = lib.root + L"\\request-" + token;
    MkdirNew(request);  // nonce consumed even on failure; the receipt says imported, never loaded
    Obj receipt;
    receipt.S("state", "preparing").S("slot", slot).B("loaded", false);
    auto record = [&] { WriteAtomic(request + L"\\receipt.json", receipt.Str()); };
    record();
    Guard g{gate, lib.root + L"\\cancel-" + token, root};
    std::wstring txDir, published;  // published: the new profile is in the save folder
    try {
        Lock lock(lib);
        SetAside(lib);
        lib.Idle();
        g.Settle();
        const Manifest manifest = lib.Verify(slot);
        const std::string account = Identity(root);
        if (manifest.account != account) Fail("Cross-account import refused");
        const std::wstring accountW = Wd(account);
        const std::wstring source = lib.root + L"\\slots\\" + Wd(slot) + L"\\data\\Savedata\\" + accountW;
        std::vector<std::wstring> cands;
        for (auto& p : SubDirs(source))
            if (IsProfileDir(p, kGameMaxFirstDigit)) cands.push_back(p);
        if (cands.empty()) Fail("No user save in the snapshot");
        // A full-root snapshot (menu backup) holds several profiles: import the newest valid one (the Python helper refused).
        ProfilePick pick;
        std::string lastErr = "No valid user save in the snapshot";
        for (auto& c : cands) {
            ProfilePick pk{c, ReadAll(source + L"\\" + c + L"\\SAVEDATA.BIN"), 0};
            std::string err;
            if (!ValidateSave(pk.blob, account, &pk.savedAt, &err)) { lastErr = U8(c) + ": " + err; continue; }
            if (pick.blob.empty() || pk.savedAt > pick.savedAt) pick = std::move(pk);
        }
        if (pick.blob.empty()) Fail(lastErr);
        Obj meta;
        meta.N("savedAt", pick.savedAt).S("sha256", ShaOf(pick.blob)).S("source_slot", U8(pick.name));
        g.Check();
        std::string blob = pick.blob;
        if (makeNewest) { blob = Restamp(blob, NewestStamp(root + L"\\Savedata\\" + accountW)); meta.B("restamped", true); }
        if (lib.Verify(slot).tree != manifest.tree) Fail("Source snapshot changed");
        const Tree before = Inventory(root);
        txDir = lib.root + L"\\transactions\\live-" + RandHex();
        MkdirNew(txDir);
        if (CopyVerified(root, txDir + L"\\backup") != before) Fail("Root changed during mandatory backup");
        WriteAtomic(txDir + L"\\backup.json", Obj().S("root", U8(root)).Raw("tree", before.Json()).B("verified", true).Str());
        g.Check();
        const std::wstring accountDir = root + L"\\Savedata\\" + accountW;
        std::wstring target;
        for (int i = 0; i < kGameSlots && target.empty(); ++i) {
            wchar_t n[16]; swprintf(n, 16, L"\\SAVEDATA%02d", i);
            if (!Exists(accountDir + n)) target = accountDir + n;
        }
        static_assert(kGameSlots == 50, "message text below");
        if (target.empty()) Fail("All 50 game slots occupied; nothing overwritten");
        // Stage beside root, outside the game enumerator, on the same volume.
        const std::wstring stage = Parent(root) + L"\\" + Leaf(root) + L".live-incoming-" + RandHex();
        MkdirNew(stage);
        for (const wchar_t* fn : {L"SAVEDATA.BIN", L"BACKUP.BIN"}) WriteNew(stage + L"\\" + fn, blob);
        const Tree expected = Inventory(stage);
        const std::string want = ShaOf(blob);
        for (auto& kv : expected.files) if (kv.second.sha != want) Fail("Staged profile verification failed");
        receipt.S("state", "prepared").S("target", U8(target)).S("backup", U8(txDir + L"\\backup")).S("stage", U8(stage)).Raw("metadata", meta.Str());
        record();
        WriteAtomic(txDir + L"\\receipt.json", receipt.Str());
        Publish(stage, target, "Import publication", [&] {
            if (Inventory(root) != before || Inventory(txDir + L"\\backup") != before) Fail("Save root or backup changed before import");
            if (Inventory(stage) != expected) Fail("Stage changed before import");
            g.Check();
            Plain(target);
            if (Exists(target)) Fail("Target slot appeared; nothing overwritten");
        });
        published = Leaf(target);
        wchar_t ins[200];
        swprintf(ins, 200, L"Choose Load Game and select %s; Continue selects newest timestamp.", Leaf(target).c_str());
        receipt.S("state", "imported").S("instruction", U8(ins));
        try { g.Check(); receipt.S("gate_after", "idle"); } catch (const std::exception& e) { receipt.S("gate_after", std::string("changed: ") + e.what()); }
        // Never remove a published slot after gate loss: the native loader may already be reading it.
        record();
        WriteAtomic(txDir + L"\\receipt.json", receipt.Str());
        SetLast(receipt.Str());
        return true;
    } catch (const std::exception& e) {
        receipt.S("error", e.what());
        if (published.empty()) receipt.S("state", "refused");
        try { record(); } catch (...) {}
        if (published.empty()) throw;
        Say(std::string("the save was added, then: ") + e.what());
        throw ForPlayer("Your save was added as " + U8(published) + ", but the library could not note it. Choose Load Game.");
    }
}

bool Backup(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& name, const std::wstring& token, GateFn gate) {
    Lib lib(sandbox);
    NameOk(name);
    const std::wstring root = Plain(saveRoot);
    if (Leaf(root).empty() || IsDriveRoot(root)) Fail("Filesystem root forbidden");
    if (!Disjoint(root, lib.root)) Fail("Save root and workspace must be disjoint");
    Guard g{gate, token.empty() ? L"" : lib.root + L"\\cancel-" + token, root};
    Lock lock(lib);
    SetAside(lib);
    lib.Idle();
    g.Settle();
    const std::string account = Identity(root);
    const std::wstring target = lib.root + L"\\slots\\" + Wd(name);
    if (Exists(target)) Fail("Slot exists; never overwrite");
    const std::wstring stage = lib.root + L"\\slots\\.stage-" + RandHex();
    MkdirNew(stage);
    const Tree tree = CopyVerified(root, stage + L"\\data");
    g.Check();
    WriteAtomic(stage + L"\\manifest.json", ManifestJson(account, tree));
    Publish(stage, target, "Snapshot publication", [&] {
        g.Check();
        if (Exists(target)) Fail("Slot exists; never overwrite");
    });
    SetLast(Obj().S("saved", name).N("files", tree.files.size()).B("real_root", true).Str());
    return true;
}

// blocked: what the player reads when Windows denied a rename to the end. True at every place that throws Held, see Publish and WriteAtomic.
template <class F> bool Run(const char* blocked, F&& f) {
    g_last[0] = 0;
    g_plain.store(false);
    try { return f(); }
    catch (const ForPlayer& e) { SetLast(e.what()); g_plain.store(true); }
    catch (const Held& e) { Say(e.what()); SetLast(blocked); g_plain.store(true); }
    catch (const std::exception& e) { SetLast(e.what()); }
    catch (...) { SetLast("unexpected error"); }
    return false;
}

using Op = std::function<bool()>;
DWORD WINAPI Worker(LPVOID p) {
    std::unique_ptr<Op> op((Op*)p);
    return (*op)() ? 0 : 1;
}
// N7: one "run op on a worker" behind the Start* entry points (each op is a Run* call, so LastResult is set as before).
void* StartOp(Op op) {
    g_cancel.store(false);
    g_last[0] = 0;
    g_plain.store(false);
    HMODULE self = nullptr;  // keep the .asi mapped while a worker runs
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&Worker), &self);
    Op* j = new Op(std::move(op));
    HANDLE h = CreateThread(nullptr, 1 << 20, Worker, j, 0, nullptr);
    if (!h) { SetLast("worker thread could not start (" + std::to_string(GetLastError()) + ")"); delete j; }
    return h;
}

}  // namespace

const char* LastResult() { return g_last; }
bool LastIsPlain() { return g_plain.load(); }
bool StillLocked() { return g_stuck.load(); }
void RequestCancel() { g_cancel.store(true); }
void SetLog(LogFn log) { g_log.store(log); }
void SetSettleMs(unsigned ms) { g_settleMs.store(ms); }

bool RunBootstrap(const std::wstring& sandbox, const std::wstring& saveRoot) { return Run("No save library: a virus scan or write protection blocked it. Your saves are unchanged. Restart to retry.", [&] { return Bootstrap(sandbox, saveRoot); }); }
bool RunLiveImport(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, bool makeNewest, GateFn gate) {
    return Run("Not imported: a virus scan or write protection blocked it. Your saves are unchanged. Try again.", [&] { return LiveImport(sandbox, saveRoot, slot, token, makeNewest, gate); });
}
bool RunBackup(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, GateFn gate) {
    return Run("No backup made: a virus scan or write protection blocked it. Your saves are unchanged. Try again.", [&] { return Backup(sandbox, saveRoot, slot, token, gate); });
}
bool VerifySlot(const std::wstring& sandbox, const std::string& slot) { return Run("", [&] { Lib(sandbox).Verify(slot); return true; }); }

void* StartBootstrap(const std::wstring& sandbox, const std::wstring& saveRoot) {
    return StartOp([=] { return RunBootstrap(sandbox, saveRoot); });
}
void* StartLiveImport(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, bool makeNewest, GateFn gate) {
    return StartOp([=] { return RunLiveImport(sandbox, saveRoot, slot, token, makeNewest, gate); });
}
void* StartBackup(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, GateFn gate) {
    return StartOp([=] { return RunBackup(sandbox, saveRoot, slot, token, gate); });
}

}  // namespace savelib

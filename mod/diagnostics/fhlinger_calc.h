// fhlinger_calc.h - FileLinger's bookkeeping, game-free (fhlinger.cpp supplies the game through an Env; tests/fhlinger_test.cpp
// supplies a simulated one). #299: lingering handles that left the ring without a close leaked the game's open-file slots.
//
// The game (3.00.01 / 3.00.02; v2.02 the same at other RVAs) allows `cap` (64) open archive files per owner: Acquire's open
// does owner+88h open++ and refuses the load above owner+84h cap. The slot comes back ONLY in close (the call FileLinger
// takes over in Release: open--). Neither the entry's destructor nor its refcount-zero path closes. So every lingering handle
// that leaves the ring without a close keeps its slot for the rest of the session. The 2.0.23 code did that in three ways:
//   - an entry whose refcount reached 0 while it lingered: unregistered, later destroyed or rebuilt (handle field zeroed);
//     the ring then held a dead pointer, EvictOne skipped it (`!IsEntry(e)`) or saw handle 0 ("in use") and dropped it;
//   - Push into a full ring dropped the entry silently;
//   - (pointer reads of a freed entry: same path).
// Report #292 / #294 / #299 (i7-6700, FileLinger=1): loads slowed down over the session, "at cap 35843" although FileLinger
// keeps a handle only while open <= cap - FileLingerFree (40), then a 930 s load and a 21 min hang.
//
// Now (every way out of the ring closes the handle first, through the game's own close, so open-- always happens):
//   OnRefZero  : the entry's refcount reached 0 (vtable +8 wrapper, BEFORE the game unregisters it): out of the ring and,
//                when it still holds a lingering handle (users 0, handle set), closed. The ring never holds an entry nobody
//                references, so it never holds a dead pointer either.
//   OnLastRelease: keep only when the ring has room under its lock; ring full -> close now (counted "closed, ring full").
//   EvictOne   : pop + try-lock + close all under the ring lock (OnRefZero waits for it), so a popped entry cannot die in between.
//   Valve      : before a fresh open (BeforeAcquire), open >= cap - valve -> close lingering handles until it is below again.
//                OnLastRelease never keeps one at open > cap - free (free >= valve + 4), so FileLinger never fills the cap.
#pragma once
#include <atomic>
#include <cstdint>

namespace fhlcalc {

// Lingering entries, least recently released first. Not thread-safe: the caller holds the ring lock.
template <int N>
struct Ring {
    uintptr_t a[N] = {};
    int head = 0, count = 0;
    int Count() const { return count; }
    bool Full() const { return count >= N; }
    bool Contains(uintptr_t e) const {
        for (int i = 0; i < count; ++i)
            if (a[(head + i) % N] == e) return true;
        return false;
    }
    bool Remove(uintptr_t e) {
        for (int i = 0; i < count; ++i) {
            if (a[(head + i) % N] != e) continue;
            for (int j = i; j + 1 < count; ++j) a[(head + j) % N] = a[(head + j + 1) % N];
            --count;
            return true;
        }
        return false;
    }
    bool PushBack(uintptr_t e) {  // false = full (the caller closes e instead: never dropped)
        if (count >= N) return false;
        a[(head + count) % N] = e;
        ++count;
        return true;
    }
    uintptr_t PopOldest() {
        if (!count) return 0;
        const uintptr_t e = a[head];
        head = (head + 1) % N;
        --count;
        return e;
    }
};

// Ini clamps: FileLingerMax 1..N-4, FileLingerFree >= valve + 4 (a kept handle never sits in the valve's zone).
constexpr int kValve = 4;  // the valve closes lingering handles while open >= cap - kValve
inline int ClampMax(int v, int ring) { return v < 1 ? 1 : v > ring - 4 ? ring - 4 : v; }
inline int ClampFree(int v) { return v < kValve + 4 ? kValve + 4 : v; }
// OnLastRelease: room to keep one more handle (cap known and larger than `free`, ring below max, open count below cap - free).
inline bool RoomToKeep(int lingering, int maxLinger, int open, int cap, int freeSlots) {
    return cap > freeSlots && lingering < maxLinger && open <= cap - freeSlots;
}
// Valve: the open count is within kValve slots of the cap (a fresh open could be refused / the game is near its limit).
inline bool ValveNeeded(int open, int cap) { return cap > kValve && open >= cap - kValve; }

struct Stats {
    std::atomic<uint64_t> kept{0}, reused{0}, evicted{0}, busy{0}, inUse{0}, closedNow{0}, closedFull{0}, refZero{0},
        refZeroUnlisted{0}, valveTrips{0}, valveClosed{0}, lost{0};
    std::atomic<int> openNow{0}, capNow{0}, peak{0};
    void NoteOpen(int open, int cap) {
        openNow.store(open, std::memory_order_relaxed);
        capNow.store(cap, std::memory_order_relaxed);
        int p = peak.load(std::memory_order_relaxed);
        while (open > p && !peak.compare_exchange_weak(p, open, std::memory_order_relaxed)) {
        }
    }
};

// Env (all game access; the real one reads/writes game memory, the test one simulates it):
//   bool IsEntry(e); uintptr_t Owner(e); uintptr_t Handle(e); int Users(e); int Open(owner); int Cap(owner);
//   bool TryLock(e); void Lock(e); void Unlock(e)    - the entry's own spinlock (+34h)
//   void Close(e)                                      - the game's close: handle -> 0, owner open--
//   void LockRing(); void UnlockRing()                - FileLinger's ring lock
template <class Env, int N>
struct Linger {
    Env* env = nullptr;
    Ring<N> ring;
    int maxLinger = 32, freeSlots = 24;
    Stats st;

    int Count() {
        env->LockRing();
        const int n = ring.Count();
        env->UnlockRing();
        return n;
    }
    // Ring lock held. Close the oldest closable lingering entry. self = an entry whose spinlock the caller holds (skipped and
    // left out of the ring: the caller decides about it). Busy entries go to the back. Returns true when one was closed.
    bool EvictOneLocked(uintptr_t self) {
        for (int tries = ring.Count(); tries > 0; --tries) {
            const uintptr_t e = ring.PopOldest();
            if (!e) return false;
            if (e == self) continue;  // OnLastRelease(self) keeps or closes it right after
            if (!env->IsEntry(e)) {  // cannot happen since OnRefZero (the ring holds referenced entries only); counted, never touched
                st.lost.fetch_add(1, std::memory_order_relaxed);
                continue;
            }
            if (!env->TryLock(e)) {
                st.busy.fetch_add(1, std::memory_order_relaxed);
                ring.PushBack(e);  // just popped: always room
                continue;
            }
            bool closed = false;
            if (env->Users(e) == 0 && env->Handle(e) != 0) {
                env->Close(e);
                closed = true;
            } else {
                // users > 0: in use again, it comes back at its next last release (its handle is the user's now).
                st.inUse.fetch_add(1, std::memory_order_relaxed);
            }
            env->Unlock(e);
            if (closed) {
                st.evicted.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }
        return false;
    }
    bool EvictOne(uintptr_t self) {
        env->LockRing();
        const bool r = EvictOneLocked(self);
        env->UnlockRing();
        return r;
    }

    // Release's last user let go: e's spinlock is held, users == 0. Keep the handle (ring) or close it now; never neither.
    void OnLastRelease(uintptr_t e) {
        if (!env->IsEntry(e) || env->Handle(e) == 0) {
            env->Close(e);
            return;
        }
        const uintptr_t owner = env->Owner(e);
        const int cap = owner ? env->Cap(owner) : 0;
        env->LockRing();
        ring.Remove(e);  // kept before, used again, released again: back to the newest place
        bool keep = false, full = false;
        if (cap > freeSlots) {
            st.NoteOpen(env->Open(owner), cap);
            for (int i = 0; i < 2 && !RoomToKeep(ring.Count(), maxLinger, env->Open(owner), cap, freeSlots); ++i)
                if (!EvictOneLocked(e)) break;
            if (RoomToKeep(ring.Count(), maxLinger, env->Open(owner), cap, freeSlots)) {
                keep = ring.PushBack(e);
                full = !keep;
            }
        }
        env->UnlockRing();
        if (keep) {
            st.kept.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        st.closedNow.fetch_add(1, std::memory_order_relaxed);
        if (full) st.closedFull.fetch_add(1, std::memory_order_relaxed);
        env->Close(e);
    }

    // Before the game's Acquire (no lock held). A fresh open near the cap: close lingering handles first (the valve).
    void BeforeAcquire(uintptr_t e) {
        if (!env->IsEntry(e)) return;
        if (env->Handle(e) != 0) {
            st.reused.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const uintptr_t owner = env->Owner(e);
        if (!owner) return;
        const int cap = env->Cap(owner);
        const int open = env->Open(owner);
        st.NoteOpen(open, cap);
        if (!ValveNeeded(open, cap)) return;
        st.valveTrips.fetch_add(1, std::memory_order_relaxed);
        env->LockRing();
        for (int i = 0; i < N && ValveNeeded(env->Open(owner), cap); ++i) {
            if (!EvictOneLocked(0)) break;
            st.valveClosed.fetch_add(1, std::memory_order_relaxed);
        }
        env->UnlockRing();
    }

    // The entry's refcount just reached 0 (before the game unregisters it). Nobody references it: out of the ring, and a
    // lingering handle (users 0, handle set) is closed so its slot comes back. In stock code the handle is always closed
    // by then (last release); this is FileLinger's own handle.
    void OnRefZero(uintptr_t e) {
        env->LockRing();  // after this, no EvictOne holds e (pop + lock + close happen under the ring lock)
        const bool listed = ring.Remove(e);
        env->UnlockRing();
        env->Lock(e);
        if (env->Users(e) == 0 && env->Handle(e) != 0) {
            env->Close(e);
            st.refZero.fetch_add(1, std::memory_order_relaxed);
            if (!listed) st.refZeroUnlisted.fetch_add(1, std::memory_order_relaxed);
        }
        env->Unlock(e);
    }
};

}  // namespace fhlcalc

// view_worker.h - the paint thread of the new menu look. The Present thread posts the newest view and takes the finished hit boxes;
// both are try-only, so it never waits for a paint. The thread is made when the menu first opens and sleeps while nothing is posted.
// The finished pixels go to the overlay through `publish` (it swaps a buffer, no copy under its lock).
#pragma once
#include <windows.h>
#include "view_bind.h"

namespace lookwork {

struct Result {
    std::vector<N3MenuHit> hits;
    uint64_t seq = 0;    // the posted view these boxes belong to (0 = none yet)
    uint32_t page = 0;
    float scroll = 0, scrollMax = 0;
    rowmark::List rows;  // the rows of that view: what each box is
};
// Lines [y0, y1) differ from the picture before. w = 0: take the picture down and hand its buffer back.
using PublishFn = bool (*)(std::vector<uint8_t>& px, int w, int h, int y0, int y1);

// no C++ objects here: __try
inline int SafePaint(const N3MenuUiApi* api, const N3MenuView* v, N3MenuPicture* out) {
    __try {
        return api->paint(v, out) == 1 && out->bgra && out->w > 0 && out->h > 0 && out->stride >= out->w * 4 && out->hit_count >= 0 &&
               (out->hits || !out->hit_count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
inline int SafeCopy(uint8_t* dst, const N3MenuPicture* p) {
    __try {
        for (int y = 0; y < p->h; ++y) memcpy(dst + (size_t)y * p->w * 4, (const uint8_t*)p->bgra + (size_t)y * p->stride, (size_t)p->w * 4);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

class Worker {
public:
    // Present thread. False = the thread could not be made.
    bool Start(const N3MenuUiApi* api, PublishFn publish) {
        if (th_) return true;
        api_ = api;
        publish_ = publish;
        if (!ev_) ev_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ev_) return false;
        th_ = CreateThread(nullptr, 0, Main, this, 0, nullptr);
        return th_ != nullptr;
    }
    // Present thread: the newest view wins. False = the mailbox was busy for this instant: post again next frame.
    bool Post(const lookview::View& v, uint64_t* seq) {
        if (!th_ || !TryAcquireSRWLockExclusive(&lock_)) return false;
        in_ = v;
        *seq = ++inSeq_;
        InterlockedExchange(&rest_, 0);  // open again: a buffer given back now would take the new picture with it
        ReleaseSRWLockExclusive(&lock_);
        SetEvent(ev_);
        return true;
    }
    // Present thread: copies a result newer than `r`.
    bool Take(Result& r) {
        if ((uint64_t)InterlockedCompareExchange64(&done_, 0, 0) <= r.seq || !TryAcquireSRWLockShared(&lock_)) return false;
        r = out_;
        ReleaseSRWLockShared(&lock_);
        return true;
    }
    long Fails() { return InterlockedCompareExchange(&fails_, 0, 0); }  // paints that failed in a row
    void ForgetFails() { InterlockedExchange(&fails_, 0); }
    bool Busy() { return InterlockedCompareExchange(&busy_, 0, 0) != 0; }
    // Present thread, the menu closed: the pixel buffers are given back (the next view paints and publishes again).
    void Rest() {
        if (!th_) return;
        InterlockedExchange(&rest_, 1);
        SetEvent(ev_);
    }
    // Unload: no new paint after this; waits a moment for a running one, never for the thread itself (loader lock).
    void Stop() {
        InterlockedExchange(&stop_, 1);
        if (ev_) SetEvent(ev_);
        for (int i = 0; i < 200 && Busy(); ++i) Sleep(1);
    }

private:
    static DWORD WINAPI Main(LPVOID p) {
        static_cast<Worker*>(p)->Loop();
        return 0;
    }
    void Loop() {
        for (;;) {
            WaitForSingleObject(ev_, again_ ? 0 : INFINITE);
            InterlockedExchange(&busy_, 1);
            if (!InterlockedCompareExchange(&stop_, 0, 0)) {
                try {
                    if (InterlockedExchange(&rest_, 0)) Free();
                    One();
                } catch (...) {  // out of memory: counts as a failed paint, the text menu takes over
                    InterlockedIncrement(&fails_);
                }
            }
            InterlockedExchange(&busy_, 0);
            if (InterlockedCompareExchange(&stop_, 0, 0)) return;
        }
    }
    void Free() {
        if (w_ && !publish_(px_, 0, 0, 0, 0)) return;
        std::vector<uint8_t>().swap(px_);
        again_ = false;
        w_ = h_ = 0;
    }
    void One() {
        AcquireSRWLockExclusive(&lock_);
        const uint64_t seq = inSeq_;
        if (seq != curSeq_) cur_.swap(in_);
        ReleaseSRWLockExclusive(&lock_);
        const bool again = again_;
        again_ = false;
        if (seq == curSeq_ && !again) return;  // a wake-up without a new view
        curSeq_ = seq;
        const lookview::View& view = cur_.view();
        if (view.page != page_) { page_ = view.page; scroll_ = 0; }
        N3MenuPicture pic{};
        const bool hold = view.scroll >= 0;
        if (hold) scroll_ = view.scroll;
        int y0 = 0, y1 = 0;  // lines changed by all passes
        for (int pass = 0; pass < 8; ++pass) {
            pic = N3MenuPicture{};
            pic.size = (uint32_t)sizeof pic;
            if (SafePaint(api_, bound_.Set(view, scroll_), &pic) != 1) { InterlockedIncrement(&fails_); return; }
            if (pic.dirty_y1 > pic.dirty_y0) {
                y0 = y1 > y0 && y0 < pic.dirty_y0 ? y0 : pic.dirty_y0;
                y1 = y1 > pic.dirty_y1 ? y1 : pic.dirty_y1;
            }
            if (hold && !pass && pic.scroll < pic.scroll_max && (pic.scroll > scroll_ + 0.01f || pic.scroll < scroll_ - 0.01f)) {
                scroll_ += 0.001f;  // the painter went to a newly selected row: ask once more for the held place
                continue;
            }
            scroll_ = pic.scroll;
            if (hold) break;
            if (view.dialog) break;
            const float next = lookview::ScrollFix(view.rows, pic.hits, pic.hit_count, pic.scroll);
            if (next < 0 || next == pic.scroll) break;
            const float before = scroll_;
            scroll_ = next;
            if (pass && next == last_) { scroll_ = before; break; }  // two answers in turn: keep this one
            last_ = before;
        }
        if (pic.generation != gen_ || pic.w != w_ || pic.h != h_) {
            px_.resize((size_t)pic.w * (size_t)pic.h * 4);
            if (pic.w != w_ || pic.h != h_ || y1 <= y0) { y0 = 0; y1 = pic.h; }
            if (!SafeCopy(px_.data(), &pic) || !publish_(px_, pic.w, pic.h, y0, y1)) { InterlockedIncrement(&fails_); return; }
            gen_ = pic.generation; w_ = pic.w; h_ = pic.h;
        }
        AcquireSRWLockExclusive(&lock_);
        out_.hits.assign(pic.hits, pic.hits + pic.hit_count);
        out_.seq = seq;
        out_.page = view.page;
        out_.scroll = pic.scroll;
        out_.scrollMax = pic.scroll_max;
        out_.rows = lookview::Marks(view.rows);
        ReleaseSRWLockExclusive(&lock_);
        again_ = pic.unfinished != 0;  // fonts are still being looked for: the same view once more, unless a newer one is there
        InterlockedExchange64(&done_, (LONG64)seq);
        InterlockedExchange(&fails_, 0);
    }
    struct Slot {  // swapped, not copied, on the paint thread
        lookview::View v;
        void swap(lookview::View& o) { std::swap(v, o); }
        const lookview::View& view() const { return v; }
    };
    SRWLOCK lock_ = SRWLOCK_INIT;
    lookview::View in_;      // lock_
    uint64_t inSeq_ = 0;     // lock_
    Result out_;             // lock_
    volatile LONG64 done_ = 0;
    volatile LONG fails_ = 0, stop_ = 0, busy_ = 0, rest_ = 0;
    HANDLE ev_ = nullptr, th_ = nullptr;
    const N3MenuUiApi* api_ = nullptr;
    PublishFn publish_ = nullptr;
    // paint thread only
    Slot cur_;
    lookview::Bound bound_;
    uint64_t curSeq_ = 0, gen_ = 0;
    uint32_t page_ = 0;
    float scroll_ = 0, last_ = -1;
    bool again_ = false;
    int w_ = 0, h_ = 0;
    std::vector<uint8_t> px_;
};
}  // namespace lookwork

// game_aligned.h - for a test's stand-in of a game function that uses an aligned access (movaps / movdqa) on one of its pointers.
//   static void FakePush(void* ring, const uint8_t* in) { GAME_ALIGNED(in, 16); ...
// The real function crashes on such a pointer when it is not on 16. A stand-in that copies with memcpy accepts any address, so the test
// passed and the game crashed (Combo Trials, 4F0ECC). First line of the stand-in, one line per pointer; which functions and which
// arguments: docs/engineer/game-call-alignment.md. NULL passes: whether it is allowed is another question. C and C++.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>  // _exit
#define GAME_ALIGNED(p, n) \
    do { \
        if ((uintptr_t)(p) & ((uintptr_t)(n) - 1)) { \
            printf("FAIL %s:%d %s = %p is not on %d: the game's function would crash here\n", __FILE__, __LINE__, #p, (void*)(uintptr_t)(p), (int)(n)); \
            fflush(stdout); \
            _exit(3); /* not a return: the caller may sit in a __try or go on as if all were well */ \
        } \
    } while (0)

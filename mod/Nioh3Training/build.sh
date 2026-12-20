#!/usr/bin/env bash
# Builds Nioh3Training.asi with zig's clang (no MSVC needed): pip install --user ziglang
set -e
cd "$(dirname "$0")"
# crash 2026-10-18: clang SEH is call-only by default, so __try around a plain load (Rd64 etc.) emitted no handler. -fasync-exceptions
# keeps the scope on faulting loads; the __try helpers are also noinline so every call site keeps the guard.
mkdir -p build
py -m ziglang cc -target x86_64-windows-gnu -c -O2 -fms-extensions -Xclang -fasync-exceptions -Wall src/training.c -o build/training.o
# one C++ file: Training's own menu tabs (training/menu/training_pages.cpp, common/page_kit.h); exports stay the dllexport set
# The C++ file has no __try: zig clang crashes (exit 5, no message) on C++ with -fasync-exceptions, so every SEH-guarded read /
# game call it needs is a C function in training/menu/tr_pages_bridge.h, built with -fasync-exceptions in training.c.
py -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -fms-extensions -std=c++17 -Wall -fvisibility=hidden ../training/menu/training_pages.cpp build/training.o -o Nioh3Training.asi -lgdi32 -lmsimg32

# Package the generated archive table unchanged next to the ASI.
cp ../../data/boss-action-record.tsv Nioh3Training_action_records.tsv

// abort_test.cpp - abort_test.c as C++, with a pure virtual call and a C++ exception nobody catches.
#include <windows.h>
#include <thread>
namespace {
struct Base {
    Base() { Call(); }
    virtual ~Base() = default;
    __declspec(noinline) void Call() { Pure(); }
    virtual void Pure() = 0;
};
struct Derived : Base { void Pure() override {} };
void PureCall() { Derived d; }
void ThrowOnThread() { std::thread([]() noexcept { throw 42; }).join(); }
}  // namespace
#include "abort_test.c"

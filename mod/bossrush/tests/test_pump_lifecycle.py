"""Compile actual startup/activation bodies with a controlled installer; no game."""
from pathlib import Path
import subprocess
import tempfile
import os

ROOT = Path(__file__).resolve().parent.parent
main = (ROOT / "../bossrush/one/main.cpp").read_text()
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import pick, with_readers  # noqa: E402

def function(text, signature):
    start = text.index(signature)
    opening = text.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]

prepare = pick("Prepare")
assert "InstallPump(" not in prepare and "g_live = true" not in prepare
# B8 (audit M20): no [Rematch] Enable / [General] Enabled / [Menu] Overlay switch: the Mods page entry is the only on/off
assert 'L"Enable"' not in prepare and 'L"Enable"' not in function(main, "bool StartRematchPump()")
assert prepare.index('g_cfg.hiddenDuels') < prepare.index('return false;')  # the flags are read before any refusal (the menu shows them live)
assert 'GetPrivateProfileIntW(L"General", L"Enabled", 1' not in main
assert 'L"Overlay"' not in (ROOT / "../bossrush/one/ui.cpp").read_text()
assert 'g_prepared = true;' in prepare
assert main.count('InstallPump(') == 1
# #163430: the FIGHT/BOSSLOG Feature calls moved into InitFeatures(), which Init calls after the pump starts.
init = function(main, "DWORD WINAPI Init(void*)")
assert init.index('const bool live = StartRematchPump();') < init.index('InitFeatures(boss, rm, inv);')
assert 'Feature("BossLog", "FIGHT")' in function(main, "static __forceinline void InitFeatures(")
# Settings remain available with Rematch off; this must not gate or activate the pump.
assert '\n    ui::Start();' in main
assert main.index('const bool live = StartRematchPump();') < main.index('ui::Start();')
code = r"""
#include "addon.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <initializer_list>
namespace addon {
Image g_img{0,0,0,0,true};
uintptr_t Site(const char*) { return 0; }
int ticks=0, installs=0, prepares=0, fights=0;
bool succeed=false, fightSuccess=true, prepareSuccess=true;
bool g_prepared=false;
std::atomic<bool> g_live{false};
void Tick() { ++ticks; }
void Log(const char*, ...) {}
int IniInt(const wchar_t* sec,const wchar_t* key,int def) {
    if (!wcscmp(sec,L"Rematch") && !wcscmp(key,L"Enable")) return 0;  // B8: never read any more (a read would turn Rematch off here)
    return def;
}
bool InstallGroup(const char*,const char** why) { ++fights; *why="fight failure"; return fightSuccess; }
namespace keepgear { void Tick() {} }  // shared pump dependency; no game state in this fixture
namespace rematch {
bool Prepare() { ++prepares; const char* why=nullptr; g_prepared=prepareSuccess && InstallGroup("FIGHT",&why); return g_prepared; }
@EXPORTS@
}
}
namespace addon {
bool InstallPump(void (*callback)(), const char** why) {
    ++installs; callback();
    *why="pump failure"; return succeed;
}
@STARTUP@
}
int main() {
    using namespace addon;
    int checks=0;
    auto check=[&](bool ok) { ++checks; if (!ok) std::printf("FAIL %d\n",checks); return ok; };
    auto reset=[]() {
        ticks=installs=prepares=fights=0;
        g_prepared=false; g_live=false;
    };
    for(bool fi : {false,true}) for(bool pu : {false,true}) {
        reset(); fightSuccess=fi; succeed=pu;  // B8: [Rematch] Enable is gone: Rematch always prepares (the stub IniInt answers 0 if it were still read)
        const bool live=fi && pu;
        if(!check(StartRematchPump()==live && prepares==1 && fights==1 && installs==(fi ? 1:0))) return 1;
        if(!check(rematch::Live()==live && ticks==0)) return 1;  // nothing ran from the installer's own call
        SharedPump(); SharedPump();
        if(!check(ticks==(live?2:0))) return 1;
        rematch::SetPumpLive(false); SharedPump();
        if(!check(ticks==(live?2:0))) return 1;
    }
    reset(); prepareSuccess=false; fightSuccess=true; succeed=true;
    if(!check(!StartRematchPump() && prepares==1 && !installs && !rematch::Live())) return 1;
    SharedPump(); if(!check(ticks==0)) return 1;
    std::printf("%d lifecycle checks ALL PASSED\n",checks);
}
"""
code = code.replace("@EXPORTS@", pick("Live SetPumpLive Pump"))
code = code.replace("@STARTUP@", "\n".join(function(main, s) for s in ("void SharedPump()", "bool StartRematchPump()")))
setup = Path(os.environ.get("N3_MSVC_SETUP", r"tools/msvc/setup_x64.bat"))
with tempfile.TemporaryDirectory(prefix="nioh3-pump-") as tmp:
    directory=Path(tmp)
    source=directory / "lifecycle.cpp"
    (directory / "addon.h").write_text((ROOT / "../bossrush/one/common/addon.h").read_text())
    exe=directory / "lifecycle.exe"
    source.write_text(with_readers(code))
    command = f'call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /W4 /WX /Fo"{directory / "lifecycle.obj"}" /Fe"{exe}" "{source}"'
    result=subprocess.run('cmd /d /s /c "' + command + '"',capture_output=True,text=True)
    assert result.returncode==0, result.stdout + result.stderr
    result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=10)
    print(result.stdout.strip())
    assert result.returncode==0, result.stderr
print("startup wiring checks ALL PASSED")

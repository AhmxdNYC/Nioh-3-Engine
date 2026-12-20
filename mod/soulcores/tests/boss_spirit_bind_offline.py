"""GH #127 (1.8.23, Kunimatsu): 'he summoned his guardian spirit, I turned into it'. Production spawn-note chain, no game:
65A8A8 spawn -> FormKeySealDesc / FormKeySealNote -> PressSpawnForeign -> SealEndOnHitNoteSpawn (press hit source) -> PressPrimarySeal
and the FormKey seal note (g_fkSealChr) that FormHide=4 binds. A boss's guardian spirit (id not an equipped core) that spawns near the
player right after a soul-core use must never become the form; the player's own seal yokai must. Run: python tests/boss_spirit_bind_offline.py"""
from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess, sys, tempfile, shutil
root = Path(__file__).resolve().parent.parent
s = forms_src('utf-8')
def between(a, b): i = s.index(a); return s[i:s.index(b, i)]
pre = r'''
#include <atomic>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "@CORE_API@"
#include "@SC_ACTOR@"
const Nioh3CoreApi* ScCore() { return nullptr; }  // no Core offline: the sc.actor ctx slots are not written
std::map<uint64_t, uint32_t> mem;
template <class T> bool Rd(uint64_t a, T& x) { auto i = mem.find(a); if (i == mem.end() || sizeof(T) != 4) return false; memcpy(&x, &i->second, 4); return true; }
double clockNow = 0; double Now() { return clockNow; }
int logs = 0; void Log(const char* f, ...) { ++logs; }
uint64_t FkPlayer() { return 0x1000; }
uint64_t ActorTableGlobal() { return 1; }
std::set<uint64_t> alive; int FormHideSealPresent(uint64_t, uint64_t a) { return 1; }
struct { double t = -100; } g_pressSnap; double PressSnapT() { return g_pressSnap.t; }
bool AliveAtPress(uint64_t a) { return alive.count(a) != 0; }
void PressGhostForget(uint64_t) {}
int learned = 0; void PickLearn(uint32_t) { ++learned; }
std::atomic<double> g_pickT{-100}; std::atomic<uint32_t> g_pickCore{0}; std::atomic<bool> g_equippedReady{true};
std::atomic<uint32_t> g_equippedCore[2];
std::atomic<int> g_fkOn{1}, g_fkSwap{0};
std::atomic<uint64_t> g_fkSealChr{0}, g_fkLeftChr{0};
std::atomic<uint32_t> g_fkSealDesc{0}, g_fkSealMotion{0};
unsigned long GetTickCount() { return 0; } unsigned long long GetTickCount64() { return 0; }
bool PickFormActive() { return false; } void FastActorNote(uint64_t) {}  // main since 11-19: Fast summon note, not under test
double g_fkLeftT = -1, g_fkSealT = -1; float g_fkSealDist = -1.f;
'''
pre = pre.replace('@CORE_API@', (root.parent / 'n3engine/src/core_api.h').as_posix()).replace('@SC_ACTOR@', (root.parent / 'shared/sc_actor_ctx.h').as_posix())
code = (pre + between('std::atomic<int> g_formHelperMs{1500};', '// PickLearn helpers (split #163701)')  # rewrite: PickLearn's helpers sit between
        + between('std::atomic<int> g_sehMode{0};', '// human #61056')
        # rewrite: FormKeyInstall's helpers (M12l) sit before it
        + between('void FormKeySealDesc(uint32_t id) {', '// M12l (#160923): FormKeyInstall blocks') + r'''
int n = 0; void check(bool v, const char* w) { ++n; if (!v) { printf("FAIL %d %s\n", n, w); exit(1); } }
const uint32_t core = 0x5569F, other = 0x37D60, spirit = 0x4B1D0;  // spirit: any id that is not an equipped Yang core
const uint64_t sealChr = 0xA000, spiritChr = 0xB000;
void reset() { g_pressHitSources.clear(); g_hitSourceSnapshot = -100; g_retiredFormSeals.clear(); g_fkSealChr = 0; g_fkSealT = -1; learned = 0; }
void use(double t, bool pick) { reset(); g_pressSnap.t = t; clockNow = t; if (pick) { g_pickT = t; g_pickCore = core; } }
void spawn(double t, uint64_t chr, uint32_t id, float dist) { clockNow = t; mem[chr] = id << 4; FormKeySealDesc(id); FormKeySealNote(chr, 0, dist); }
uint64_t primary() { double at = 0; return PressPrimarySeal(&at); }
int main() {
  g_equippedCore[0] = core; g_equippedCore[1] = other;
  // 1) d-pad pick, equipped map: the boss's spirit spawns first 4 m away, then the player's seal
  use(100, true);
  spawn(100.30, spiritChr, spirit, 4.f);
  check(g_fkSealChr == 0 && g_pressHitSources.empty() && learned == 0, "pick: spirit is not a seal, hit source or learned core");
  spawn(100.90, sealChr, core, 2.f);
  check(g_fkSealChr == sealChr && primary() == sealChr && learned == 1, "pick: the player's seal is the form");
  spawn(103.00, spiritChr, spirit, 4.f);
  check(g_fkSealChr == sealChr && primary() == sealChr, "pick: a later spirit never replaces the seal");
  // 2) the report: no d-pad pick seen (keyboard / pad the import does not see), pick 30 s old - the old rule took the spirit
  g_pickT = 50; g_pickCore = core;
  use(200, false);
  spawn(200.30, spiritChr, spirit, 4.f);
  check(g_fkSealChr == 0 && g_pressHitSources.empty() && primary() == 0 && learned == 0, "no pick: spirit is foreign");
  spawn(200.90, sealChr, core, 2.f);
  check(g_fkSealChr == sealChr && primary() == sealChr, "no pick: equipped core's yokai is the form");
  use(210, false);  // the other equipped core
  spawn(210.40, spiritChr, spirit, 4.f); spawn(210.80, sealChr, other, 2.f);
  check(g_fkSealChr == sealChr && primary() == sealChr, "no pick: Y2 core's yokai is the form, spirit is not");
  // 3) a press whose spirit is the only fresh actor (refused / late yokai): nothing binds
  use(300, true); spawn(300.30, spiritChr, spirit, 4.f);
  check(g_fkSealChr == 0 && primary() == 0, "pick: spirit alone never binds");
  // 4) known equipped core, no matching fresh actor: no blind first-spawn fallback (helper of a seal alive at the press)
  use(400, true); alive.insert(sealChr);
  spawn(400.30, sealChr, core, 2.f); spawn(400.60, spiritChr, 0xEE49E, 3.f);
  check(primary() == 0, "equipped core known: no fallback to a non-matching actor");
  alive.clear();
  // 5) no equipment map (old rule kept): no wanted core -> first fresh actor; a learned core still wins when it comes
  g_equippedReady = false;
  use(500, true); g_pickCore = 0;
  spawn(500.30, spiritChr, spirit, 4.f);
  check(g_fkSealChr == spiritChr && primary() == spiritChr, "no map, no wanted core: old first-spawn rule");
  use(600, true);
  spawn(600.30, spiritChr, spirit, 4.f); spawn(600.90, sealChr, core, 2.f);
  check(primary() == sealChr && g_fkSealChr == sealChr, "no map, learned core: the matching actor is promoted");
  printf("boss spirit bind (GH #127): %d checks PASS, %d log lines\n", n, logs);
  return 0;
}
''')
td = Path(tempfile.mkdtemp())
try:
    (td / 't.cpp').write_text(code, encoding='utf-8')
    subprocess.run([sys.executable, '-m', 'ziglang', 'c++', '-O0', '-UNDEBUG', '-std=c++17', '-target', 'x86_64-windows-gnu', str(td / 't.cpp'), '-o', str(td / 't.exe')], check=True)
    subprocess.run([str(td / 't.exe')], check=True)
finally:
    shutil.rmtree(td, ignore_errors=True)

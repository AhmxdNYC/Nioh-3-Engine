"""#95567 (player report #59): a wave enemy spawned right after a soul-core press is never the press's seal. Production code, no game."""
from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess, sys, tempfile, shutil
root = Path(__file__).resolve().parent.parent
s = forms_src('utf-8')
def between(a, b): i = s.index(a); return s[i:s.index(b, i)]
note = between('void FormKeySealNote(uint64_t chr, uint32_t motion, float dist) {', 'double primaryAt = 0;')
assert note.index('PressSpawnForeign') < note.index('SealEndOnHitNoteSpawn'), 'foreign check must run before the hit-source note'
desc = between('void FormKeySealDesc(uint32_t id) {', '\n')
assert desc.index('PressSpawnForeign') < desc.index('g_fkSealDesc.store') < desc.index('PickLearn'), 'foreign id must not be learned'
assert 'L"FormHelperMs", 1500' in s
pre = r'''
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
double clockNow = 0; double Now() { return clockNow; }
int logs = 0; void Log(const char*, ...) { ++logs; }
std::atomic<double> g_pickT{-100}; std::atomic<uint32_t> g_pickCore{0}; std::atomic<bool> g_equippedReady{true}; std::atomic<uint32_t> g_equippedCore[2];
double snapT = -100;
'''
code = pre + between('std::atomic<int> g_formHelperMs{1500};', 'double PressSnapT();') + 'double PressSnapT() { return snapT; }' + chr(10) + between('double g_pressCoreFor = -100', '// PickLearn helpers (split #163701)') + r'''
int n = 0; void check(bool v, const char* w) { ++n; if (!v) { printf("FAIL %d %s\n", n, w); exit(1); } }
void press(double t, uint32_t core) { g_pickT = t; g_pickCore = core; clockNow = t; }
int main() {
  const uint32_t ibaraki = 0x5129B, helper = 0xEE49E, crab = 0x3A1C0;
  // report #59: the crab of a wave comes out 0.4 s after the press, before the yokai
  press(100, ibaraki); clockNow = 100.4; check(PressSpawnForeign(crab, 1), "crab before the yokai is foreign");
  clockNow = 100.9; check(!PressSpawnForeign(ibaraki, 2), "the pressed core's yokai is the seal");
  clockNow = 101.3; check(!PressSpawnForeign(helper, 3), "helper 0.4 s after the yokai belongs to the press");
  clockNow = 102.6; check(PressSpawnForeign(crab, 4), "a wave enemy after the helper window is foreign");
  // a new press resets the helper window
  press(200, ibaraki); clockNow = 200.2; check(PressSpawnForeign(helper, 5), "helper with no yokai yet this press is foreign");
  // equipment map not published: old rule (nothing filtered)
  g_equippedReady = false; press(300, ibaraki); clockNow = 300.3; check(!PressSpawnForeign(crab, 6), "no equipment map = old rule");
  g_equippedReady = true;
  press(400, 0); clockNow = 400.3; check(!PressSpawnForeign(crab, 7), "unknown core = old rule");
  press(500, ibaraki); clockNow = 511; check(!PressSpawnForeign(crab, 8), "no press in flight = old rule");
  g_formHelperMs = 0; press(600, ibaraki); clockNow = 600.3; check(!PressSpawnForeign(crab, 9), "FormHelperMs=0 turns the rule off");
  g_formHelperMs = 1500;
  press(700, 0xA2ACB); clockNow = 700.5; check(!PressSpawnForeign(0xA2ACB, 10), "DOWN core A2ACB still forms");
  check(!PressSpawnForeign(0xA2ACB, 10), "A2ACB reuses one chr: a repeat spawn is still the core");
  // #136367 live 19:38:11 -> 19:38:18: 5216E (Y1) picked, then a Y2 80D5F use the pick never saw; its own yokai must still bind
  const uint32_t y1 = 0x5216E, y2 = 0x80D5F; g_equippedCore[0] = y1; g_equippedCore[1] = y2;
  press(800, y1); snapT = 800; clockNow = 801.6; check(!PressSpawnForeign(y1, 11), "Y1 press binds Y1");
  snapT = 806.67; clockNow = 807.11; check(!PressSpawnForeign(y2, 12), "stale pick: the Y2 use's own yokai is not foreign");
  check(!PressSpawnForeign(crab, 13), "stale pick: a spawn inside the Y2 yokai helper window belongs to the use");
  press(900, y1); snapT = 900; clockNow = 900.3; check(PressSpawnForeign(crab, 14), "fresh pick: a wave crab is still foreign");
  clockNow = 900.4; check(!PressSpawnForeign(y2, 15), "the other equipped core's chr is never foreign");
  g_equippedCore[0] = 0; g_equippedCore[1] = 0;
  // GH #127 (report #125, Kunimatsu): a use with no d-pad pick: the boss's guardian spirit is foreign, an equipped core's yokai and its helper are not
  const uint32_t spirit = 0x4B1D0;
  g_equippedCore[0] = 0x5569F; g_equippedCore[1] = 0x37D60;
  g_pickT = 1090; g_pickCore = 0x5569F; snapT = 1100; clockNow = 1100.3;
  check(PressSpawnForeign(spirit, 21), "no pick: boss spirit before the yokai is foreign");
  clockNow = 1100.8; check(!PressSpawnForeign(0x5569F, 22), "no pick: equipped Y1 core is the seal");
  clockNow = 1101.2; check(!PressSpawnForeign(helper, 23), "no pick: helper after the equipped core's yokai belongs to the use");
  clockNow = 1103.0; check(PressSpawnForeign(spirit, 24), "no pick: spawn after the helper window is foreign");
  snapT = 1200; clockNow = 1200.5; check(!PressSpawnForeign(0x37D60, 25), "no pick: equipped Y2 core is the seal too");
  clockNow = 1211; check(!PressSpawnForeign(spirit, 26), "no use in flight (snapshot > 10 s) = old rule");
  g_equippedCore[0] = 0; g_equippedCore[1] = 0; snapT = 1300; clockNow = 1300.3;
  check(!PressSpawnForeign(spirit, 27), "no equipped core id = old rule");
  g_equippedCore[0] = 0x5569F; g_equippedReady = false; check(!PressSpawnForeign(spirit, 28), "no equipment map, no pick = old rule");
  g_equippedReady = true; g_equippedCore[0] = 0;
  printf("foreign spawn ok: %d checks, %d log lines\n", n, logs);
  return 0;
}
'''
td = Path(tempfile.mkdtemp())
try:
    (td / 't.cpp').write_text(code, encoding='utf-8')
    subprocess.run([sys.executable, '-m', 'ziglang', 'c++', '-std=c++17', '-target', 'x86_64-windows-gnu', str(td / 't.cpp'), '-o', str(td / 't.exe')], check=True)
    subprocess.run([str(td / 't.exe')], check=True)
finally:
    shutil.rmtree(td, ignore_errors=True)

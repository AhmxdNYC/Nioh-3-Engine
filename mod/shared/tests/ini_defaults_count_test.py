"""ini_defaults_gen.h: INI_DEFAULTS_N must equal the number of kIniDefaults rows (a short N silently never applies the tail rows;
a long one reads past the table). Checks every generated table. Run: py -I mod/shared/tests/ini_defaults_count_test.py"""
import re
from pathlib import Path

MOD = Path(__file__).resolve().parents[2]
TABLES = ['common/ini_defaults_gen.h', 'boss_rematch/common/ini_defaults_gen.h']
fail = 0
for rel in TABLES:
    p = MOD / rel
    if not p.exists():
        continue
    s = p.read_text(encoding='utf-8')
    body = re.search(r'static const IniDefKey kIniDefaults\[\] = \{\n(.*?)\n\};', s.replace('\r\n', '\n'), re.S)
    n = re.search(r'#define INI_DEFAULTS_N (\d+)', s)
    rows = len(re.findall(r'^\s*\{L"[^"]*", L"[^"]*",', body.group(1), re.M)) if body else -1
    hists = set(re.findall(r'static const IniDefHist (kIniDefH\d+)\[\]', s))
    used = set(re.findall(r'(kIniDefH\d+), \d+\}', body.group(1))) if body else set()
    ok = body and n and int(n.group(1)) == rows and hists == used
    print('%s %s: %d rows, INI_DEFAULTS_N %s, history arrays %d (unused %d, missing %d)' % (
        'OK  ' if ok else 'FAIL', rel, rows, n and n.group(1), len(hists), len(hists - used), len(used - hists)))
    fail += not ok
print('ini_defaults_count_test: %s' % ('FAIL' if fail else 'OK'))
raise SystemExit(1 if fail else 0)

"""Actual transition policy/readers and presentation-ticket tests, offline only."""
from pathlib import Path
import subprocess,tempfile,re,os
ROOT=Path(__file__).resolve().parents[3]
SETUP=Path(os.environ.get('N3_MSVC_SETUP',r'tools/msvc/setup_x64.bat'))
with tempfile.TemporaryDirectory(prefix='nioh3-cover-') as temp:
    out=Path(temp)
    for src in (ROOT/'mod/Nioh3BossRematch/tests/transition_cover_dojo_test.cpp',ROOT/'mod/Nioh3BossRematch/tests/transition_cover_branch_test.cpp',ROOT/'mod/Nioh3BossRematch/tests/transition_cover_test.cpp',ROOT/'mod/Nioh3BossRematch/tests/transition_native_read_test.cpp',ROOT/'mod/Nioh3EngineFix/tests/cover_present_test.cpp',ROOT/'mod/Nioh3EngineFix/tests/autocont_thunk_test.cpp'):
        exe=out/(src.stem+'.exe')
        cmd=f'call "{SETUP}" >nul && cl /nologo /W4 /WX /EHsc /std:c++17 "{src}" /Fo"{out / (src.stem+".obj")}" /Fe"{exe}"'
        r=subprocess.run('cmd /d /s /c "'+cmd+'"',capture_output=True,text=True,timeout=60)
        assert r.returncode==0,r.stdout+r.stderr
        r=subprocess.run([str(exe)],capture_output=True,text=True,timeout=10)
        print(r.stdout.strip());assert r.returncode==0,r.stdout+r.stderr
# The passive-reader anchor check against the private v2.02 dump (re/Nioh3.dump.exe) was dropped: not an offline test (fix/dead-tests).
print('run_transition_cover_tests: ALL PASSED')

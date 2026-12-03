"""Cross-language recovery checks: builds and runs tests/dxgidiag_harness.cpp, which writes the fixture this test reads."""
import importlib.util
import os
import shutil
import subprocess
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('dxgidiag_report', Path(__file__).parents[1] / 'tools/dxgidiag_report.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

class Recovery(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # #165770: no runner built the C++ harness, so the fixture was missing on every fresh machine / worktree.
        root = Path(__file__).resolve().parents[1]
        out = root / 'build/dxgidiag-test'
        out.mkdir(parents=True, exist_ok=True)
        exe, fixture = out / 'dxgidiag_harness.exe', out / 'dxgidiag-fixture.bin'
        setup = os.environ.get('MSVC_SETUP') or next(
            (str(c) for c in (Path('C:/Users/User/pmsvc/msvc/setup_x64.bat'), root.parents[1] / 'tools/msvc/setup_x64.bat')
             if c.exists()), None)
        if not setup and not shutil.which('cl'):
            raise SystemExit('no MSVC: set MSVC_SETUP or run from an MSVC shell')
        # asserts are the harness checks: no /DNDEBUG
        cmd = ((f'call "{setup}" >nul && ' if setup else '') +
               f'cl /nologo /EHsc /std:c++17 /W3 /Fo"{out / "dxgidiag_harness.obj"}" /Fe"{exe}" "{root / "tests/dxgidiag_harness.cpp"}"')
        r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
        if r.returncode:
            raise AssertionError('dxgidiag_harness build failed: ' + r.stdout + r.stderr)
        fixture.unlink(missing_ok=True)
        subprocess.run([str(exe), str(fixture)], check=True, timeout=60)
        cls.data = fixture.read_bytes()

    def test_report_and_failure_survive_wrap(self):
        report, events = m.recover(self.data)
        self.assertEqual(len(report.splitlines()), 15)
        self.assertEqual(len(events), 256)
        self.assertIn('hr=887A0001', report)
        self.assertEqual(events, sorted(events, key=lambda e: e['seq']))

    def test_torn_record_ignored(self):
        data = bytearray(self.data)
        offset = m.HEADER.size + 4096 + 68 * m.RECORD.size
        data[offset + 20] ^= 0x80
        _, events = m.recover(bytes(data))
        self.assertEqual(len(events), 255)

    def test_truncated_or_unknown_rejected(self):
        for data in [self.data[:-1], b'BADMAGIC' + self.data[8:]]:
            with self.assertRaises(ValueError):
                m.recover(data)

if __name__ == '__main__':
    unittest.main()

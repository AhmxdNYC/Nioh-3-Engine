"""Exact v2.02 MW bytes, stack/register ABI and atomic-install contract."""
import json
import os
import pathlib
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def dump_path():
    """re/Nioh3.dump.exe is git-ignored: NIOH3_DUMP, else this tree's re/, else the main checkout's re/ (a worktree has
    none; #165770)."""
    if os.environ.get('NIOH3_DUMP'):
        return pathlib.Path(os.environ['NIOH3_DUMP'])
    here = ROOT.parents[1] / 're/Nioh3.dump.exe'
    if here.exists():
        return here
    common = subprocess.run(['git', 'rev-parse', '--path-format=absolute', '--git-common-dir'], cwd=ROOT,
                            capture_output=True, text=True).stdout.strip()
    return pathlib.Path(common).parent / 're/Nioh3.dump.exe' if common else here

class Binding(unittest.TestCase):
    def test_native_sites_and_abi(self):
        dump = dump_path().read_bytes()
        doc = json.loads((ROOT / 'patches.json').read_text())
        sites = [s for s in doc['sites'] if s['group'] == 'MW']
        self.assertEqual({s['id'] for s in sites}, {'MWR', 'MWW'})
        for s in sites:
            a = int(s['rva'], 16)
            self.assertEqual(dump[a:a+s['len']], bytes.fromhex(s['orig']))
            self.assertEqual(s['call_at'] + 5, s['len']) # return at original next instruction
        for d in doc['deps']:
            if d['group'] == 'MW':
                a = int(d['rva'], 16); b = bytes.fromhex(d['bytes'])
                self.assertEqual(dump[a:a+len(b)], b)
        self.assertEqual(dump[0x3fd15:0x3fd1a], bytes.fromhex('56 48 83 EC 20'))
        self.assertEqual(dump[0x9811f8:0x9811fe], bytes.fromhex('40 53 48 83 EC 20'))
        # Entry RSP%16=8; push nonvolatile =>0; sub20h retains0 and supplies home space.
        self.assertEqual((8-8-32) % 16, 0)
        asm = (ROOT / 'src/caves.asm').read_text()
        self.assertIn('caveMW PROC\n    mov rcx, rsi\n    jmp MWWait', asm)
        self.assertIn('caveMWWake PROC\n    mov rcx, rax\n    jmp MWComplete', asm)
        source = (ROOT / 'src/dllmain.cpp').read_text()
        self.assertIn('expGroup("MW", wait && wake', source)
        self.assertIn('if (!installed && !g_mwInstallUncertain) g_mw.enabled = false;', source)
        self.assertIn('c.mw = I(L"Patches", L"MW", 1)', source)
        self.assertIn('if (I(L"Patches", L"MWDefaultV", 0) < 1)', source)

    def test_aw_sites_and_abi(self):
        """#751 AW: two KIDS task readers + worker completion writer, AWK kick rewrites (notes/aw-3eb38-re-750.md)."""
        dump = dump_path().read_bytes()
        doc = json.loads((ROOT / 'patches.json').read_text())
        sites = {s['id']: s for s in doc['sites'] if s['group'] in ('AW', 'AWK')}
        self.assertEqual(set(sites), {'AJR', 'ARR', 'AWW', 'AJK', 'ARK'})
        for s in sites.values():
            a = int(s['rva'], 16)
            self.assertEqual(dump[a:a+s['len']], bytes.fromhex(s['orig']), s['id'])
        for i in ('AJR', 'ARR'):
            self.assertEqual(sites[i]['call_at'] + 5, sites[i]['len'])  # returns to the native jmp back to the re-check
        w = sites['AWW']; a = int(w['rva'], 16)
        self.assertEqual(a + 5 + int.from_bytes(dump[a+1:a+5], 'little', signed=True), 0x42050)
        for i in ('AJK', 'ARK'):
            self.assertEqual(len(bytes.fromhex(sites[i]['new'])), sites[i]['len'])
        for d in doc['deps']:
            if d['group'] in ('AW', 'AWK'):
                a = int(d['rva'], 16); b = bytes.fromhex(d['bytes'])
                self.assertEqual(dump[a:a+len(b)], b, d['rva'])
        asm = (ROOT / 'src/caves.asm').read_text()
        self.assertIn('caveAJ PROC\n    mov rcx, [rdi+1D0h]\n    jmp AWWait', asm)
        self.assertIn('caveAR PROC\n    mov rcx, [rdi+1C8h]\n    jmp AWWait', asm)
        self.assertIn('call qword ptr [aw_setbits]\n    mov rcx, rbx', asm)
        source = (ROOT / 'src/dllmain.cpp').read_text()
        self.assertIn('expGroup("AW", wait && wake', source)
        self.assertIn('c.aw = std::clamp(I(L"Patches", L"AW", 1), 0, 2)', source)
        self.assertIn('if (I(L"Patches", L"AWDefaultV", 0) < 1)', source)
        self.assertIn('const bool kick = installed && expGroup("AWK"', source)

    def test_ax_pd_lw2_sites_and_abi(self):
        """#185491: AX readers (SRJ, MWC) on AW's writer, PD present-queue backoff, LW=2 signal-once (notes/waits-185491.md)."""
        dump = dump_path().read_bytes()
        doc = json.loads((ROOT / 'patches.json').read_text())
        sites = {s['id']: s for s in doc['sites'] if s['group'] in ('AX', 'PD')}
        self.assertEqual(set(sites), {'SRJ', 'MWC', 'PDS'})
        for s in sites.values():
            a = int(s['rva'], 16)
            self.assertEqual(dump[a:a+s['len']], bytes.fromhex(s['orig']), s['id'])
        for i in ('SRJ', 'MWC'):
            a = int(sites[i]['rva'], 16)
            self.assertEqual(sites[i]['call_at'] + 5, sites[i]['len'])  # returns to the native code after the Sleep call
            self.assertEqual(dump[a-2:a], bytes.fromhex('33 C9'))        # xor ecx,ecx: Sleep(0)
        self.assertEqual(dump[0x19285FE:0x1928606], bytes.fromhex('45 33 C0 E9 64 FF FF FF'))  # r8 re-zeroed, jmp 192856A
        self.assertEqual(dump[0x1927A1D:0x1927A1F], bytes.fromhex('EB C4'))                    # jmp 19279E3 re-check
        p = sites['PDS']; a = int(p['rva'], 16)
        self.assertEqual(p['len'], 5)
        self.assertEqual(dump[a-0x14:a-0x14+6], bytes.fromhex('8B 41 30 39 41 2C'))  # pd_resume = site - 14h
        for d in doc['deps']:
            if d['group'] in ('AX', 'PD'):
                a = int(d['rva'], 16); b = bytes.fromhex(d['bytes'])
                self.assertEqual(dump[a:a+len(b)], b, d['rva'])
        asm = (ROOT / 'src/caves.asm').read_text()
        self.assertIn('caveSRJ PROC\n    mov rcx, rdi\n    mov edx, r14d\n    jmp SRJWait', asm)
        self.assertIn('caveMWC PROC\n    mov rcx, [rsi+5C8h]\n    jmp AWWait', asm)
        self.assertIn('    test al, al\n    jz pds_ret\n    push rcx', asm)
        self.assertIn('    call PdsBackoff\n    add rsp, 20h\n    pop rcx\n    jmp qword ptr [pd_resume]\npds_ret:\n    ret', asm)
        self.assertIn('    xor     eax, eax\n    xchg    dword ptr [lw_armed], eax\n    test    eax, eax\n    jz      ls_out', asm)
        self.assertIn('    cmp     dword ptr [lw_mode], 2\n    jne     lw_noarm\n    mov     dword ptr [lw_armed], 1\nlw_noarm:\n'
                      '    call    qword ptr [lw_pWait]', asm)
        source = (ROOT / 'src/dllmain.cpp').read_text()
        self.assertIn('const bool installed = expGroup("AX", true, nullptr);', source)
        self.assertIn('if (!awOn) Log("AX: skipped', source)
        self.assertIn('expGroup("PD", yield != nullptr', source)
        self.assertIn('c.ax = std::clamp(I(L"Patches", L"AX", 1), 0, 1)', source)
        self.assertIn('c.pd = std::clamp(I(L"Patches", L"PD", 1), 0, 1)', source)
        self.assertIn('c.fc = std::clamp(I(L"Patches", L"FewCoresOnly", 1), 0, 2)', source)  # few-cores variant (#186376)
        self.assertIn('I(L"Patches", L"WaitsDefaultV", 0) < 1', source)
        self.assertIn('c.lw = std::clamp(I(L"Patches", L"LW", c.lw), 0, 2)', source)
        self.assertIn('lw_mode = (uint32_t)cfg.lw;', source)

if __name__ == '__main__': unittest.main()

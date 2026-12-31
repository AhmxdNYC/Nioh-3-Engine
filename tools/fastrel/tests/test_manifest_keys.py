r"""test_manifest_keys.py - the manifest.ini keys are the same everywhere (fastrel guard guard:manifest_keys).

mod/shared/n3manifest.h (the loader and the in-game menu) is the source. Mod Forge for Windows (launcher/forge-core/Library.cs) and for
Linux (launcher/shrine/linux/shrine_lib.py) list the same keys, to log a key they do not know; a key missing there is reported as
"not known to this Mod Forge version" for a mod we ship. Compared: the [Block] names each side accepts and the keys of each block,
without case. It also fails when one of our manifests names a pack (Pack=, SubPack=).
There is no exemption: a side that does not use a key still lists it.

Every list is read from the code that acts on it, and a list this file can no longer find is a failure, never a pass.
Run: py -I tools/fastrel/tests/test_manifest_keys.py   (compares the real files, then checks that added and removed keys are caught)
"""
import ast
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HEADER, WINDOWS, LINUX = "mod/shared/n3manifest.h", "launcher/forge-core/Library.cs", "launcher/shrine/linux/shrine_lib.py"


def unique(names, where):
    low = [n.lower() for n in names]
    twice = sorted({n for n in low if low.count(n) > 1})
    if twice:
        raise ValueError(f"{where}: listed twice: {', '.join(twice)}")
    if not low:
        raise ValueError(f"{where}: no keys found (was the code rewritten? then update test_manifest_keys.py)")
    return set(low)


def same_blocks(blocks, keys, where):
    if set(blocks) != set(keys):
        raise ValueError(f"{where}: accepts the blocks {sorted(blocks)} but has key lists for {sorted(keys)}")
    return keys


def header_keys(text):
    """{block: keys}. Each block's if-chain (k == "...") ends in its own ignore(line, "unknown [Block] key ...")."""
    text = re.sub(r"//[^\n]*", "", text)
    keys, at = {}, 0
    for m in re.finditer(r'ignore\(line, "unknown \[(\w+)\] key "', text):
        keys[m[1].lower()] = unique(re.findall(r'\bk == "(\w+)"', text[at:m.start()]), f"{HEADER} [{m[1]}]")
        at = m.end()
    if re.search(r'\bk == "', text[at:]):
        raise ValueError(f"{HEADER}: keys after the last \"unknown [Block] key\" line")
    return same_blocks(re.findall(r'\bs == "\[(\w+)\]"', text), keys, HEADER)


def windows_keys(text):
    text = re.sub(r"//[^\n]*", "", text)
    lists = {m[1]: unique(re.findall(r'"(\w+)"', m[2]), f"{WINDOWS} {m[1]}")
             for m in re.finditer(r"HashSet<string> (Known\w+Keys) = new HashSet<string>\([^)]*\) \{([^}]*)\}", text)}
    kinds = {}  # secKind number -> block, from the code that sets it
    for m in re.finditer(r'sec\.Equals\("(\w+)", StringComparison\.OrdinalIgnoreCase\)\) \{\s*secKind = (\d+);', text):
        if m[2] in kinds:
            raise ValueError(f"{WINDOWS}: [{kinds[m[2]]}] and [{m[1].lower()}] have the same secKind")
        kinds[m[2]] = m[1].lower()
    used = re.search(r"var known = ([^;]*);", text)
    keys = {}
    for kind, name in re.findall(r"secKind == (\d+) \? (\w+)", used[1] if used else ""):
        if kind not in kinds or name not in lists:
            raise ValueError(f"{WINDOWS}: 'var known' names secKind {kind} / {name}, which is not there")
        keys[kinds[kind]] = lists.pop(name)
    if lists:
        raise ValueError(f"{WINDOWS}: not used by 'var known': {', '.join(sorted(lists))}")
    return same_blocks(kinds.values(), keys, WINDOWS)


def linux_keys(text):
    found = re.findall(r"^MANIFEST_KNOWN_KEYS = (\{\n.*?^\})", text, re.M | re.S)
    if len(found) != 1:
        raise ValueError(f"{LINUX}: no MANIFEST_KNOWN_KEYS = {{...}} (was the code rewritten? then update test_manifest_keys.py)")
    table = ast.parse(found[0], mode="eval").body
    return {str(ast.literal_eval(k)): unique([ast.literal_eval(e) for e in v.elts], f"{LINUX} [{ast.literal_eval(k)}]")
            for k, v in zip(table.keys, table.values)}


def problems(header, windows, linux):
    """What differs, one line each; [] = the same everywhere."""
    out = []
    try:
        want = header_keys(header)
    except ValueError as e:
        return [str(e)]
    for where, read, text in ((WINDOWS, windows_keys, windows), (LINUX, linux_keys, linux)):
        try:
            have = read(text)
        except ValueError as e:
            out.append(str(e))
            continue
        for b in sorted(set(want) | set(have)):
            if b not in have:
                out.append(f"{where} does not know the block [{b}] of {HEADER}")
            elif b not in want:
                out.append(f"{where} knows a block [{b}] that {HEADER} does not")
            else:
                out += [f"{where} does not list the [{b}] key {k} of {HEADER}" for k in sorted(want[b] - have[b])]
                out += [f"{where} lists the [{b}] key {k}, which {HEADER} does not know" for k in sorted(have[b] - want[b])]
    return out


def real():
    return [(ROOT / f).read_text(encoding="utf-8") for f in (HEADER, WINDOWS, LINUX)]


BLOCKS = {"mod": "Mod", "feature": "Feature", "row": "Row", "hotkey": "Hotkey"}


def repeated(text):
    """Keys a manifest gives twice in one block: only one of the two counts (a merge of two branches leaves this). Combo= may repeat."""
    out, seen, block = [], set(), ""
    for line in text.splitlines():
        t = line.strip()
        if t.startswith("["):
            block, seen = t, set()
        elif t and t[0] not in ";#" and "=" in t:
            k = t.split("=", 1)[0].strip().lower()
            if k in seen and k != "combo":
                out.append(f"{block} {k}")
            seen.add(k)
    return out


def names_a_pack(text):
    """Pack= / SubPack= in a manifest of ours: Mod Forge and the player make the packs, a mod gives only its Category=."""
    return [k.capitalize() for k in re.findall(r"^[ \t]*((?:sub)?pack)[ \t]*=", text, re.M | re.I)]


def ours():
    return [f for f in sorted((ROOT / "mod").rglob("manifest*.ini")) if "build" not in f.parts]


class ManifestKeys(unittest.TestCase):
    def setUp(self):
        self.h, self.w, self.l = real()

    def edit(self, text, old, new):
        self.assertIn(old, text)
        return text.replace(old, new, 1)

    def test_the_real_files_agree(self):
        self.assertEqual(problems(self.h, self.w, self.l), [])
        self.assertEqual(set(header_keys(self.h)), set(BLOCKS))

    def test_key_added_to_or_removed_from_the_header(self):
        for b, name in BLOCKS.items():
            with self.subTest(block=b, change="added"):
                end = f'else ignore(line, "unknown [{name}] key "'
                got = problems(self.edit(self.h, end, 'else if (k == "newkey") {} ' + end), self.w, self.l)
                self.assertEqual(got, [f"{f} does not list the [{b}] key newkey of {HEADER}" for f in (WINDOWS, LINUX)])
            for k in sorted(header_keys(self.h)[b]):
                with self.subTest(block=b, change="removed", key=k):
                    a, z = self.span(b)
                    h = self.h[:a] + self.edit(self.h[a:z], f'k == "{k}"', "false") + self.h[z:]
                    got = problems(h, self.w, self.l)
                    self.assertEqual(got, [f"{f} lists the [{b}] key {k}, which {HEADER} does not know" for f in (WINDOWS, LINUX)])

    def span(self, block):
        ends = [(m[1].lower(), m.start()) for m in re.finditer(r'ignore\(line, "unknown \[(\w+)\] key "', self.h)]
        i = [b for b, _ in ends].index(block)
        return (ends[i - 1][1] if i else 0), ends[i][1]

    def test_key_added_to_or_removed_from_windows(self):
        for b, name in BLOCKS.items():
            m = re.search(r"Known%sKeys = new HashSet<string>\([^)]*\) \{[^}]*\}" % name, self.w)
            with self.subTest(block=b, change="added"):
                w = self.w[:m.end() - 1] + ', "NewKey" }' + self.w[m.end():]
                self.assertEqual(problems(self.h, w, self.l), [f"{WINDOWS} lists the [{b}] key newkey, which {HEADER} does not know"])
            for k in re.findall(r'"(\w+)"', m[0]):
                with self.subTest(block=b, change="removed", key=k):
                    w = self.w[:m.start()] + re.sub(r'"%s",?' % k, "", m[0], count=1) + self.w[m.end():]
                    self.assertEqual(problems(self.h, w, self.l), [f"{WINDOWS} does not list the [{b}] key {k.lower()} of {HEADER}"])

    def test_key_added_to_or_removed_from_linux(self):
        for b in BLOCKS:
            m = re.search(r'^    "%s": \{[^}]*\}' % b, self.l, re.M)
            with self.subTest(block=b, change="added"):
                l = self.l[:m.end() - 1] + ', "newkey"}' + self.l[m.end():]
                self.assertEqual(problems(self.h, self.w, l), [f"{LINUX} lists the [{b}] key newkey, which {HEADER} does not know"])
            for k in re.findall(r'"(\w+)"', m[0].split("{", 1)[1]):
                with self.subTest(block=b, change="removed", key=k):
                    head, body = m[0].split("{", 1)
                    l = self.l[:m.start()] + head + "{" + re.sub(r'"%s"(, *)?' % k, "", body, count=1) + self.l[m.end():]
                    self.assertEqual(problems(self.h, self.w, l), [f"{LINUX} does not list the [{b}] key {k} of {HEADER}"])

    def test_a_new_block_must_be_known_everywhere(self):
        h = self.edit(self.h, 'else if (s == "[hotkey]") {', 'else if (s == "[panel]") {} else if (s == "[hotkey]") {')
        self.assertTrue(problems(h, self.w, self.l))  # accepted, but its keys are checked by nothing
        h = self.edit(h, 'else ignore(line, "unknown [Hotkey] key " + k);',
                      'else ignore(line, "unknown [Hotkey] key " + k); if (k == "size") {} else ignore(line, "unknown [Panel] key " + k);')
        self.assertEqual(problems(h, self.w, self.l), [f"{f} does not know the block [panel] of {HEADER}" for f in (WINDOWS, LINUX)])

    def test_a_key_given_twice(self):
        self.assertEqual(repeated("[Mod]\nName=A\nUses=Reports\nUses=Probe\n[Row]\nKey=a\n[Row]\nKey=b\nCombo=x\nCombo=y\n; Key=c\n"), ["[Mod] uses"])

    def test_a_mod_does_not_name_its_pack(self):
        self.assertEqual(names_a_pack("[Mod]\nPack=A\nCategory=B\n[Feature]\n subpack = C\nPackage=1\n; Pack=old\n"), ["Pack", "Subpack"])
        self.assertGreater(len(ours()), 20)

    def test_a_list_that_is_not_found_or_not_used_fails(self):
        self.assertTrue(problems(self.h.replace('k == "', 'key_is("'), self.w, self.l))
        self.assertTrue(problems(self.h, self.w.replace("KnownRowKeys", "RowNames"), self.l))
        self.assertTrue(problems(self.h, self.edit(self.w, "secKind == 4 ? KnownHotkeyKeys : null", "null"), self.l))
        self.assertTrue(problems(self.h, self.w, self.l.replace("MANIFEST_KNOWN_KEYS", "KEYS")))


if __name__ == "__main__":
    bad = problems(*real())
    bad += [f"{f.relative_to(ROOT).as_posix()}: given twice: {k}" for f in ours() for k in repeated(f.read_text(encoding="utf-8-sig"))]
    bad += [f"{f.relative_to(ROOT).as_posix()}: {k}= is not for our mods: use Category= (packs: launcher/forge-core/default_packs.ini)"
            for f in ours() for k in names_a_pack(f.read_text(encoding="utf-8-sig"))]
    for ln in bad:
        print("FAIL " + ln)
    if bad:
        sys.exit(1)
    print("manifest keys agree: " + ", ".join(f"[{b}] {len(k)}" for b, k in header_keys(real()[0]).items()))
    unittest.main()

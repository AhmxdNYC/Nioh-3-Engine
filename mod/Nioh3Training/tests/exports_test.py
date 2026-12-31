# Nioh3Training.asi's export list is exactly tests/exports_expected.txt (one name a line). Training links one C++ file (its menu tabs,
# training/menu/training_pages.cpp) next to the C unity build: this catches a C++ / libc++ symbol leaking into the exports, or a
# dllexport lost on the way. A new export is added to the expected list in the same commit. Needs pefile (pip install pefile).
import os, sys
import pefile

here = os.path.dirname(os.path.abspath(__file__))
dll = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "Nioh3Training.asi")
pe = pefile.PE(dll, fast_load=True)
pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
got = sorted(e.name.decode() for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name) if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") else []
with open(os.path.join(here, "exports_expected.txt")) as f:
    want = sorted(l.strip() for l in f if l.strip())
extra, missing = sorted(set(got) - set(want)), sorted(set(want) - set(got))
for n in extra: print("EXTRA export:", n)
for n in missing: print("MISSING export:", n)
if extra or missing: sys.exit(1)
print("exports_test: ok (%d exports)" % len(got))

r"""test_abi_lock.py - G2: the tool ABI field lock (tools/abi_lock.py). Rule checks on small headers, then the real lock.

    py -I tools\fastrel\tests\test_abi_lock.py
"""
import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("abi_lock", ROOT / "tools" / "abi_lock.py")
al = importlib.util.module_from_spec(spec)
spec.loader.exec_module(al)

V1 = """
#define N3_X_SVC "x"
#define N3_X_VERSION 1
typedef struct N3X {
    N3SvcHeader hdr;          // size, version
    uint32_t caps;
    int (*add)(const char* owner, int a, int b);  /* comment, with ; inside */
    int a, *b, c[4];
} N3X;
"""


def lockof(text):
    return {"h.h": al.parse(text)}


def errs(old, new):
    return al.compare(lockof(old), {"h.h": al.parse(new)})


def main() -> int:
    n = bad = 0

    def check(cond, what):
        nonlocal n, bad
        n += 1
        if not cond:
            bad += 1
            print("FAIL " + what)

    p = al.parse(V1)
    check(p["versions"] == {"N3_X_VERSION": 1}, f"versions {p['versions']}")
    check(p["structs"]["N3X"] == [["hdr", "N3SvcHeader"], ["caps", "uint32_t"], ["add", "int(*)(const char*,int,int)"],
                                  ["a", "int"], ["b", "int*"], ["c", "int[4]"]], f"fields {p['structs']['N3X']}")
    check(errs(V1, V1) == [], "unchanged must pass")
    check(errs(V1, V1.replace("int a, int b)", "int x, int y)")) == [], "renaming a parameter is not an ABI change")
    check(al.params_no_names("(void(*cb)(void*ctx,int refs),void*ctx,unsigned int,uint32_t)") == "(void(*)(void*,int),void*,unsigned int,uint32_t)",
          al.params_no_names("(void(*cb)(void*ctx,int refs),void*ctx,unsigned int,uint32_t)"))
    check(errs(V1, V1.replace("    int a, *b, c[4];", "    int a, *b, c[4];\n    int (*more)(void);")) and
          "without a *_VERSION bump" in errs(V1, V1.replace("    int a, *b, c[4];", "    int a, *b, c[4];\n    int (*more)(void);"))[0],
          "append without bump must fail")
    e = errs(V1, V1.replace("    int a, *b, c[4];", "    int a, *b, c[4];\n    int (*more)(void);").replace("VERSION 1", "VERSION 2"))
    check(len(e) == 1 and "version bumped" in e[0], f"append with bump asks for --update: {e}")
    check(any("field 1" in x for x in errs(V1, V1.replace("uint32_t caps;", "uint64_t caps;"))), "retype must fail")
    check(any("field 1" in x for x in errs(V1, V1.replace("uint32_t caps;", "uint32_t flags;"))), "rename must fail")
    check(any("removed" in x for x in errs(V1, V1.replace("    int a, *b, c[4];\n", ""))), "remove must fail")
    check(any("field 1" in x for x in errs(V1, V1.replace("    uint32_t caps;\n", "").replace("    int a,", "    uint32_t caps;\n    int a,"))),
          "move must fail")
    check(any("went down" in x for x in errs(V1.replace("VERSION 1", "VERSION 3"), V1)), "version down must fail")
    check(any("is gone" in x for x in errs(V1, "#define N3_X_VERSION 1\n")), "struct removal must fail")
    check(any("not locked" in x for x in al.compare({}, {"h.h": p})), "a new header must be locked")
    # the real headers against tools/abi_lock.json
    rc = al.main(["--check"])
    check(rc == 0, "tools/abi_lock.py --check")
    print(f"test_abi_lock: {n} checks, {bad} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

"""unit_source.py - one translation unit's source text with its part files inlined (rewrite M4, docs/dev/rewrite-m4.md F1).

Big .cpp files of the mod (menu.cpp, osd.cpp) include their sections from a folder named after the file
(`#include "menu/<part>.h"` / `#include "osd/<part>.h"`, inside the file's namespaces). Scripts that read such a file
as text (row tables, markers, wiring checks) call read(path) instead of opening it, so they see the same text whether a
section lives in the .cpp or in a part. Only parts from that folder are inlined; other includes stay include lines,
exactly as before the split.
"""
import os
import re
import sys

_REL = re.compile(r'^#include "(\.\./[^"]+)"', re.M)


def read(path):
    """Text of `path` (e.g. src/menu.cpp) with every `#include "<stem>/<part>.h"` replaced by that part's text."""
    path = os.fspath(path)
    base = os.path.dirname(os.path.abspath(path))
    stem = os.path.splitext(os.path.basename(path))[0]
    part = re.compile(r'^#include "(%s/[A-Za-z0-9_]+\.h)"\r?\n' % re.escape(stem), re.M)
    with open(path, encoding="utf-8-sig", errors="replace") as f:  # universal newlines, as read_text() before the split
        text = f.read()

    def expand(m):
        with open(os.path.join(base, m.group(1)), encoding="utf-8", errors="replace") as f:
            body = f.read()
        # a part's own includes are relative to its folder; inlined into the .cpp they are relative to src/
        return _REL.sub(lambda r: '#include "%s"' % os.path.normpath(os.path.join(stem, r.group(1))).replace(os.sep, "/"), body)

    return part.sub(expand, text)


if __name__ == "__main__":
    sys.stdout.write(read(sys.argv[1]))

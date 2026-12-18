"""The Training module's own source as one text: src/training.c with every
`#include "training_<part>.h"` replaced by that part's text.

training.c is one translation unit split into ordered parts src/training_<part>.h;
source-reading tests and tools call training_source() instead of reading training.c.
"""
import re
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"
# flat layout: "training_<part>.h"; feature-folder layout (#186060): "training/training_<part>.h" plus the base layer
# "common/mod_base.h" that used to be inline in training.c, so the joined text is the same in both layouts
_PART = re.compile(r'^#include "((?:\.\./\.\./)?(?:training/)?training_\w+\.h|(?:\.\./\.\./)?common/mod_base\.h)"[^\n]*\n', re.M)


def training_source(src=None):
    """src: the src directory, or a training.c path (its directory holds the parts)."""
    src = Path(src) if src else SRC
    if src.is_file():
        src = src.parent
    text = (src / "training.c").read_text(encoding="utf-8", errors="replace")
    text = _PART.sub(lambda m: (src / m.group(1)).read_text(encoding="utf-8", errors="replace"), text)
    seen = set()
    def _sub_common(m):
        p = (src / "../../common" / m.group(1)).resolve()
        if p in seen:
            return ""
        seen.add(p)
        return p.read_text(encoding="utf-8", errors="replace")
    return re.sub(r'^#include "\.\./common/(slot_read\.h)"[^\n]*\n', _sub_common, text, flags=re.M)

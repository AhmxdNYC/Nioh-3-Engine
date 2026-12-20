"""Soul Cores source text for offline tests: forms.cpp with its forms_*.inc parts pasted in place, so tests that cut
production code out at fixed markers keep working after the split into small files."""
from pathlib import Path
import re
SC = Path(__file__).resolve().parent.parent

def forms_src(enc='utf-8'):
    s = (SC / 'forms.cpp').read_text(encoding=enc)
    def inc(m):
        return (SC / m.group(1)).read_text(encoding=enc).lstrip('\ufeff')
    return re.sub(r'^#include "(forms_[a-z0-9_]+\.inc)"\s*$', inc, s, flags=re.M)

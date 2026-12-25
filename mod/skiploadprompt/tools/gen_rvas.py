r"""gen_rvas.py (Nioh3SkipLoadPrompt) - the pattern table behind Grva() (shared/gamerva.h): rvas.json -> rvas_gen.h.

    py tools/gen_rvas.py DUMP          # add patterns for every new fixed RVA the sources use (needs capstone + numpy)
    py -I tools/gen_rvas.py --check    # exit 1 if rvas_gen.h is stale, a fixed RVA of this mod is not in rvas.json or a row has no user
    py -I tools/gen_rvas.py            # drop rows no source uses, rvas.json -> rvas_gen.h

Same derivation and table (with the per-file kUses for gamerva::SitesOk) as mod/Nioh3EngineFix/tools/gen_rvas.py, which this
script runs with this mod's paths.
"""
import importlib.util
import pathlib
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
spec = importlib.util.spec_from_file_location("ef_gen_rvas", ROOT / "mod" / "Nioh3EngineFix" / "tools" / "gen_rvas.py")
g = importlib.util.module_from_spec(spec)
sys.path.insert(0, str(ROOT / "tools"))
spec.loader.exec_module(g)

g.MOD, g.MODNAME = MOD, "skiploadprompt"
g.JSON, g.HDR = MOD / "rvas.json", MOD / "rvas_gen.h"
g.SKIP = ()

if __name__ == "__main__":
    sys.exit(g.main())

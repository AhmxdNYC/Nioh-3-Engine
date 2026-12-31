r"""gen_rvas.py (Nioh3Audio) - the pattern table behind Grva() (shared/gamerva.h): rvas.json -> rvas_gen.h."""
import importlib.util
import pathlib
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
spec = importlib.util.spec_from_file_location("ef_gen_rvas", ROOT / "mod" / "Nioh3EngineFix" / "tools" / "gen_rvas.py")
g = importlib.util.module_from_spec(spec)
sys.path.insert(0, str(ROOT / "tools"))
spec.loader.exec_module(g)

g.MOD, g.MODNAME = MOD, "audio"
g.JSON, g.HDR = MOD / "rvas.json", MOD / "rvas_gen.h"
g.SKIP = ()

if __name__ == "__main__":
    sys.exit(g.main())

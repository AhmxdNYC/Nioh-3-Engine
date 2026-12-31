"""Engine Fix: its card for the particle amount.
python3 -I mod/Nioh3EngineFix/tests/manifest_test.py"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "shared" / "tests"))
from own_manifest import Manifest  # noqa: E402

m = Manifest(__file__)
m.is_mod("EngineFix")
f = m.one(m.features, "id", "ParticleAmount")
m.check(f.get("category") == "QoL & Visuals", "ParticleAmount: category")
m.check(f.get("key") == "XPRT", "ParticleAmount: key")
m.check(f.get("onvalue") == "2", "ParticleAmount: onvalue")
m.check(f.get("offvalue") == "0", "ParticleAmount: offvalue")
m.check(not m.on(f, "default"), "ParticleAmount: default off")
m.check(m.on(f, "live"), "ParticleAmount: live on")
m.done()

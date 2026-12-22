"""Hold the light from a thick native cloud to the photon reference across step lengths."""
import json
from math import isclose, pi
from pathlib import Path
import re
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_radiance import LIMIT, OLD, STEPS, TABLE, errors, factor, held_out, lobes, spread


class RadianceTests(unittest.TestCase):
    def setUp(self):
        self.rows = json.loads(TABLE.read_text(encoding="utf-8"))
        self.assertEqual(len(self.rows), 216)

    def worst(self, constants, corrected=True):
        return max(factor(errors(held_out(self.rows), step, constants, corrected)) for step in STEPS)

    def test_reference(self):
        self.assertLess(self.worst(lobes()), LIMIT)
        self.assertGreater(self.worst(OLD, False), 3)
        # Each of these must matter, or a broken shader input could go unnoticed.
        self.assertGreater(self.worst(lobes() | {"backward": 0}), LIMIT)
        self.assertGreater(self.worst(lobes() | {"strength": 1}), LIMIT)

    def test_step_length(self):
        self.assertLess(spread(self.rows, lobes()), 1.2)
        self.assertLess(spread(self.rows, lobes(), drawn=True), 1.25)
        self.assertGreater(spread(self.rows, lobes(), False), 1.5)

    def test_projected_sky_uses_the_same_lobes(self):
        # Rebuild every formula from the header, so a changed number, sign or operator fails.
        shading = Path(__file__).resolve().parents[1] / "Tools/Shading"
        text = (shading / "CloudLight.hlsl").read_text(encoding="utf-8")
        code = re.sub(r"//[^\n]*|\s", "", text)
        c = {name: f"{value:.2f}" for name, value in lobes().items()}
        share = f"{1-lobes()['weight']:.2f}"
        self.assertTrue(isclose(.0795775, 1/(4*pi), rel_tol=1e-5))

        def lobe(share, g):
            return f"{share}*(1.0-{g}*{g})/pow(1.0+{g}*{g}-2.0*{g}*facing,1.5)"
        self.assertEqual(code, "float2facing=float2(dot(d,lunar),dot(d,towards));"
                         f"float2lobe=0.0795775*({lobe(share, c['peak'])}"
                         f"+{lobe(c['weight'], c['broad'])});"
                         f"float2again={c['strength']}*exp(-{c['backward']}*facing)"
                         f"*(0.0795775*(1.0-{c['eccentricity']})+{c['eccentricity']}*lobe);"
                         "floatsingle=6.0*lerp(lobe.x,lobe.y,Sun.w);floatrepeated=6.0*lerp(again.x,again.y,Sun.w);")
        self.assertIn(f"repeated*exp(-{c['occlusion']}*tau)", (shading / "BrokenSky.hlsl").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

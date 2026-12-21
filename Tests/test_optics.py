"""Exercise the telephoto meter independently of Unreal and Pillow."""
from contextlib import redirect_stdout
from importlib.util import find_spec
import io
from math import exp, radians, tan
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
import check_optics as optics


class HorizonTests(unittest.TestCase):
    @unittest.skipUnless(find_spec("PIL"), "Install Pillow for the recorded chart")
    def test_reference_crops_show_reduced_band_errors(self):
        from horizon import meter
        data = meter()
        self.assertEqual(data["columns"], ["reference", "before", "after"])
        self.assertEqual([p["metres"] for p in data["panels"]], [14000, 20000, 30000])
        for panel in data["panels"]:
            rows = panel["rows"]
            self.assertEqual(len(rows), 64)
            self.assertGreater(max(abs(a - b) for a, b, _ in rows), 10)
            self.assertLess(max(abs(a - c) for a, _, c in rows), 2)
        self.assertEqual(data["panels"][-1]["rows"][26], [92.66, 67.11, 92.30])

    def test_horizontal_limit_and_elevation_sign(self):
        for name, extinction in (("Shelf", .25 * (4/1600)**2 * (3 - 2 * 4/1600)),
                                 ("Cap", .4 * (.2/45)**2 * (3 - 2 * .2/45))):
            for i, distance in enumerate(optics.FAR_RANGES):
                level = optics.distant_reference(name, i, 31.5)
                self.assertAlmostEqual(level, exp(-distance * extinction), places=11)
                self.assertGreater(optics.distant_reference(name, i, 31), level)
                self.assertLess(optics.distant_reference(name, i, 32), level)

    def test_leaving_the_cloud(self):
        # Centre panel, one degree and a half across the entire frame.
        # The ray leaves the deck after climbing 20 cm. Integrate the
        # cubic only over the part inside the cloud.
        slope = 31.5 * tan(radians(.75)) / 960
        u = .2 / 45
        integral = .4 * 45 * u**3 * (1 - .5 * u)
        expected = exp(-integral * (1 + slope**2)**.5 / slope)
        self.assertAlmostEqual(optics.distant_reference("Cap", 3, 0), expected, places=5)

    def test_one_bad_row_fails_even_if_its_neighbour_compensates(self):
        total = len(optics.FAR_RANGES) * 64
        bands = {"Long": [.8] * total, "Shelf": [.4] * total, "Cap": [.4] * total}

        def read(_, name):
            return bands[name]

        with patch.object(optics, "distant_contrast", read), \
                patch.object(optics, "distant_reference", return_value=.5), redirect_stdout(io.StringIO()):
            optics.check_distant(None, "Projection")
            bands["Cap"][-2:] = [.38, .42]
            optics.check_distant(None, "Volume")
            for mode in ("Projection", "MobilePreview"):
                with self.assertRaisesRegex(ValueError, "Cap"):
                    optics.check_distant(None, mode)
            bands["Shelf"][:2] = [.42, .38]
            with self.assertRaisesRegex(ValueError, "Shelf"):
                optics.check_distant(None, "Volume")

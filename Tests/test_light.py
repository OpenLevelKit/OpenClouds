"""Test the HDR capture guards independently of the renderer."""
from contextlib import redirect_stdout
import io
from math import cos, exp, pi, radians
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_light import validate, ELEVATIONS
from check_irradiance import compare, grid, read


def card():
    rows = []
    for name, angle in ELEVATIONS.items():
        source = .26 if name.endswith("Moon") else 120000
        scale = 1 if name.startswith("Bare") else 1.2
        radiance = source*.18/pi*cos(radians(90-angle))/scale
        direct, total = (0, .42*radiance) if name == "Deck" else (radiance, 1.1*radiance)
        rows.append(f"LightSample {name} {direct:.8f} {total:.8f} {scale}")
    return rows


def sweep(holdout):
    hours, radii, depths, modes = grid(holdout)
    for hour in hours:
        yield f"LightGrid {hour} 9.2 0 0 900 1000 1 0"
        for radius in radii:
            for tau in depths:
                direct = exp(-tau/cos(radians(15*(hour-12))))
                for mode in range(modes):
                    yield f"LightGrid {hour} {radius} {tau} {mode} {900*direct} 1000 {direct} 0"


class LightTests(unittest.TestCase):
    def test_illumination(self):
        rows = card()
        with redirect_stdout(io.StringIO()):
            validate("\n".join(rows))
            for bad in (rows[:-1], list(reversed(rows)), rows+rows,
                        rows[:6]+[rows[2].replace("Zenith", "Deck")]+rows[7:],
                        [rows[0].replace(" 1", " 0.1")]+rows[1:],
                        rows[:-1]+["LightSample Repeat 0 0 1.2"]):
                with self.assertRaises(ValueError):
                    validate("\n".join(bad))

    def test_sweep(self):
        for holdout, size in ((False, 24), (True, 54)):
            lines = list(sweep(holdout))
            data = read("\n".join(lines), holdout)
            summary = list(compare(data, holdout))
            self.assertEqual(len(summary), size)
            self.assertAlmostEqual(max(abs(row[-1]) for row in summary), 0)
            with self.assertRaises(ValueError):
                read("\n".join(lines), not holdout)
            with self.assertRaises(ValueError):
                read("\n".join(lines[:-1]+["LightGrid 11 12 1 0 1 1 1 0"]), holdout)

"""Check dates, source metadata and solar geometry without retrieving any observations."""
import argparse
import csv
from datetime import date
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from field_sites import PERIODS, Radiation, field_period, ground_light, minute_sensitivity


class Sites(unittest.TestCase):
    def test_manifest_pairs(self):
        for key, study in PERIODS.items():
            with (ROOT / "Tests" / study.manifest).open(encoding="ascii") as f:
                files = list(csv.DictReader(f, delimiter="\t"))
            names = [f"{day:%Y%m%d}_{study.site}_{product}.nc" for day in study.dates()
                     for product in ("der", "lwc-scaled-adiabatic")]
            self.assertCountEqual((row["filename"] for row in files), names, key)
            self.assertEqual(len({row["pid"] for row in files}), len(names))
            for row in files:
                self.assertRegex(row["sha256"], r"^[a-f0-9]{64}$")
                self.assertRegex(row["uuid"], r"^[a-f0-9-]{36}$")
                self.assertEqual(row["pid"], "https://hdl.handle.net/21.12132/1." +
                                 row["uuid"].replace("-", "")[:16])

    def test_stations(self):
        june = PERIODS["holdout"]
        august = PERIODS["lindenberg"]
        header = "PANGAEA.991440\nCoverage: LATITUDE: 52.210000 * LONGITUDE: 14.122000"
        august.check_header(header)
        for wrong in [header.replace("991440", "973262"), header.replace("52.210000", "51.968000")]:
            with self.assertRaises(ValueError):
                august.check_header(wrong)
        with self.assertRaises(ValueError):
            june.check_header(header)
        with self.assertRaises(ValueError):
            august.sun_height(date(2024,8,11), 720)
        with self.assertRaises(ValueError):
            august.sun_height(date(2023,8,11), 1440)

    def test_solar_geometry(self):
        # Longitude shifts the clock. Use dates in a normal and leap year.
        for key, day, minute, mu in (("holdout",date(2024,6,18),701,.87836),
                                     ("lindenberg",date(2023,8,11),668,.80185)):
            study = PERIODS[key]
            values = [study.sun_height(day,i) for i in range(1440)]
            self.assertLess(values[0],0)
            self.assertEqual(values.index(max(values)),minute)
            self.assertAlmostEqual(max(values),mu,places=4)

    def test_direct_radiation(self):
        # At 30 degrees elevation 400 W/m2 on a normal surface gives
        # 200 W/m2 on the horizontal. Another 400 W/m2 comes from the sky.
        good = ground_light(.5, 600, 400, 400)
        self.assertAlmostEqual(good.total, 3*good.direct)
        self.assertGreater(good.total, 1)
        for args in ((.5, 600, 800, 400), (.5, 600, -999, 600),
                     (.39, 600, 0, 600), (.6, 600, 1000, 0), (.5, float("nan"), 0, 0)):
            self.assertIsNone(ground_light(*args))

    def test_minute_sensitivity(self):
        # Compare only matched rows. Don't borrow a neighbour from another day.
        paired = {(1, 4): (.4, .01), (1, 5): (.5, .1), (1, 6): (.9, .9)}
        measured = {(1, m): Radiation(.1*m, .03) for m in range(3, 7)}
        measured[2, 7] = Radiation(.7, .02)
        n, errors = minute_sensitivity(paired, measured)
        self.assertEqual(n, 2)
        for actual, expected in zip(errors, (.1, 0, .1), strict=True):
            self.assertAlmostEqual(actual, expected)
        self.assertEqual(minute_sensitivity(paired, {}), (0, ()))

    def test_period_selection(self):
        for default in ("calibration", "holdout"):
            parser = argparse.ArgumentParser()
            field_period(parser, default)
            self.assertEqual(parser.parse_args([]).period, default)
            self.assertEqual(parser.parse_args(["--lindenberg"]).period, "lindenberg")
            self.assertEqual(parser.parse_args(["--autumn"]).period, "autumn")

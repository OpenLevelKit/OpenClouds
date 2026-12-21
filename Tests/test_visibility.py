import csv
import unittest

from Tools.check_visibility import INSTRUMENTS, MANIFEST, observation, summarize


class Visibility(unittest.TestCase):
    def test_conditions_and_radius_conversion(self):
        sample = {"liquid water content (g m-3)": "0.1", "effective diameter (µm)": "12.8",
                  "FD12P visibility (m)": "100"}
        self.assertEqual(observation(sample), (.1, 6.4, 100))
        for key, wrong in (("flag", ["1", "2"]),
                           ("FD12P visibility (m)", ["", "-9999.9", "0", "inf"]),
                           ("liquid water content (g m-3)", ["nan", "0", "0.6"]),
                           ("effective diameter (µm)", ["2", "61", ""])):
            for value in wrong:
                self.assertIsNone(observation({**sample, key: value}))

    def test_error_uses_sensor_denominator(self):
        stats = summarize([(100, 125, 125), (200, 150, 400), (100, 75, 150)])
        self.assertEqual(stats, (100, -25, 25, 50, 25, 50))

    def test_manifest(self):
        with MANIFEST.open(encoding="ascii", newline="") as file:
            rows = list(csv.DictReader(file, delimiter="\t"))
        self.assertEqual(len(rows), 14)
        self.assertEqual(len({r["filename"] for r in rows}), 14)
        for row in rows:
            self.assertRegex(row["sha256"], r"^[a-f0-9]{64}$")
            self.assertIn(row["filename"].split(".")[1], INSTRUMENTS)

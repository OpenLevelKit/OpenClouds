import csv
from pathlib import Path
import tempfile
import unittest

from Tools.benchmark_clouds import METRICS, MODES, schedule, summarize


class Benchmark(unittest.TestCase):
    def test_alternating_cameras_rotate_modes(self):
        scenes = ("above", "inside", "fog", "bank")
        positions = {(m, s): set() for m in MODES for s in scenes}
        for i in range(4):
            order = list(schedule(scenes, MODES, i))
            self.assertCountEqual(order, list(positions))
            self.assertEqual(order[0][1], scenes[-1 if i % 2 else 0])
            for j, key in enumerate(order):
                positions[key].add(j % len(MODES))
        self.assertTrue(all(len(slots) == 4 for slots in positions.values()))
        self.assertEqual(list(schedule(("fog",), ("Projection",), 3)), [("Projection", "fog")])

    def test_steady_frames_only(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "fixture.csv"
            with path.open("w", newline="") as out:
                rows = csv.writer(out)
                rows.writerow(METRICS)
                rows.writerows([[999] * 4] * 240)
                rows.writerows([[2, 1, 1.2, 1.5]] * 440)
                rows.writerows([[8, 1, 1.2, 1.5]] * 40)
                rows.writerow(["run-1"])
            self.assertEqual(summarize(path, "run-1"), (2, 8, 1, 1.2, 1.5, 2.5))
            with self.assertRaises(ValueError):
                summarize(path, "run-2")

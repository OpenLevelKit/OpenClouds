import csv
from pathlib import Path
import tempfile
import unittest

from Tools.benchmark_clouds import METRICS, MODES, check_commands, check_compiled, schedule, summarize, variants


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

    def test_sampling_is_opt_in(self):
        controls = variants("Balanced", "flight")
        self.assertEqual(controls["Balanced"], ("Balanced", []))
        self.assertEqual(tuple(controls), ("Balanced", "BalancedNear", "BalancedCloseUp"))
        for label, value in (("Near", 0), ("CloseUp", 1)):
            quality, flags = controls["Balanced"+label]
            self.assertEqual(quality, "Balanced")
            self.assertIn(f"r.VolumetricRenderTarget.Mode {value}", flags[0])
            self.assertIn("r.VolumetricCloud.DistanceToSampleMaxCount 2", flags[0])
            log = (f'r.VolumetricRenderTarget.Mode = "{value}"\n'
                   'r.VolumetricCloud.DistanceToSampleMaxCount = "2"\nr.VolumetricCloud.SampleMinCount = "8"')
            check_commands(log, flags)
            with self.assertRaises(ValueError):
                check_commands(log.replace('"8"', '"2"'), flags)
        projected = variants("Projection", "flight")
        self.assertEqual(tuple(projected), ("ProjectionEconomy", "ProjectionBalanced", "ProjectionHigh"))
        for name, (tier, flags) in projected.items():
            self.assertEqual(name, "Projection"+tier)
            self.assertEqual(flags, ["-CloudProjection"])
            check_commands("", flags)
        self.assertTrue(all(not flags for _, flags in variants("Compare","liquid").values()))

    def test_compiled_before_measuring(self):
        line = "Sky study compiling {} at frame {}\n".format
        check_compiled(line(0, 230)+line(0, 700))
        for text in ("", line(0, 230), line(3, 230)+line(0, 700), line(0, 230)+line(1, 700)):
            with self.assertRaises(ValueError):
                check_compiled(text)

    def test_paired_lighting(self):
        controls = variants("Balanced", "lighting")
        self.assertEqual(tuple(controls), ("BalancedScreen", "BalancedLumen"))
        for label, gi, reflections in (("Screen", 0, 2), ("Lumen", 1, 1)):
            tier, flags = controls["Balanced"+label]
            self.assertEqual(tier, "Balanced")
            self.assertEqual(flags[0], "-CloudEarth")
            self.assertIn("r.GenerateMeshDistanceFields=True", flags[1])
            command = flags[2]
            self.assertIn("r.VolumetricRenderTarget.Mode 0", command)
            self.assertIn("r.ScreenPercentage 100", command)
            self.assertIn("r.Lumen.HardwareRayTracing 0", command)
            self.assertIn(f"r.DynamicGlobalIlluminationMethod {gi}", command)
            self.assertIn(f"r.ReflectionMethod {reflections}", command)
            with self.assertRaises(ValueError):
                check_commands("", flags)
        with self.assertRaises(ValueError):
            variants("Projection", "lighting")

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

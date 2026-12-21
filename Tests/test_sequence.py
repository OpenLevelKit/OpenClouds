"""Validate the numeric output without needing Unreal or image libraries."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_capture import readings
from check_grain import balanced_budget


class Sampling(unittest.TestCase):
    def test_budget_requires_stable_average_and_worst_pose(self):
        balanced_budget([7.36, 2.13, 1.67, 1.34, 7.92])
        for errors in ([4]*4, [7]*5, [1, 1, 1, 1, 13], [float("nan")]*5):
            with self.assertRaises(ValueError):
                balanced_budget(errors)


def fixture():
    result = []
    for i in range(241):
        intensity = max(0, 36 - abs(i - 132))
        layer = "0.740 12.240" if intensity else "1.260 2.810"
        result.append(f"CloudSample {i} {7.5*i} {layer} {intensity}")
    return result


class Sequence(unittest.TestCase):
    def test_extract_only_readings(self):
        data = readings("ignored diagnostic\n" + "\n".join(fixture()))
        self.assertEqual(data[132], [0.74, 12.24, 36])
        self.assertEqual(data[-1], [1.26, 2.81, 0])
        self.assertEqual(len(data), 241)

    def test_reject_invalid_sequence(self):
        full = fixture()
        for invalid in (full[:-1], full + [full[-1]], list(reversed(full)),
                        full[:132] + [full[132][:-2] + "0"] + full[133:],
                        [full[0].replace("2.810", "99.0")] + full[1:],
                        [full[0].replace("0.0", "0.1")] + full[1:]):
            with self.assertRaises(ValueError):
                readings("\n".join(invalid))

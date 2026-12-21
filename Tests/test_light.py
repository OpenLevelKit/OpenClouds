"""Test the HDR capture guards independently of the renderer."""
from contextlib import redirect_stdout
import io
from math import cos, exp, pi, radians
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_light import validate, verify_lumen, verify_night, ELEVATIONS
from render_columns import day_sensitivity, field_results
from check_irradiance import chart, columns, compare, grid, read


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

    def test_lumen_requires_actual_passes_in_both_cameras(self):
        lines = ["r.GenerateMeshDistanceFields:1", 'r.Lumen.HardwareRayTracing = "0"']
        for view in ("AboveDeck", "FogGround"):
            lines.append("FlightProfile " + view)
            for event in ("VolumetricCloud", "VolumetricCloudShadow", "LumenScreenProbeGather",
                          "LumenSceneLighting", "LumenReflections", "TraceVoxels(Scene)",
                          "DiffuseIndirectComposite(DiffuseIndirect=ScreenProbeGather) 1920x1080"):
                lines.append("LogRHI: Display:   0.015 ms   "+event)
            lines.append("FlightSample " + view)
        log = "\n".join(lines)
        with redirect_stdout(io.StringIO()):
            verify_lumen(log)
        for token in ("LumenReflections", "LumenScreenProbeGather", "VolumetricCloud", "TraceVoxels",
                      "1920x1080", "FlightSample AboveDeck", "FlightProfile FogGround"):
            with self.assertRaises(ValueError):
                verify_lumen(log.replace(token, "fallback", 1))

    def test_night_jump(self):
        wings, sky, saturated = [45.]*68, [31.]*68, [0.]*68
        verify_night(True, wings, sky, saturated)
        for metric, frame, value in ((sky, 1, 184.), (sky, 0, 73.), (saturated, 16, .2),
                                     (wings, 1, 145.),
                                     (wings, 64, 59.), (wings, 63, 0.)):
            previous = metric[frame]
            metric[frame] = value
            with self.assertRaises(ValueError):
                verify_night(True, wings, sky, saturated)
            metric[frame] = previous
        with self.assertRaises(ValueError):
            verify_night(False, wings[:-1], sky, saturated)

    def test_field_profiles(self):
        rows = ["LightGrid 12 9.2 0 0 900 1000 1 0 193 377"] + [
            f"LightGrid 12 10 1.5 {mode} 201 550 {exp(-1.5)} 0.3 490 200" for mode in (0, 1)]
        inputs = [(12, 490, 200, 10, 10)]
        self.assertEqual(list(columns("\n".join(rows), inputs)), [(exp(-1.5)+.3, .55, .55)])
        for bad in (rows[:-1], rows*2, rows[::-1], rows[:2]+[rows[2].replace("490", "492")],
                    rows[:2]+[rows[2].replace("201", "300")], [rows[0].replace("900", "nan")]+rows[1:]):
            with self.assertRaises(ValueError):
                list(columns("\n".join(bad), inputs))

    def test_paired_meter_keeps_order_across_batches(self):
        calls = []

        def fake(rows):
            calls.append(len(rows))
            return [(hour, base, path) for hour, base, _, path, _ in rows]

        pairs = [(.5, [(i, 200, 20, 5), (i+1, 210, 18, 6)]) for i in range(50)]
        with patch("render_columns.render", side_effect=fake):
            result = list(field_results(pairs))
            self.assertEqual(calls, [96, 4])
            self.assertEqual(result, [(16, i+.5, 19) for i in range(50)])
            with self.assertRaises(ValueError):
                list(field_results([(.9, [pairs[0][1][0]])]))

    def test_daily_sensitivity(self):
        # The first date has two poor old readings. The second has one poor new one.
        self.assertEqual(day_sensitivity([1, 1, 2], [0]*3, [.5, 1, 0], [0, 0, .25]),
                         (1, 2, .25, -.25, .75))
        with self.assertRaises(ValueError):
            day_sensitivity([1, 1], [0, 0], [1, 1], [0, 1])

    def test_holdout_chart(self):
        header = ("CloudLab renderer volume -CloudMeter -CloudSweep -CloudHoldout -d3d12 -sm6\n"
                  "CloudLab lighting earth quality 1\nIgnored log text\n")
        rows = list(sweep(True))
        for i, row in enumerate(rows):
            parts = row.split()
            if parts[3] != "0":
                # The current total equals the ideal column. The original stays too bright.
                if parts[4] == "0":
                    parts[6] = str(float(parts[7])*1000)
                rows[i] = " ".join(parts)
        log = header + "\n".join(rows)
        series = chart(log)
        self.assertEqual(len(series), 54)
        direct = exp(-.6/cos(radians(15)))
        self.assertEqual(series[0], dict(elevation=75, radius=4.5, tau=.6, previous=100,
                                         total=round(100*direct, 2), model=round(100*direct, 2),
                                         direct=round(90*direct, 4)))
        self.assertEqual(series[-1]["elevation"], 15)
        for invalid in (log.replace("earth", "default"), log.replace("-CloudHoldout", ""),
                        log+"\nError: bad render", header+"\n".join(rows[:-1]),
                        header+"\n".join(sweep(True)), header+"\n".join(sweep(False))):
            with self.assertRaises(ValueError):
                chart(invalid)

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

"""Independent comparison with surface irradiance at Cabauw and Lindenberg.

Use a local copy of the BSRN research data following the conditions in
Docs/Scattering.md. The file is never redistributed with source or game builds.
"""
import argparse
import csv
from collections import defaultdict
from datetime import datetime
from pathlib import Path
import subprocess

import numpy as np

from check_profiles import root, sources, timed_profiles
from field_sites import PERIODS, field_period, ground_light, minute_sensitivity


def irradiance(path, period):
    study = PERIODS[period]
    accepted = study.dates()
    # Knap (2024) and Wacker (2026). Only score after freezing the model.
    header = []
    with path.open(encoding="utf-8-sig") as f:
        for line in f:
            header.append(line)
            if line.startswith("Date/Time\t"):
                break
        else:
            raise ValueError("Expected the PANGAEA tab-delimited download")
        study.check_header("".join(header))
        previous = None
        for row in csv.DictReader(f, fieldnames=line.rstrip().split("\t"), delimiter="\t"):
            stamp = datetime.fromisoformat(row["Date/Time"])
            if stamp.second or stamp.microsecond or (previous is not None and stamp <= previous):
                raise ValueError("Expected increasing whole-minute UTC stamps")
            previous = stamp
            day = stamp.date()
            if (day.year, day.month) != (accepted[0].year, accepted[0].month):
                raise ValueError("Check station measurement dates")
            if day not in accepted:
                continue
            minute = 60*stamp.hour+stamp.minute
            mu = study.sun_height(day, minute)
            try:
                total, normal, diffuse = (float(row[k+" [W/m**2]"]) for k in ("SWD","DIR","DIF"))
            except ValueError:
                continue
            ratios = ground_light(mu, total, normal, diffuse)
            if ratios is not None:
                yield (day, minute), ratios


def compare(folder, path, program, period, render=False):
    sources(folder, False, period)
    measured = dict(irradiance(path, period))
    sun_height = PERIODS[period].sun_height
    lines, times = [], []
    offsets = defaultdict(list)
    profiles = defaultdict(list)
    for day, hour, (base, depth, path_g, radius, _), _ in timed_profiles(folder, period):
        key = day, int(hour*60)
        if key in measured:
            mu = sun_height(*key)
            # Direct sunlight crosses the cloud away from the vertical beam.
            # This estimates the offset at mid-layer, without advection.
            offsets[key].append((base+.5*depth)*(1-mu*mu)**.5/mu)
            lines.append(f"{radius} {1.5*path_g/radius} {mu}\n")
            times.append(key)
            profiles[key].append((base, depth, path_g, radius))
    result = subprocess.run([str(program.resolve(strict=True))], text=True, check=True,
                            input="".join(lines), stdout=subprocess.PIPE)
    flux = defaultdict(list)
    for key, line in zip(times, result.stdout.splitlines(), strict=True):
        _, _, _, up, direct, diffuse = map(float, line.split())
        if abs(up + direct + diffuse - 1) > 1.e-8:
            raise ValueError("Flux budget failed")
        flux[key].append((direct+diffuse, direct))
    paired = {key: np.mean(v, axis=0) for key, v in flux.items() if len(v) == 2}
    uninterrupted = {k: v for k, v in paired.items()
                     if all((k[0], k[1]+i) in paired for i in range(-2, 3))}
    near = {k: v for k, v in paired.items() if np.mean(offsets[k]) <= 1000}
    far = {k: v for k, v in paired.items() if np.mean(offsets[k]) > 1000}
    for label, rows in (("all paired minutes", paired), ("centre of uninterrupted five minutes", uninterrupted),
                        ("offset up to 1 km", near), ("offset over 1 km", far)):
        if not rows:
            if not paired:
                raise ValueError("No measurements")
            print(label, "no matching measurements")
            continue
        model, beam = np.array(list(rows.values())).T
        obs = np.array([measured[k].total for k in rows])
        err = model-obs
        print(label, len(rows), "minutes over", len({k[0] for k in rows}), "days")
        print("median observed / model", *np.round([np.median(obs), np.median(model)], 4),
              "ratio above 1", int((obs>1).sum()))
        if len(rows) < 2:
            continue
        print("mean bias, mean abs, median abs, beam-only mean abs, half-bright mean abs, correlation",
              *np.round([err.mean(), abs(err).mean(), np.median(abs(err)),
                         abs(beam-obs).mean(), abs(.5-obs).mean(), np.corrcoef(model, obs)[0,1]],4))

    count, errors = minute_sensitivity(paired, measured)
    print("Common minutes", count, "MAE with ground shifted -1, 0, +1 min", *np.round(errors, 5))

    # A stress test for using one vertical column to drive sun visibility.
    # The finite-aperture instrument can include light scattered near the disk.
    dark = [k for k in paired if paired[k][1] < .01]
    sun = [k for k in dark if measured[k].direct > .10]
    print("Model direct below 1%", len(dark), "minutes. Measured direct above 10% in", len(sun),
          "on", len({k[0] for k in sun}), "dates")

    if render:
        from render_columns import day_sensitivity, field_results
        rows = field_results((sun_height(*key), profiles[key]) for key in paired)
        model, old, current = np.array(list(rows)).T
        reference = np.array([value[0] for value in paired.values()])
        np.testing.assert_allclose(model, reference, atol=1.e-6, rtol=0)
        obs = np.array([measured[k].total for k in paired])
        print("All paired minutes", len(current), "bias, mean abs, median abs, correlation (fractions)")
        for label, estimate in (("Column", model), ("Original card", old), ("Adjusted card", current)):
            diff = estimate-obs
            print(label, *np.round([diff.mean(), abs(diff).mean(), np.median(abs(diff)),
                                    np.corrcoef(estimate, obs)[0, 1]], 6))
        wins, n, gain, lo, hi = day_sensitivity([k[0] for k in paired], obs, old, current)
        print(f"Adjusted MAE lower on {wins}/{n} dates, date-balanced reduction {100*gain:.3f} points, "
              f"pooled reduction after omitting one date {100*lo:.3f} to {100*hi:.3f} points")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("bsrn", type=Path, help="Local BSRN table in tab-delimited UTF-8")
    field_period(parser, "holdout")
    parser.add_argument("--program", type=Path, default=root / "build/light.exe")
    parser.add_argument("--render", action="store_true", help="Also meter original and adjusted fill in UE")
    args = parser.parse_args()
    compare(args.folder, args.bsrn, args.program, args.period, args.render)

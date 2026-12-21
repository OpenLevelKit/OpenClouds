"""Independent comparison with surface irradiance at Cabauw, 8–30 June 2024.

Use a local copy of the BSRN research data following the conditions in
Docs/Optics.md. The file is never redistributed with source or game builds.
"""
import argparse
import csv
from collections import defaultdict
from datetime import datetime
from math import sin, cos, radians, pi, exp
from pathlib import Path
import subprocess

import numpy as np

from check_profiles import root, sources, timed_profiles


def sun_height(day, minute):
    # NOAA fractional-year approximation at the centre of a UTC minute.
    y = 2*pi/366 * (152 + day - 1 + ((minute+.5)/60 - 12)/24)
    correction = 229.18*(.000075+.001868*cos(y)-.032077*sin(y)-.014615*cos(2*y)-.040849*sin(2*y))
    dec = (.006918-.399912*cos(y)+.070257*sin(y)-.006758*cos(2*y)+.000907*sin(2*y)
           -.002697*cos(3*y)+.00148*sin(3*y))
    lat = radians(51.968)
    hour_angle = radians((minute+.5+correction+4*4.928)/4-180)
    return sin(lat)*sin(dec)+cos(lat)*cos(dec)*cos(hour_angle)


def irradiance(path):
    # Knap (2024), PANGAEA.973260, Cabauw BSRN. No observation used for fitting.
    with path.open(encoding="utf-8-sig") as f:
        for line in f:
            if line.startswith("Date/Time\t"):
                break
        else:
            raise ValueError("Expected the PANGAEA tab-delimited download")
        for row in csv.DictReader(f, fieldnames=line.rstrip().split("\t"), delimiter="\t"):
            stamp = datetime.fromisoformat(row["Date/Time"])
            if (stamp.year, stamp.month) != (2024, 6):
                raise ValueError("Expected Cabauw, June 2024")
            minute = 60*stamp.hour+stamp.minute
            mu = sun_height(stamp.day, minute)
            if mu < .4:
                continue
            try:
                total, normal, diffuse = (float(row[k+" [W/m**2]"]) for k in ("SWD","DIR","DIF"))
            except ValueError:
                continue
            # Check the independent components against the global pyranometer.
            if not (0 < total < 1500 and normal >= -5 and diffuse > 0 and
                    abs(total - diffuse - mu*normal) <= max(20, .05*total)):
                continue
            clear = 1098*mu*exp(-.059/mu)  # Haurwitz. Keep measured ratios above one.
            yield (stamp.day, minute), total/clear


def compare(folder, path, program):
    sources(folder, False, holdout=True)
    measured = dict(irradiance(path))
    lines, times = [], []
    offsets = defaultdict(list)
    for day, hour, (base, depth, path_g, radius, _), _ in timed_profiles(folder, True):
        key = day, int(hour*60)
        if key in measured:
            mu = sun_height(*key)
            # Direct sunlight crosses the cloud away from the vertical beam.
            # This estimates the offset at mid-layer, without advection.
            offsets[key].append((base+.5*depth)*(1-mu*mu)**.5/mu)
            lines.append(f"{radius} {1.5*path_g/radius} {mu}\n")
            times.append(key)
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
            raise ValueError("No measurements")
        model, beam = np.array(list(rows.values())).T
        obs = np.array([measured[k] for k in rows])
        err = model-obs
        print(label, len(rows), "minutes over", len({k[0] for k in rows}), "days")
        print("median observed / model", *np.round([np.median(obs), np.median(model)], 4),
              "ratio above 1", int((obs>1).sum()))
        print("mean bias, mean abs, median abs, beam-only mean abs, half-bright mean abs, correlation",
              *np.round([err.mean(), abs(err).mean(), np.median(abs(err)),
                         abs(beam-obs).mean(), abs(.5-obs).mean(), np.corrcoef(model, obs)[0,1]],4))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("bsrn", type=Path, help="Local tab-delimited PANGAEA.973260 file, UTF-8")
    parser.add_argument("--program", type=Path, default=root / "build/light.exe")
    args = parser.parse_args()
    compare(args.folder, args.bsrn, args.program)

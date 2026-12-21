"""Compare the game's gray card response with its own ideal liquid column."""
from dataclasses import dataclass
import json
from math import cos, exp, radians
from pathlib import Path
import re
from statistics import mean, median
import sys

from check_capture import check_renderer, require


@dataclass(frozen=True)
class Sample:
    hour: float
    radius: float
    tau: float
    mode: int
    beam: float
    total: float
    direct: float
    diffuse: float
    base: float = 193
    depth: float = 377


def grid(holdout):
    if holdout:
        return (13, 15, 17), (4.5, 12, 22.5), (.6, 2, 5, 10, 20, 35), 2
    return (12, 14, 16, 17.5), (9.2,), (.3, 1, 3, 7, 14, 28), 3


def read(text, holdout):
    hours, radii, depths, modes = grid(holdout)
    expected = []
    for hour in hours:
        expected.append((hour, 9.2, 0, 0))
        expected.extend((hour, r, tau, m) for r in radii for tau in depths for m in range(modes))
    rows = samples(text)
    require(len(expected) == len(rows), "Incomplete light sweep")
    data = {}
    for key, s in zip(expected, rows):
        require((s.hour, s.radius, s.tau, s.mode) == key, "Unexpected sample order")
        require((s.base, s.depth) == (193, 377), "Unexpected deck")
        data[key] = s
    return data


def samples(text):
    data = []
    for row in re.findall(r"LightGrid ([^\r\n]+)", text):
        s = Sample(*map(float, row.split()))
        mu = cos(radians(15*(s.hour-12)))
        require(mu > 0 and abs(s.direct-exp(-s.tau/mu)) < 1.e-6 and 0 <= s.diffuse <= 1-s.direct+1.e-6,
                "Column direct or diffuse fraction")
        require(0 <= s.beam <= s.total < 60000, "Bad HDR reading")
        data.append(s)
    return data


def columns(text, profiles):
    rows = samples(text)
    require(1 <= len(profiles) <= 128 and len(rows) == len(profiles)*3, "Incomplete column test")
    for i, (hour, base, depth, path, radius) in enumerate(profiles):
        clear, current, original = rows[3*i:3*i+3]
        require(abs(clear.hour-hour) < 1.e-8 and clear.tau == clear.mode == 0 and
                0 < clear.beam < clear.total, "Missing clear reference")
        for mode, s in enumerate((current, original)):
            actual = (s.hour, s.base, s.depth, s.radius, s.tau)
            target = (hour, base, depth, radius, 1.5*path/radius)
            require(s.mode == mode and all(abs(x-y)<1.e-8 for x,y in zip(actual, target)), "Wrong column")
        require(abs(current.beam-original.beam) < .01*clear.beam, "Fill changed direct light")
        yield (current.direct+current.diffuse, original.total/clear.total, current.total/clear.total)


def compare(data, holdout):
    hours, radii, depths, _ = grid(holdout)
    for hour in hours:
        clear = data[hour, 9.2, 0, 0]
        require(0 < clear.beam < clear.total, "Missing skylight or direct light")
        for radius in radii:
            for tau in depths:
                current = data[hour, radius, tau, 0]
                base = data[hour, radius, tau, 1]
                require(abs(current.beam-base.beam) < .01*clear.beam, "Fill changed direct light")
                probe = data.get((hour, radius, tau, 2))
                sensitivity = (probe.total-base.total)/clear.total if probe else 0
                yield (hour, radius, tau, current.direct+current.diffuse, base.total/clear.total,
                       current.total/clear.total, sensitivity, current.beam/clear.beam-current.direct)


def checked(data, holdout):
    results = list(compare(data, holdout))
    before, after = ([100*abs(row[i]-row[3]) for row in results] for i in (4, 5))
    beam = [100*abs(row[7]) for row in results]
    require(max(beam) < 2, "Shadow map diverged from expected direct transmission")
    require(mean(after) < mean(before) and median(after) < median(before), "No reduction in ground light error")
    return results, before, after, beam


def report(data, holdout):
    results, before, after, beam = checked(data, holdout)
    print("hour radius depth target baseline current unit-response direct-error")
    for row in results:
        print(" ".join(f"{x:.5f}" for x in row))
    for label, errors in (("Original", before), ("Current", after)):
        print(f"{label} error over {len(errors)} columns (percentage points), "
              f"median {median(errors):.3f}, mean {mean(errors):.3f}, worst {max(errors):.3f}")
    print(f"Direct errors (points), median {median(beam):.3f}, worst {max(beam):.3f}")


def chart(log):
    """Only the synthetic holdout. Never copy log text or field records."""
    check_renderer(log, "Volume")
    require(all(s in log for s in ("-CloudMeter", "-CloudSweep", "-CloudHoldout", "-d3d12 -sm6",
                                   "CloudLab lighting earth quality 1")), "Use the Balanced native holdout")
    data = read(log, True)
    results, *_ = checked(data, True)
    rows = []
    for hour, radius, tau, model, previous, total, *_ in results:
        # All bars share a clear TOTAL denominator, including the direct part.
        direct = data[hour, radius, tau, 0].beam / data[hour, 9.2, 0, 0].total
        require(0 <= direct <= total <= 1 and 0 <= previous <= 1, "Review out-of-range card readings")
        rows.append(dict(elevation=int(90-15*(hour-12)), radius=radius, tau=tau,
                         model=round(100*model, 2), previous=round(100*previous, 2),
                         total=round(100*total, 2), direct=round(100*direct, 4)))
    return rows


if __name__ == "__main__":
    log = (Path(sys.argv[1]) / "editor.log").read_text(encoding="utf-8", errors="replace")
    if "--chart" in sys.argv[2:]:
        require(sys.argv[2:] == ["Volume", "--holdout", "--chart"], "Expected Volume --holdout --chart")
        print(json.dumps(chart(log), allow_nan=False, separators=(",", ":")))
        sys.exit(0)
    check_renderer(log, sys.argv[2])
    if "--columns" in sys.argv[3:]:
        lines = (Path(sys.argv[1]) / "columns.txt").read_text(encoding="ascii").splitlines()
        values = [tuple(map(float, line.split())) for line in lines]
        print("Measured", len(list(columns(log, values))), "complete profiles")
    else:
        holdout = "--holdout" in sys.argv[3:]
        report(read(log, holdout), holdout)

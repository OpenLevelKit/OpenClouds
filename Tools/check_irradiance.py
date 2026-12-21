"""Compare the game's gray card response with its own ideal liquid column."""
from dataclasses import dataclass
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
    rows = re.findall(r"LightGrid ([^\r\n]+)", text)
    require(len(expected) == len(rows), "Incomplete light sweep")
    data = {}
    for key, row in zip(expected, rows):
        s = Sample(*map(float, row.split()))
        require((s.hour, s.radius, s.tau, s.mode) == key, "Unexpected sample order")
        mu = cos(radians(15*(s.hour-12)))
        require(abs(s.direct-exp(-s.tau/mu)) < 1.e-6 and 0 <= s.diffuse <= 1-s.direct+1.e-6,
                "Column direct or diffuse fraction")
        require(0 <= s.beam <= s.total < 60000, "Bad HDR reading")
        data[key] = s
    return data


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


def report(data, holdout):
    results = list(compare(data, holdout))
    print("hour radius depth target baseline current unit-response direct-error")
    for row in results:
        print(" ".join(f"{x:.5f}" for x in row))
    distributions = []
    for label, i in (("Original", 4), ("Current", 5)):
        errors = [100*abs(row[i]-row[3]) for row in results]
        distributions.append(errors)
        print(f"{label} error over {len(errors)} columns (percentage points), "
              f"median {median(errors):.3f}, mean {mean(errors):.3f}, worst {max(errors):.3f}")
    beam = [100*abs(row[7]) for row in results]
    print(f"Direct errors (points), median {median(beam):.3f}, worst {max(beam):.3f}")
    before, after = distributions
    require(max(beam) < 2, "Shadow map diverged from expected direct transmission")
    require(mean(after) < mean(before) and median(after) < median(before), "No reduction in ground light error")


if __name__ == "__main__":
    log = (Path(sys.argv[1]) / "editor.log").read_text(encoding="utf-8", errors="replace")
    check_renderer(log, sys.argv[2])
    holdout = "--holdout" in sys.argv[3:]
    report(read(log, holdout), holdout)

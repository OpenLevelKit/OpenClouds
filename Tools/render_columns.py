"""Run the optional editor card experiment on locally matched field profiles.

One row supplies hour at the equator on day 81, cloud base, depth, water
path and effective radius. The independent radiation readings stay in Python.
"""
from collections import defaultdict
from math import acos, degrees, isfinite
import os
from pathlib import Path
import re
from statistics import fmean
import subprocess
import tempfile

from check_capture import check_renderer, require
from check_irradiance import columns

ROOT = Path(__file__).resolve().parents[1]
# Bound each offscreen session to 288 readings with a fresh weather clock.
BATCH = 96


def render(profiles):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "columns.txt"
        path.write_text("".join(" ".join(f"{x:.12f}" for x in row)+"\n" for row in profiles), encoding="ascii")
        result = subprocess.run(["pwsh", "-NoProfile", "-File", str(ROOT / "Tools/capture.ps1"),
                                 "-Mode", "Volume", "-Columns", str(path)], cwd=ROOT,
                                text=True, capture_output=True, timeout=600, errors="replace")
    ids = re.findall(r"^Private capture ([0-9a-f]{32})$", result.stdout, re.M)
    require(len(ids) == 1, "Check PowerShell and UE_59_ROOT before running the meter")
    print("Private capture", ids[0], flush=True)
    require(result.returncode == 0, "Inspect the private meter log")
    parent = os.environ.get("OPENCLOUDS_CAPTURES") or ROOT / "Saved/Screenshots/CloudLab"
    log = (Path(parent) / ids[0] / "editor.log").read_text(encoding="utf-8", errors="replace")
    check_renderer(log, "Volume")
    return list(columns(log, profiles))


def day_sensitivity(days, observed, original, current):
    # Minutes from one weather episode are correlated. Give each contributing
    # date equal weight and then omit one date at a time from the pooled result.
    by_day = defaultdict(list)
    for day, y, a, b in zip(days, observed, original, current, strict=True):
        require(all(map(isfinite, (y, a, b))), "Invalid ground light reading")
        by_day[day].append(abs(a-y)-abs(b-y))
    require(len(by_day) > 1, "At least two dates required")
    means = [fmean(row) for row in by_day.values()]
    omissions = [fmean(v for d, row in by_day.items() if d != date for v in row) for date in by_day]
    return sum(x>0 for x in means), len(means), fmean(means), min(omissions), max(omissions)


def field_results(pairs):
    # Match solar elevation only. Horizontal rotations are immaterial for
    # the flat, unbroken deck used here. Compare both half-minute profiles.
    values = []
    for mu, pair in pairs:
        require(len(pair) == 2 and .4 <= mu <= 1, "Expected two accepted profiles per minute")
        hour = 12 + degrees(acos(mu))/15
        for base, depth, path, radius in pair:
            values.append((hour, base, depth, path, radius))
    for start in range(0, len(values), BATCH):
        rows = render(values[start:start+BATCH])
        for a, b in zip(rows[::2], rows[1::2], strict=True):
            yield tuple((x+y)*.5 for x, y in zip(a, b, strict=True))

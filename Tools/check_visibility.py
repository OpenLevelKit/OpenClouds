"""Contrast the C++ liquid model with PaCE 2022 FD12P visibility. See Docs/Optics.md."""
import argparse
from collections import Counter
import csv
from hashlib import sha256
from math import isfinite
from pathlib import Path
from statistics import median
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "Tests/pace.tsv"
INSTRUMENTS = ("CAS", "CDA", "FSSP", "ICEMET")


def inputs(folder):
    with MANIFEST.open(encoding="ascii", newline="") as file:
        for row in csv.DictReader(file, delimiter="\t"):
            name = row["filename"]
            if Path(name).name != name or not name.endswith(".csv"):
                raise ValueError("Invalid manifest name")
            path = folder / name
            if sha256(path.read_bytes()).hexdigest() != row["sha256"]:
                raise ValueError("Wrong file version: " + name)
            yield name.split(".")[1], path


def observation(row):
    # v3 flags wind-sector issues in CAS and possible ice contamination in ICEMET.
    if "flag" in row and row["flag"] != "0":
        return None
    diameter = next(k for k in row if k and k.startswith("effective diameter ("))
    mass, size, visibility = (float(row[key] or "nan") for key in
                              ("liquid water content (g m-3)", diameter, "FD12P visibility (m)"))
    radius = size / 2
    if not (0 < mass <= .5 and 3 <= radius <= 30 and isfinite(visibility) and visibility > 0):
        return None
    return mass, radius, visibility


def predict(program, records):
    lines = "".join(f"{mass} {radius}\n" for mass, radius, _ in records)
    values = subprocess.run([program, "--fog"], text=True, input=lines, check=True,
                            capture_output=True).stdout.splitlines()
    for (_, _, measured), line in zip(records, values, strict=True):
        estimate, fixed = map(float, line.split())
        if not all(isfinite(x) and x > 0 for x in (estimate, fixed)):
            raise ValueError("Invalid predicted optical range")
        yield measured, estimate, fixed


def summarize(results):
    obs, model, fixed = zip(*results)
    signed = [a - b for a, b in zip(model, obs)]
    error = sorted(map(abs, signed))
    relative = [abs(x) / o for x, o in zip(signed, obs)]
    baseline = [abs(a - b) / b for a, b in zip(fixed, obs)]
    return (median(obs), median(signed), median(error), error[(9 * len(error) - 1) // 10],
            100 * median(relative), 100 * median(baseline))


def validate_replay(files):
    # Compare the exact sequence played by CloudLab to every original minute.
    source = ROOT / "Source/CloudLab/PallasVisibility.h"
    body = source.read_text(encoding="utf-8").split("PallasRanges[] = {")[1].split("}")[0]
    values = [float(value) for value in body.split(",")]
    path, = (p for _, p in files if p.name == "FMI.FSSP.b1.20220913.csv")
    with path.open(encoding="latin1", newline="") as file:
        data = [(int(row["min"]), float(row["FD12P visibility (m)"])) for row in csv.DictReader(file)
                if stamp(row)[:4] == (2022, 9, 27, 7) and 20 <= int(row["min"]) <= 50]
    if data != list(zip(range(20, 51), values, strict=True)):
        raise ValueError("CloudLab replay differs from the FD12P series")


def stamp(row):
    return tuple(int(row[key]) for key in ("year", "month", "day", "hour", "min"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--program", type=Path, default=ROOT / "build/columns.exe")
    args = parser.parse_args()
    files = list(inputs(args.folder))
    validate_replay(files)
    common = {}
    print("probe kept total median-obs bias median-abs p90-abs median-relative-% fixed-radius-%")
    for probe in INSTRUMENTS:
        records = []
        times = []
        counts = Counter()
        for instrument, path in files:
            if instrument != probe:
                continue
            with path.open(encoding="latin1", newline="") as file:
                for row in csv.DictReader(file):
                    time = stamp(row)
                    counts[time] += 1
                    sample = observation(row)
                    if sample:
                        records.append(sample)
                        times.append(time)
        # Some timestamps have multiple, differing records. Exclude all copies.
        times, records = zip(*((k, v) for k, v in zip(times, records) if counts[k] == 1))
        results = list(predict(args.program, records))
        common[probe] = dict(zip(times, results, strict=True))
        stats = summarize(results)
        print(probe, len(records), sum(counts.values()), *(round(value, 2) for value in stats))
    shared = set.intersection(*(set(records) for records in common.values()))
    consistent = {key for key in shared if len({records[key][0] for records in common.values()}) == 1}
    print("Conflicting FD12P values", len(shared - consistent))
    shared = consistent
    print("Same minutes on all instruments", len(shared))
    for probe in INSTRUMENTS:
        stats = summarize(common[probe][key] for key in shared)
        print(probe, *(round(value, 2) for value in stats))


if __name__ == "__main__":
    main()

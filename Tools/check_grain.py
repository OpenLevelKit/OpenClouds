"""Measure shimmer while the flight camera, lighting and cloud field hold still."""
import argparse
from pathlib import Path
import re
from statistics import mean

from check_capture import check_renderer, require

TIMES = (0, 33.5, 39, 53.5, 159.25)
CHECK = (18, 30, 37, 157.5, 171)
# A fixed region to the left of the wing at 1920 x 1080.
REGION = (80, 160, 720, 920)


def balanced_budget(differences):
    # Visible banding in the original implementation scored over seven on
    # both sets. Leave room for driver and reconstruction differences.
    require(len(differences) == len(TIMES), "Expected all five poses")
    require(mean(differences) < 6 and max(differences) < 12, "Check projected cloud sampling")


def rms(a, b):
    from PIL import ImageChops, ImageStat
    return ImageStat.Stat(ImageChops.difference(a, b)).rms[0]


def check(folder, mode, dense, reference=None, times=TIMES):
    from PIL import Image, ImageFilter, ImageStat
    text = (folder / "editor.log").read_text(encoding="utf8", errors="replace")
    check_renderer(text, mode)
    require(text.count("CloudDensityReference 144") == (len(times) if dense else 0), "Unexpected ray budget")
    poses = [(name, float(t)) for name, t in re.findall(r"CloudHold (Hold\d-\d+) ([\d.]+)", text)]
    expected = [(f"Hold{view}-{i:02}", t) for view, t in enumerate(times) for i in range(16)]
    require(poses == expected, "Camera or cloud clock changed during a hold")
    settings = re.findall(r"CloudLab lighting (\w+) quality (\d+)", text)
    require(len(settings) == 1, "Missing light mode or quality")
    if reference:
        require(mode != "Volume" and not dense, "Only compare ordinary projection to a dense run")
        require(settings == check(reference, mode, True, times=times), "Different light mode or quality")
        print("Last column compares against 144 intervals")
    print("Weather seconds, mean luma, RMS change, RMS detail, peak RMS change (8-bit)")
    differences = []
    for view, t in enumerate(times):
        levels, temporal, spatial, error = [], [], [], []
        previous = None
        for name, _ in poses[16*view:16*view+16]:
            with Image.open(folder/(name+".png")) as image:
                require(image.size == (1920,1080), "Expected 1080p")
                current = image.crop(REGION).convert("L")
            if reference:
                with Image.open(reference/(name+".png")) as target:
                    error.append(rms(current, target.crop(REGION).convert("L")))
            levels.append(ImageStat.Stat(current).mean[0])
            spatial.append(rms(current, current.filter(ImageFilter.GaussianBlur(2))))
            if previous is not None:
                temporal.append(rms(current, previous))
            previous = current
        if error:
            differences.append(mean(error))
        delta = f" {mean(error):.3f}" if error else ""
        print(f"{t:6.2f} {mean(levels):.3f} {mean(temporal):.3f} {mean(spatial):.3f} {max(temporal):.3f}{delta}")
        require(10 < min(levels) <= max(levels) < 246, "Exposure in stationary hold")
        require(max(temporal) < 25, "Abrupt change in stationary cloud")
    if differences:
        print(f"Mean of pose RMS differences {mean(differences):.3f}, worst {max(differences):.3f}")
        if mode == "Projection" and settings == [("default", "1")]:
            balanced_budget(differences)
    return settings


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("mode", choices=("Projection", "MobilePreview", "Volume"))
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--dense", action="store_true")
    parser.add_argument("--holdout", action="store_true")
    args = parser.parse_args()
    check(args.folder, args.mode, args.dense, args.reference, CHECK if args.holdout else TIMES)

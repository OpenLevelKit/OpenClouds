"""Measure shimmer while the flight camera, lighting and cloud field hold still."""
import argparse
from pathlib import Path
import re
from statistics import mean

from PIL import Image, ImageChops, ImageFilter, ImageStat

from check_capture import check_renderer, require

TIMES = (0, 33.5, 39, 53.5, 159.25)
# A fixed region to the left of the wing at 1920 x 1080.
REGION = (80, 160, 720, 920)


def rms(a, b):
    return ImageStat.Stat(ImageChops.difference(a, b)).rms[0]


def check(folder, mode, dense, reference=None):
    text = (folder / "editor.log").read_text(encoding="utf8", errors="replace")
    check_renderer(text, mode)
    require(text.count("CloudDensityReference 144") == (len(TIMES) if dense else 0), "Unexpected ray budget")
    poses = [(name, float(t)) for name, t in re.findall(r"CloudHold (Hold\d-\d+) ([\d.]+)", text)]
    expected = [(f"Hold{view}-{i:02}", t) for view, t in enumerate(TIMES) for i in range(16)]
    require(poses == expected, "Camera or cloud clock changed during a hold")
    if reference:
        require(mode != "Volume" and not dense, "Only compare ordinary projection to a dense run")
        check(reference, mode, True)
        print("Last column compares against 144 intervals")
    print("Weather seconds, mean luma, RMS change, RMS detail, peak RMS change (8-bit)")
    for view, t in enumerate(TIMES):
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
        delta = f" {mean(error):.3f}" if error else ""
        print(f"{t:6.2f} {mean(levels):.3f} {mean(temporal):.3f} {mean(spatial):.3f} {max(temporal):.3f}{delta}")
        require(10 < min(levels) <= max(levels) < 246, "Exposure in stationary hold")
        require(max(temporal) < 25, "Abrupt change in stationary cloud")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("mode", choices=("Projection", "MobilePreview", "Volume"))
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--dense", action="store_true")
    args = parser.parse_args()
    check(args.folder, args.mode, args.dense, args.reference)

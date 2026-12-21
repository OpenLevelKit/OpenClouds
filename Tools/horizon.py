"""Reproduce the web chart with only the six lossless crops and Pillow."""
from hashlib import sha256
import json
from pathlib import Path

from check_optics import FAR_RANGES, distant_reference, require, target_rows

ROOT = Path(__file__).resolve().parents[1]
VIEWS = ROOT / "Docs/Views"
CHART = ROOT / "Tests/Horizon"


def meter():
    from PIL import Image

    def crop(path):
        with Image.open(path) as im:
            require(im.size == (816, 184), "Check the lossless target crop")
            return im.convert("RGB")

    def rows(dark, light):
        return list(target_rows(crop(dark), crop(light), light.stem, first_panel=4, crop_left=1088))

    clear = rows(CHART / "Clear0.webp", CHART / "Clear1.webp")
    require(min(clear) > .3 and max(clear) < .96, "Check the clear reference")
    measured, pictures = {}, []
    for key in ("Before", "After"):
        bright = VIEWS / f"Horizon{key}.webp"
        pictures.append(sha256(bright.read_bytes()).hexdigest())
        measured[key] = [signal / ref for signal, ref in zip(rows(CHART / f"{key}0.webp", bright), clear)]

    panels = []
    for index, distance in enumerate(FAR_RANGES[4:]):
        points = []
        for row in range(64):
            i = 64 * index + row
            expected = distant_reference("Shelf", index + 4, row)
            points.append([round(v * 100, 2) for v in (expected, measured["Before"][i], measured["After"][i])])
        require(max(abs(a - b) for a, _, b in points) < 2, "Check measured transmission")
        panels.append({"metres": distance, "rows": points})
    return {"sha256": pictures, "columns": ["reference", "before", "after"], "panels": panels}


if __name__ == "__main__":
    print(json.dumps(meter(), separators=(",", ":")))

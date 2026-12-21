"""Verify two real local viewports, near-field isolation and single-player recovery."""
from pathlib import Path
import sys

from PIL import Image, ImageChops

from check_capture import check_renderer, require


def check(folder, mode):
    check_renderer((folder / "editor.log").read_text(encoding="utf8", errors="replace"), mode)
    frames = {}
    for name in "Dry First Second Both Distant DistantCovered Single SingleCovered".split():
        with Image.open(folder / (name+".png")) as view:
            require(view.size == (1920, 1080), f"Resolution at {name}")
            frames[name] = view.convert("L")

    def changed(a, b, y0=0, y1=1080):
        # Native temporal reconstruction can move distant cloud highlights
        # even when all rain components in that view are hidden.
        diff = ImageChops.difference(frames[a], frames[b]).crop((0, y0+8, 1920, y1-8))
        return sum(diff.histogram()[25:])

    for start, active, other in ((0, "First", "Second"), (540, "Second", "First")):
        dry = changed("Dry", other, start, start+540)
        wet = changed("Dry", active, start, start+540)
        joined = changed(active, "Both", start, start+540)
        print(f"{active} wet {wet}, inactive {dry}, extra with both {joined}")
        require(wet>65 and dry<.05*wet, f"Check isolated streaks in {active}")
        require(joined<.05*wet, f"Overlapping rain fields in {active}")
    far = changed("Distant", "DistantCovered", 540)
    print(f"Far view changed {far} pixels at the same threshold")
    require(far < 40, "Rain outside storm footprint")
    require(changed("Single","SingleCovered")>120, "Rain did not return to the primary player")
    print(f"{mode} passed shared-camera, distant and single-player rain checks")


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2])

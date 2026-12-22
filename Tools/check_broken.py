"""Compare the light under a broken deck with the forecast query and check its views."""
from array import array
from pathlib import Path
import re
import sys

from check_capture import check_renderer, require

VIEWS = ("Toward TowardOpen Across Away Ridge RidgeLater RidgeOpen LowSun Sparse Above "
         "Zenith").split()
CASES = 8
SHAFTS = 3


def beams(text, mode):
    # The mobile atlas stores 32 m texels. Desktop light functions have no grid.
    tolerance, bias = (0.08, 0.02) if mode == "MobilePreview" else (0.005, 0.005)
    rows = re.findall(r"BeamCheck (\d+) .*? pixels (\d+) rendered (-?[\d.]+) query ([\d.]+) rms ([\d.]+) "
                      r"p99 (-?[\d.]+) shaded ([\d.]+) same ([\d.]+)", text)
    require([int(r[0]) for r in rows] == list(range(CASES)), "Incomplete beam comparison")
    for row in rows:
        index, pixels = int(row[0]), int(row[1])
        seen, query, rms, p99, shaded, same = map(float, row[2:])
        print(f"case {index}: rendered {seen:.4f}, query {query:.4f}, rms {rms:.4f}, p99 {p99:.4f}, "
              f"shaded {shaded:.3f}, same side of half {same:.4f}")
        require(pixels == 65536 and 0 < query < 1, f"Incomplete case {index}")
        require(rms < tolerance and abs(seen-query) < bias, f"Light disagrees in case {index}")
    rows = re.findall(r"ShaftCheck (\d+) blocks (\d+) scale (-?[\d.]+) error ([\d.]+) reversed ([\d.]+)", text)
    require([int(r[0]) for r in rows] == list(range(SHAFTS)), "Incomplete shaft comparison")
    for index, blocks, scale, error, mirrored in rows:
        print(f"shafts {index}: {blocks} blocks, relative error {error}, reversed {mirrored}, scale {scale}")
        require(int(blocks) > 500 and float(scale) > 0 and float(error) < .10 and
                float(mirrored) > 2*float(error), f"Shafts disagree in case {index}")


def correlation(pairs):
    n = len(pairs)
    ma, mb = (sum(p[i] for p in pairs)/n for i in (0, 1))
    ab = sum((a-ma)*(b-mb) for a, b in pairs)
    aa, bb = (sum((p[i]-m)**2 for p in pairs) for i, m in ((0, ma), (1, mb)))
    return ab/max(1e-12, (aa*bb)**.5)


def picture(folder, image):
    """Match the drawn clouds with the forecast along the same camera rays."""
    from PIL import Image
    wide, high = 192, 108
    plane = array("f", (folder / "Zenith.expected").read_bytes())
    require(len(plane) == wide*high and min(plane) >= 0, "Prediction for Zenith")
    # Cloud is gray and clear sky is blue.
    raw = image.resize((wide, high), Image.Resampling.BOX).tobytes()
    seen = [1-(b-r)/(b+r+1) for r, b in zip(raw[::3], raw[2::3])]
    scores = []
    # The same prediction with either axis or both reversed is the control.
    for fx, fy in ((0, 0), (1, 0), (0, 1), (1, 1)):
        scores.append(correlation([(plane[(high-1-y if fy else y)*wide+(wide-1-x if fx else x)], seen[y*wide+x])
                                   for y in range(high) for x in range(wide)]))
    print(f"Clouds correlation {scores[0]:.3f}, reversed {', '.join(f'{s:.3f}' for s in scores[1:])}")
    require(scores[0] > .8 and scores[0] > max(scores[1:])+.3, "Clouds do not follow the forecast")


def clear(image):
    """Share of blue sky. Unreal skips the clouds until their shaders have compiled."""
    from PIL import ImageChops
    red, _, blue = image.split()
    count = ImageChops.subtract(blue, red).histogram()
    return sum(count[41:])/sum(count)


def views(folder, text):
    from PIL import Image, ImageChops, ImageStat
    require(re.findall(r"BrokenView (\w+) ready 1", text) == VIEWS, "Missing broken cloud view")
    images = {}
    for name in VIEWS:
        with Image.open(folder / (name+".png")) as im:
            require(im.size == (1920, 1080), f"Resolution of {name}")
            low, high = im.convert("L").getextrema()
            mean = ImageStat.Stat(im.convert("L")).mean[0]
            require(20 < mean < 235 and high-low > 40, f"Exposure of {name} {mean:.1f}")
            images[name] = im.convert("RGB").resize((960, 540), Image.Resampling.LANCZOS)
    for a, b, least in (("Toward", "TowardOpen", 1), ("Ridge", "RidgeLater", 1),
                        ("RidgeLater", "RidgeOpen", 1), ("Toward", "Sparse", 3)):
        change = sum(ImageStat.Stat(ImageChops.difference(images[a], images[b])).mean)/3
        print(f"{a} vs {b} mean channel change {change:.2f}")
        require(change > least, f"Check {a} against {b}")
    blue = clear(images["Toward"].crop((0, 8, 600, 165)))
    print(f"Blue sky in Toward {blue:.2f}")
    require(blue < .3, "The deck is missing in Toward. Shaders may have been compiling, so capture again")
    picture(folder, images["Zenith"])


if __name__ == "__main__":
    root, mode = Path(sys.argv[1]), sys.argv[2]
    log = (root / "editor.log").read_text(encoding="utf-8", errors="replace")
    if "--beams" in sys.argv:
        beams(log, mode)
    else:
        views(root, log)
    check_renderer(log, mode)
    print(f"{mode} passed broken cloud checks")

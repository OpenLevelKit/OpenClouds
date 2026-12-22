"""Test recorded GPU transmission and scattering orientation with calibrated targets."""
from math import atan, degrees, exp, pi, radians, sin, sqrt, tan
from pathlib import Path
from statistics import mean
import sys

from check_capture import check_renderer, require

RANGES = (2, 12, 36, 75, 160, 336.36292, 670)
FAR_RANGES = (2500, 4000, 7000, 10000, 14000, 20000, 30000)
FOG = 1.5 * 0.038 / 6.4
MARINE = 1.5 * (85.5 / 377) * (2 * (390 - 193) / 377 / 0.97) / 9.2


def frame(folder, name):
    from PIL import Image
    with Image.open(folder / f"{name}.png") as im:
        require(im.size == (1920, 1080), "Requires 1920x1080")
        return im.convert("RGB")


def panels(folder, name):
    # ShowFlag.Tonemapper=0 writes display gamma. Read a small patch at
    # eye height, centred on the prescribed ray instead of averaging the panel.
    image = frame(folder, name)
    result = []
    for k in range(len(RANGES)):
        x = round((0.08 + 0.14 * k) * image.width)
        y = image.height // 2
        result.append(mean((image.getpixel((i, j))[1] / 255) ** 2.2
                           for i in range(x - 8, x + 8) for j in range(y - 4, y + 4)))
    return result


def contrast(folder, name):
    off, on = (panels(folder, name + str(k)) for k in range(2))
    return [b - a for a, b in zip(off, on)]


def halo(folder, name):
    # Avoid both the sun disc and the near forward spike. Average an annulus
    # spanning 10 to 18 degrees from the centre of the sun.
    image = frame(folder, name)
    focal = image.width / (2 * tan(radians(41)))
    lo, hi = [(focal * tan(radians(a))) ** 2 for a in (10, 18)]
    return mean(image.getpixel((960 + i, 540 + j))[1] for i in range(-360, 360, 4)
                for j in range(-360, 360, 4) if lo <= (i + .5) ** 2 + (j + .5) ** 2 < hi)


def bank_reference(i, r, slant):
    # Independent midpoint integration through a 120 m radius bank. The
    # off-centre panels have different downward slopes despite fixed pitch.
    q = (i-3)*.28*tan(radians(41))
    vz = -sin(radians(22))/sqrt(1+q*q) if slant else 0
    integral = 0
    for k in range(2000):
        t = (k+.5)*r/2000
        z = (88 if slant else 2)+vz*t
        h = max(0, min(1, (z-24)/96))
        integral += max(0, 1-t*t*(1-vz*vz)/120**2)**2 * (1-h*h*(3-2*h))
    return exp(-FOG*r*integral/2000)


def distant_contrast(folder, name):
    off, on = (frame(folder, name + str(k)) for k in range(2))
    return target_rows(off, on, name)


def target_rows(off, on, name, first_panel=0, crop_left=0):
    # Look along each of 64 adjacent rows. Averaging rows together can
    # hide a bright or dark band next to the horizon.
    for panel in range(first_panel, len(FAR_RANGES)):
        x = round((0.08 + 0.14 * panel) * 1920) - crop_left
        bounds = (x - 16, on.height // 2 - 32, x + 16, on.height // 2 + 32)
        a, b = (im.crop(bounds).getchannel("G") for im in (off, on))
        require(max(a.getextrema()[1], b.getextrema()[1]) < 255, f"{name} target clipped")
        for row in range(64):
            yield mean((b.getpixel((i, row)) / 255) ** 2.2 - (a.getpixel((i, row)) / 255) ** 2.2
                       for i in range(32))


def distant_reference(name, panel, row):
    # A 1.5 degree horizontal field resolves long paths just above and
    # below the horizon. Integrate density at 512 midpoints along the ray,
    # independently of the closed forms in C++ and HLSL.
    gap, width, peak = {"Shelf": (4, 1600, .25), "Cap": (.2, 45, .4)}[name]
    distance = FAR_RANGES[panel]
    half = tan(radians(.75))
    forward = distance / sqrt(1 + ((panel - 3) * .28 * half) ** 2)
    rise = (31.5 - row) * forward * half / 960
    values = (min(1, max(0, (gap - rise * (i + .5) / 512) / width)) for i in range(512))
    average = sum(u * u * (3 - 2 * u) for u in values) / 512
    return exp(-peak * average * sqrt(distance * distance + rise * rise))


def check_distant(folder, mode):
    clear = list(distant_contrast(folder, "Long"))
    require(min(clear) > .3 and max(clear) < .96, "Long targets outside usable range")
    # The engine volume has its own tracing grid. Only the projected
    # marine layer uses the interval integral tested by the thin cap.
    outside = []
    for name in (("Shelf",) if mode == "Volume" else ("Shelf", "Cap")):
        errors = [abs(value / clear[i] - distant_reference(name, i // 64, i % 64))
                  for i, value in enumerate(distant_contrast(folder, name))]
        worst = errors.index(max(errors))
        print(f"{name}  {len(errors)} rows, max error {max(errors):.4f} at "
              f"{FAR_RANGES[worst // 64]} m row {worst % 64 - 32:+}")
        if max(errors) >= .02:
            outside.append(name)
    require(not outside, f"{', '.join(outside)} transmission deviates near the horizon")


def check_sun(folder):
    # A 4 degree view of the drawn disc, four stops down. Find its half-power edge.
    light = [(v / 255) ** 2.2 for v in frame(folder, "Sun").getchannel("G").getdata()]
    peak = max(light)
    glow = light[540*1920 + 960 + 300]  # 0.63 degrees from the centre.
    require(peak > .2 and glow < .3 * peak, "No sun in a clear sky")
    white = [i for i, v in enumerate(light) if v > .5 * peak]
    size = 2 * degrees(atan(sqrt(len(white) / pi) * tan(radians(2)) / 960))
    x, y = (mean(v) for v in ([i % 1920 for i in white], [i // 1920 for i in white]))
    print(f"Sun diameter {size:.3f} degrees at {x:.0f}, {y:.0f}")
    require(abs(size - .533) < .02 and abs(x - 959.5) < 3 and abs(y - 539.5) < 3, "Wrong size or place for the sun")


def check(folder, mode):
    check_renderer((folder / "editor.log").read_text(encoding="utf8", errors="replace"), mode)
    clear = contrast(folder, "Clear")
    require(min(clear) > .1 and max(clear) < .96, "Clear targets outside usable range")
    errors = []
    for name, beta in (("Fog", FOG), ("Above", 0), ("Marine", MARINE), ("Bank", None), ("Slant", None)):
        actual = [v / ref for v, ref in zip(contrast(folder, name), clear)]
        expected = [exp(-beta*r) if beta is not None else bank_reference(i, r, name=="Slant")
                    for i, r in enumerate(RANGES)]
        error = max(abs(y - x) for x, y in zip(expected, actual))
        print(f"{name}  " + " ".join(f"{v:.3f}" for v in actual) + f"  max error {error:.3f}")
        errors.append(error)
    check_distant(folder, mode)
    check_sun(folder)
    if mode == "Volume":
        a, b, c = [halo(folder, key) for key in ("Positive", "Isotropic", "Negative")]
        print(f"Sun halo, positive {a:.1f}, isotropic {b:.1f}, negative {c:.1f}")
        require(a > b + 5 and b > c + 1, "Unexpected phase convention or clipped sun halo")
    require(max(errors) < 0.02, "Target transmission deviates from Beer-Lambert")
    print(f"{mode} optical checks passed")


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2])

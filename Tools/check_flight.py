"""Test near geometry, visibility, playback and reference readings on the flight path."""
from math import cos, exp, log, pi
from pathlib import Path
import re
import sys

from PIL import Image, ImageChops, ImageStat

from check_capture import require, check_renderer
from check_light import verify_lumen, verify_night

STILLS = ("FlightHUD AboveDeck WithoutWing AboveSunset AboveNight Skimming Crest Inversion InCloud "
          "InCloudClearView LowerCloud BelowDeck LowFog Return Breakout Ascending FogGround FogOff "
          "BankBehind BankCross BankAhead FlatDeck FlatBreakout "
          "PallasStart PallasMiddle PallasGap PallasEnd PallasHUD BankHUD").split()


def read_samples(text, sequence=False, lap=False):
    rows = re.findall(r"FlightSample (\w+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)", text)
    expected = [f"Flight{i:03d}" for i in range(777 if lap else 361)] if sequence else STILLS
    require([row[0] for row in rows] == expected, "Incomplete flight")
    readings = []
    for i, (name, time, z, liquid, mor) in enumerate(rows):
        t, height, lwc, distance = map(float, (time, z, liquid, mor))
        ground = name.startswith(("Bank", "Fog", "Pallas"))
        if sequence:
            exact_time = i/4 if lap else 143 + 49*i/360
            require(abs(t - exact_time) < .0006, "Out-of-order flight sample")
            t = exact_time
        altitude = 22 if ground else 460 + 390*cos(2*pi*t/192)
        require(abs(altitude-height) < .009, f"Altitude at {name}")
        h = (altitude-193)/377
        x = min(1, max(0, (h - .97)/.03))
        mass = 85.5/377*2*min(max(0, h/.97), 1-x*x*(3-2*x))
        u = min(1, max(0, (altitude/120-.2)/.8))
        fog = .038*(1-u*u*(3-2*u)) if name in ("LowFog", "FogGround") else 0
        if name.startswith("Bank"):
            fog = .095*max(0, 1-((450-.6*t)/260)**2)**2
        if name.startswith("Pallas"):
            # At 25:30 the extinction falls halfway between two observations.
            observed = {0: 90, 900: 200, 1530: 2/(1/470 + 1/670), 1800: 860}
            fog = log(20)*6.4/(1.5*observed[t])
        beta = 1.5*(mass/9.2+fog/6.4)
        require(abs(mass+fog-lwc) < .00008, f"Liquid content at {name}")
        require(abs((log(20)/beta if beta else 0)-distance) < max(.05, distance*.002), f"Range at {name}")
        readings.append((name, t, height, lwc, distance))
    return readings


def check_beams(text, readings):
    """Compare all three runway segments to an independent horizontal integral."""
    rows = re.findall(r"RunwaySample (\w+) ([\d.]+) ([01]) ([\d.]+)", text)
    targets = (100, 200, 400)
    airfield = [(name, t, mor) for name, t, _, _, mor in readings if name.startswith(("Bank", "Fog", "Pallas"))]
    expected = [(name, d) for name, _, _ in airfield for d in targets]
    require([(n, float(d)) for n, d, _, _ in rows] == expected, "Missing or reordered runway targets")

    def integrated_bank(x):
        u = min(1, max(-1, x/260))
        return 260*(u-2*u**3/3+u**5/5)

    for i, (name, t, mor) in enumerate(airfield):
        for j, d in enumerate(targets):
            _, _, valid, fraction = rows[i*len(targets)+j]
            if name.startswith("Bank"):
                start = 450-.6*t
                path = integrated_bank(start+d)-integrated_bank(start)
                tau = path*1.5*.095/6.4
            else:
                tau = d*log(20)/mor if mor else 0
            require(valid == "1" and abs(float(fraction)-exp(-tau)) < 2.e-6, f"Beam at {name} {d} m")
    print(f"Validated {len(rows)} runway beams including a bank ahead of a clear observer")


def check_beam_hud(folder):
    # The three readouts must fit before the pause label on a 1080p HUD.
    for name in ("BankHUD", "PallasHUD"):
        with Image.open(folder / (name+".png")) as frame:
            row = frame.convert("L").crop((0, 914, 1920, 950))
        for left in (973, 1148, 1323):
            require(row.crop((left, 0, left+72, 36)).getextrema()[1] > 100, "Blank beam field")
        for gap in (1050, 1225, 1404):
            require(row.crop((gap, 0, gap+12, 36)).getextrema()[1] < 70, "Beam spacing or clock overlap")


def image(folder, name):
    with Image.open(folder / (name+".png")) as im:
        require(im.size == (1920, 1080), f"Resolution at {name}")
        return im.convert("RGB").resize((640, 360), Image.Resampling.LANCZOS)


def change(a, b):
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean)/3


def check_transition(folder, text):
    earth = "CloudLab lighting earth" in text
    # Watch every frame until the ordinary still. Late frames distinguish
    # an exposure error from stale lighting that eventually recovers.
    probes = [f"NightProbe{i:03d}" for i in range(1,65)]
    probes.extend(["AboveNight", "NightProbe128", "NightProbe256", "NightProbe512"])
    wing, scene, white = [], [], []
    for name in probes:
        with Image.open(folder / (name+".png")) as im:
            require(im.size == (1920,1080), "Night probe size")
            level = im.convert("L")
            scene.append(ImageStat.Stat(level).mean[0])
            wing.append(ImageStat.Stat(level.crop((1400,835,1630,933))).mean[0])
            white.append(sum(level.histogram()[240:])/(1920*1080))
    print(f"Night wing {wing[0]:.1f} to {wing[64]:.1f}, settled {wing[-1]:.1f}, "
          f"peak white area {100*max(white):.3f}%")
    verify_night(earth, wing, scene, white)
    switches = re.findall(r"FlightSwap (\w+) ([01] [01] [01] [01] [01])", text)
    require(switches == [("SwapLow","0 0 0 0 0"),("SwapBack","1 1 1 1 1" if earth else "1 0 0 0 0")],
            "Renderer or exposure overrides did not switch")
    before = image(folder,"AboveDeck")
    low = image(folder,"SwapLow")
    back = image(folder,"SwapBack")
    require(40 < ImageStat.Stat(low.convert("L")).mean[0] < 242, "Projection exposure after V")
    require(change(before, low)>6 and change(before, back)<10, "Failed to restore flight view")


def check(folder, mode, sequence, lap=False, lumen=False):
    log_text = (folder / "editor.log").read_text(encoding="utf-8", errors="replace")
    check_renderer(log_text, mode)
    if lumen:
        verify_lumen(log_text)
        check_transition(folder, log_text)
    samples = read_samples(log_text, sequence, lap)
    if sequence:
        previous = None
        transitions = []
        for name, *_ in samples:
            view = image(folder, name)
            if previous is not None:
                transitions.append(change(view, previous))
            previous = view
        worst = transitions.index(max(transitions)) + 1
        print(f"Peak frame change {max(transitions):.3f}/255 at t={samples[worst][1]:.3f}s")
        require(max(transitions) < 35, "Unexpected flash or cut during flight")
        if lap:
            # The wind advances as the route wraps, so compare adjacent frames
            # across the seam instead of requiring identical cloud textures.
            seam = max(transitions[764:772])
            print(f"Peak change around the end of the lap {seam:.3f}/255")
            require(seam < 12, "Visible discontinuity when the camera returns")
            views = [image(folder, samples[i][0]) for i in (0, 214, 384, 554, 768)]
            for a, b in zip(views, views[1:]):
                require(change(a,b) > 10, "Missing descent, lower leg or climb")
        else:
            require(change(previous, image(folder, samples[0][0])) > 10, "No visible breakout")
    else:
        check_beams(log_text, samples)
        check_beam_hud(folder)
        views = {name: image(folder, name) for name in STILLS}
        for a, b, minimum in [
            ("PallasHUD", "PallasStart", 6), ("FlightHUD", "AboveDeck", 6), ("AboveDeck", "WithoutWing", 1),
            ("InCloud", "InCloudClearView", 1), ("AboveDeck", "AboveSunset", 4),
            ("BelowDeck", "LowFog", 2), ("FogGround", "FogOff", 10),
            ("InCloud", "BelowDeck", 6), ("InCloud", "AboveDeck", 6),
            ("BankBehind", "BankCross", 16), ("BankCross", "BankAhead", 6),
            ("AboveDeck", "FlatDeck", 5), ("Breakout", "FlatBreakout", 6),
            ("PallasStart", "PallasMiddle", 4), ("PallasMiddle", "PallasEnd", 8)
        ]:
            delta = change(views[a], views[b])
            print(f"{a} to {b} difference {delta:.2f}/255")
            require(delta > minimum, f"Compare {a} and {b}")
        def level(key):
            return ImageStat.Stat(views[key].convert("L")).mean[0]
        require(1 < level("AboveNight") < .7*level("AboveDeck"), "Night exposure")
        # Close threshold paint should remain visible when the mountains
        # have vanished. A full-screen wash or unclipped shell fails here.
        def spread(key, y0, y1):
            return ImageStat.Stat(views[key].convert("L").crop((0,y0,640,y1))).stddev[0]
        require(spread("FogGround",280,355) > 26, "Lost foreground threshold")
        require(spread("FogGround",60,125) < .6*spread("FogOff",60,125), "Missing fog at distance")
        require(35 < level("AboveDeck") < 238, "Flight exposure")
        require(35 < level("InCloud") < 245, "Clipped cloud interior")
    print(f"{mode} passed {len(samples)} flight views, camera readings and visibility checks")


if __name__ == "__main__":
    full_lap = "--lap" in sys.argv[3:]
    check(Path(sys.argv[1]), sys.argv[2], full_lap or "--sequence" in sys.argv[3:], full_lap, "--lumen" in sys.argv[3:])

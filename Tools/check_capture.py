"""Compare fixed views of the actual renderer. No device-specific reference images."""
import argparse
import json
from pathlib import Path
import re

VIEWS = ("Controls Clear Cumulus Drift Growth Tower Rain Shelter Anvil Passing Sunset Night "
         "Moon Cirrus Cirrocumulus Cirrostratus Altocumulus Altostratus Nimbostratus "
         "Stratocumulus Stratus Cumulonimbus").split()


def require(ok, why):
    if not ok:
        raise ValueError(why)


def check_renderer(text, mode):
    renderer = "volume" if mode == "Volume" else "projection"
    require(f"CloudLab renderer {renderer}" in text, "Unexpected renderer")
    require(not re.search(r"Error:|Fatal:|Failed to compile|Ensure condition failed|using a stub", text),
            "Check engine log for render or validation errors")


def check(folder, text, mode):
    from PIL import Image, ImageChops, ImageStat
    check_renderer(text, mode)
    states = re.findall(r"CloudLab (\w+) ([0-9.]+) hours ([0-9.]+) mm/hour", text)
    require([name for name, *_ in states] == VIEWS, "Missing or incorrect camera sequence")
    expected = {"Rain": 36, "Nimbostratus": 7}
    for name, hour, rate in states:
        require(float(rate) == expected.get(name, 0) and 0 <= float(hour) < 24, f"Weather in {name}")
    images = {}
    for name in VIEWS:
        with Image.open(folder / (name+".png")) as im:
            require(im.size == (1920, 1080), f"Resolution of {name}")
            images[name] = im.convert("RGB").resize((960, 540), Image.Resampling.LANCZOS)

    def luma(name):
        return ImageStat.Stat(images[name].convert("L").crop((0, 0, 960, 325))).mean[0]

    def difference(a, b, minimum, rect=(0, 0, 960, 325)):
        delta = ImageChops.difference(images[a].crop(rect), images[b].crop(rect))
        value = sum(ImageStat.Stat(delta).mean)/3
        print(f"{a} vs {b}   mean channel change {value:.2f}")
        require(value > minimum, f"Check {a} against {b}")
        return delta

    require(2 < luma("Night") < luma("Cumulus")*.60, "Night exposure")
    require(65 < luma("Cumulus") < 245, "Day exposure")
    for name in VIEWS[VIEWS.index("Cirrus"):]:
        require(8 < luma(name) < 250, f"Exposure in {name}")
        difference(name, "Clear", 1)
    difference("Cumulus","Clear",6)
    difference("Cumulus","Drift",3)
    difference("Growth","Tower",3,(255,50,705,310))
    difference("Anvil","Tower",3,(255,50,705,310))
    difference("Sunset","Cumulus",15)
    difference("Night","Moon",.4)
    difference("Controls","Cumulus",16,(0,450,960,540))
    rain = difference("Rain","Shelter",.07,(0,0,960,540))
    require(sum(rain.convert("L").histogram()[18:]) > 80, "No visible rain streaks")
    difference("Rain","Passing",6)
    print(f"{mode} passed {len(VIEWS)} fixed views at 1920 x 1080")


def readings(text):
    """Validate the fixed StormFront sequence. Return only numeric samples in capture order."""
    rows = re.findall(r"CloudSample (\d+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)(?=\s|$)", text)
    require(len(rows) == 241, "Expected 241 storm samples")
    samples = []
    for i, (index, seconds, low, high, rain) in enumerate(rows):
        require(int(index) == i and float(seconds) == i * 7.5, "Out-of-order storm sample")
        base, top, rate = float(low), float(high), float(rain)
        require(0.74 <= base <= 1.26 and 2.81 <= top <= 12.24 and 0 <= rate <= 36,
                "Unexpected layer or gauge value")
        if samples:
            change = rate - samples[-1][2]
            require(0 <= change <= 2 if i <= 132 else -2 <= change <= 0, "Discontinuous rain curve")
        samples.append([base, top, rate])
    require(samples[0] == samples[-1] == [1.26, 2.81, 0], "Missing dry boundaries")
    require(samples[132] == [0.74, 12.24, 36], "Missing storm centre")
    return samples


def check_sequence(folder, text, mode):
    from PIL import Image, ImageChops, ImageStat
    check_renderer(text, mode)
    data = readings(text)
    previous = first = None
    changes = []
    for index in range(len(data)):
        with Image.open(folder / f"Storm{index:03d}.png") as im:
            require(im.size == (1920, 1080), f"Sequence size at {index}")
            frame = im.convert("L").resize((320, 180))
        mean = ImageStat.Stat(frame)
        require(20 < mean.mean[0] < 251 and mean.stddev[0] > 4, f"Check exposure at {index}")
        if previous is not None:
            delta = ImageStat.Stat(ImageChops.difference(frame, previous)).mean[0]
            require(0 < delta < 18, f"Missing motion or abrupt cut at {index}")
            changes.append(delta)
        else:
            first = frame
        if index == 132:
            require(ImageStat.Stat(ImageChops.difference(frame, first)).mean[0] > 2, "Missing tower")
        previous = frame
    with (folder / "sequence.json").open("w", encoding="utf-8", newline="\n") as file:
        json.dump({"stepSeconds": 7.5, "samples": data}, file, separators=(",", ":"))
        file.write("\n")
    print(f"{mode} passed {len(data)} storm frames, maximum adjacent luma change {max(changes):.3f}/255")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("mode", choices=("Volume", "Projection", "MobilePreview"))
    parser.add_argument("--sequence", action="store_true")
    args = parser.parse_args()
    verify = check_sequence if args.sequence else check
    verify(args.folder, (args.folder/"editor.log").read_text(encoding="utf-8-sig", errors="replace"), args.mode)

"""Estimate incident lux from linear HDR readings of an 18 percent neutral diffuse card."""
from math import pi, radians, sin
from pathlib import Path
import re
import sys

from check_capture import check_renderer, require

# Solar elevations are exact for the forecast's equator / equinox test.
ELEVATIONS = dict(BareSun=90, BareMoon=90, Zenith=90, High=60, Mid=30, Low=7.5,
                  Deck=90, Moon=90, Repeat=90)


def validate(text):
    captures = re.findall(r"LightSample (\w+) ([\d.]+) ([\d.]+) ([\d.]+)", text)
    require([row[0] for row in captures] == list(ELEVATIONS), "Incomplete HDR measurement")
    beam, total, clear = {}, {}, {}
    for name, direct, sky, scale in captures:
        beam[name], total[name] = pi*float(direct)/.18, pi*float(sky)/.18
        require(float(scale) == 1 if name.startswith("Bare") else float(scale) > 1, "Atmospheric reference")
        source = .26 if name.endswith("Moon") else 120000
        clear[name] = source*sin(radians(ELEVATIONS[name]))/float(scale)
        print(f"{name:8} {beam[name]:.4f} direct, {total[name]:.4f} with sky, "
              f"{clear[name]:.4f} expected clear direct (lux estimate)")
    for name in ELEVATIONS:
        if name != "Deck":
            require(abs(beam[name]/clear[name]-1) < .04, f"{name} direct light")
    require(beam["BareSun"] > beam["Zenith"] > beam["High"] > beam["Mid"] > beam["Low"] > 0, "Sun elevation")
    require(beam["BareMoon"] > beam["Moon"] > 0, "Moon attenuation")
    require(beam["Zenith"] < total["Zenith"] < 180000, "Missing or clipped sky")
    require(0 <= beam["Deck"] < .05*beam["Zenith"], "Missing cloud shadow")
    require(beam["Deck"] < total["Deck"] < total["Zenith"], "Cloud transmission")
    for signal in (beam, total):
        require(abs(signal["Repeat"]/signal["Zenith"]-1) < .02, "Lighting did not recover after midnight")
    print("HDR meter passed")


if __name__ == "__main__":
    log = (Path(sys.argv[1]) / "editor.log").read_text(encoding="utf-8", errors="replace")
    check_renderer(log, sys.argv[2])
    validate(log)

"""Estimate incident lux from linear HDR readings of an 18 percent neutral diffuse card."""
from math import pi, radians, sin
from pathlib import Path
import re
import sys

from check_capture import check_renderer, require

# Solar elevations are exact for the forecast's equator / equinox test.
ELEVATIONS = dict(BareSun=90, BareMoon=90, Zenith=90, High=60, Mid=30, Low=7.5,
                  Deck=90, Moon=90, Repeat=90)


def verify_night(earth, wing, scene, white):
    require(len(wing) == len(scene) == len(white) == 68, "Night history is incomplete")
    require(min(scene) > 1 and max(scene) < min(105, scene[-1]+25) and max(white) < .01, "Cloud flash at night")
    require(max(wing)<160 and abs(wing[64]-wing[-1]) < 12, "Stale daylight on the wing")
    if earth:
        require(min(wing)>10 and max(abs(x-wing[-1]) for x in wing)<32, "HDR cut on the wing")


def verify_lumen(text):
    # Reject configuration echoes, detached profile dumps and silent fallbacks.
    profiles = re.findall(r"FlightProfile (\w+)", text)
    require(profiles == ["AboveDeck", "FogGround"], "Missing Lumen profiles")
    require("r.GenerateMeshDistanceFields:1" in text and 'r.Lumen.HardwareRayTracing = "0"' in text,
            "Expected software tracing conditions")
    for view in profiles:
        part = text.split("FlightProfile " + view)[1]
        part, end, _ = part.partition("FlightSample " + view)
        require(end and "FlightProfile " not in part, "Profile and camera do not match")
        rows = [line for line in part.splitlines() if "LogRHI: Display:" in line and " ms " in line]
        required = ["LumenSceneLighting", "LumenScreenProbeGather", "LumenReflections", "TraceVoxels",
                    "DiffuseIndirectComposite(DiffuseIndirect=ScreenProbeGather) 1920x1080"]
        if view == "AboveDeck":
            required += ["VolumetricCloud", "VolumetricCloudShadow"]
        for event in required:
            require(any(re.search(r"\b"+re.escape(event)+r"\b", line) for line in rows),
                    f"{view} missing GPU pass {event}")
    print("Lumen GI and reflections ran at the cloud deck and runway at full screen percentage")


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

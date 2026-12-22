"""Profile repeatable weather scenes and paired shelter views. Keep raw CSVs private."""
import csv
import json
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import uuid

METRICS = ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")
csv.field_size_limit(8 * 1024 * 1024)


def summarize(path, token):
    with path.open(encoding="utf-8-sig", errors="replace") as file:
        rows = list(csv.reader(file))
    if not any(token in field for field in rows[-1]):
        raise ValueError("Capture belongs to a different run")
    header = next(row for row in reversed(rows) if "FrameTime" in row)
    if rows[0] != header[:len(rows[0])]:
        raise ValueError("Unexpected counter order")
    indices = [header.index(metric) for metric in METRICS]
    frames = []
    for row in rows[1:]:
        if len(row) <= max(indices):
            continue
        try:
            values = [float(row[index]) for index in indices]
        except ValueError:
            continue
        if values[0] > 0:
            frames.append(values)
    if len(frames) < 680:
        raise ValueError("Incomplete 720-frame capture")
    frame, game, render, gpu = zip(*frames[-480:])
    median = statistics.median
    if not all(math.isfinite(x) for row in frames[-480:] for x in row) or median(gpu) <= 0:
        raise ValueError("GPU clock unavailable")
    return median(frame), sorted(frame)[455], median(game), median(render), median(gpu), statistics.fmean(frame)


MODES = ("Projection", "Economy", "Balanced", "High")


def schedule(scenes, modes, pair):
    # Reverse scene order each pass and rotate mode order within a scene.
    # With four passes each mode occupies every position for every scene.
    for scene in scenes if pair % 2 == 0 else reversed(scenes):
        start = (scenes.index(scene) + pair) % len(modes)
        for mode in modes[start:] + modes[:start]:
            yield mode, scene


def variants(choice, suite):
    if suite in ("flight", "lighting"):
        if choice not in MODES:
            raise ValueError("Select a single quality tier")
        profiles = json.loads(Path(__file__).with_name("flight_profiles.json").read_text(encoding="utf-8"))
        if suite == "lighting":
            if choice == "Projection":
                raise ValueError("Lighting comparison requires native clouds")
            flags = ["-CloudEarth", profiles["DistanceFields"]]
            return {choice+label: (choice, [*flags, "-ExecCmds=" + profiles["Near"] + "," + settings])
                    for label, settings in profiles["Lighting"].items()}
        if choice == "Projection":
            return {"Projection"+level: (level, ["-CloudProjection"]) for level in MODES[1:]}
        return {choice: (choice, []), **{
            choice+label: (choice, ["-ExecCmds=" + profiles[label]]) for label in ("Near", "CloseUp")
        }}
    return {name: (name, []) for name in (MODES if choice == "Compare" else (choice,))}


def check_commands(text, extra):
    for arg in extra:
        if not arg.startswith("-ExecCmds="):
            continue
        for command in arg.removeprefix("-ExecCmds=").split(","):
            key, value = command.split()
            if f'{key} = "{value}"' not in text:
                raise ValueError("Flight sampling settings were not applied")


def check_compiled(text):
    counts = re.findall(r"Sky study compiling (\d+) at frame (\d+)", text)
    if [frame for _, frame in counts] != ["230", "700"] or any(count != "0" for count, _ in counts):
        raise ValueError("Shaders were still compiling during the measured frames")


def profile(editor, project, choice, pairs, suite):
    folder = project.parent / "Saved/Profiling"
    # Installed engines may place CSVs in the per-user engine folder.
    roots = {(folder / "CSV").resolve(),
             (Path(os.environ["LOCALAPPDATA"]) / "UnrealEngine/5.9/Saved/Profiling/CSV").resolve()}
    # A fixed clock for density and lighting, moving streaks for the rain pair.
    options = {"clear":["-CloudClear"], "cumulus":[], "rain":["-CloudRain"],
               "shelter":["-CloudRain","-CloudShelter"], "tower":["-CloudTower"]}
    if suite == "liquid":
        options = {"above":["-CloudFlight"], "inside":["-CloudInterior"],
                   "fog":["-CloudFog"], "bank":["-CloudFog","-CloudBank"]}
    if suite == "broken":
        deck = ["-CloudSheet", "-CloudDeck"]
        options = {"sheet":["-CloudSheet"], "deck":deck, "nohaze":[*deck, "-CloudNoHaze"],
                   "nobeams":[*deck, "-CloudNoHaze", "-CloudNoBeams"]}
    if suite in ("flight", "lighting"):
        options = {"above":["-CloudFlight"], "crest":["-CloudCrest"], "inside":["-CloudInterior"]}
    settings = variants(choice, suite)
    modes = tuple(settings)
    runs = {(m, name): [] for m in modes for name in options}
    print(f"{choice} 1920x1080   frame p95 game render GPU mean-frame (ms)", flush=True)
    for pair in range(pairs):
        for mode, detail in schedule(tuple(options), modes, pair):
            quality, extra = settings[mode]
            flags = ["-d3d12", "-sm6", *extra]
            if quality != "Balanced":
                flags.append("-Cloud"+quality)
            key = uuid.uuid4().hex
            out = folder / "Clouds" / key
            out.mkdir(parents=True)
            log = out / "game.log"
            command = [editor, project, "-game", "-RenderOffscreen", "-windowed", "-ForceRes", "-ResX=1920",
                       "-ResY=1080", "-NoTextureStreaming", "-unattended", "-nosplash", "-nosound", "-NoP4",
                       "-NoCrashDialog", "-NoLiveCoding", "-CloudStudy", "-NoVSync",
                       "-csvCaptureFrames=720", "-ExitAfterCsvProfiling", f"-abslog={log}", *flags]
            command.extend(options[detail])
            with (out/"console.log").open("wb") as console:
                subprocess.run(command, stdout=console, stderr=subprocess.STDOUT, check=True, timeout=360)
            text = log.read_text(encoding="utf-8-sig", errors="replace")
            check_commands(text, extra)
            check_compiled(text)
            new = re.findall(r"Writing CSV to file\s*:\s*([^\r\n]+?\.csv)", text)
            row = re.search(r"Sky study 1920 x 1080 / (\d+) streak budget / ([0-9.]+) mm/h / ([0-9.]+) m / ([0-9.]+) g/m3", text)
            if len(new) != 1 or not row or re.search(r"Error:|Fatal:|Failed to compile Material|Ensure condition", text):
                raise ValueError("Check capture, resolution, material and weather")
            projected = "-CloudProjection" in flags
            expected = "projection" if projected else "volume"
            tier = "Balanced" if quality == "Projection" else quality
            budget = {"Economy":1024,"Balanced":4096,"High":8192}[tier]
            if projected:
                budget = min(2048, budget)
            light = "earth" if suite == "lighting" else "default"
            if (f"CloudLab renderer {expected}" not in text or int(row[1]) != budget
                    or f"CloudLab lighting {light} quality {MODES.index(tier)-1}" not in text
                    or (suite == "lighting" and "r.GenerateMeshDistanceFields:1" not in text)
                    or float(row[2]) != (36 if detail == "rain" else 0)):
                raise ValueError("Incorrect renderer, streak budget or rainfall")
            if suite == "broken":
                state = re.search(r"Broken study (\d) haze (\d+) shadows (\d)", text)
                expected = {"sheet":("0", "50000", "1"), "deck":("1", "50000", "1"),
                            "nohaze":("1", "0", "1"), "nobeams":("1", "0", "0")}
                if not state or state.groups() != expected[detail]:
                    raise ValueError("Incorrect broken deck")
            if suite in ("liquid", "flight", "lighting"):
                height, mass = map(float, row.group(3, 4))
                expected = {"above":(850, 0), "crest":(638.193, 0), "inside":(390.18, .2446), "fog":(22, .038), "bank":(22, .095)}
                z, q = expected[detail]
                if abs(height-z) > .02 or abs(mass-q) > .0002:
                    raise ValueError("Incorrect liquid column or camera")
            # Installed builds can log an engine-relative path. Only open
            # the exact basename in a known folder and verify the run ID.
            name = Path(new[0]).name
            files = [(root/name).resolve() for root in roots if (root/name).is_file()]
            if len(files) != 1 or files[0].parent not in roots:
                raise ValueError("Missing or ambiguous profiler output")
            result = summarize(files[0], key)
            runs[mode, detail].append(result)
            print(mode, detail, pair + 1, *(round(v, 3) for v in result), flush=True)
    for (mode, name), samples in runs.items():
        gpu = [sample[4] for sample in samples]
        print(mode, name, "median", *(round(statistics.median(group), 3) for group in zip(*samples)),
              "GPU range", round(min(gpu), 3), round(max(gpu), 3))


if __name__ == "__main__":
    editor, project, mode, pairs, *arg = sys.argv[1:]
    if arg and arg not in (["liquid"], ["flight"], ["lighting"], ["broken"], ["weather"]):
        raise ValueError("Expected liquid, flight, lighting, broken or weather")
    profile(Path(editor), Path(project), mode, int(pairs), arg[0] if arg else "weather")

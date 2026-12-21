"""Check CloudLab gameplay, renderer selection and serving integrity in a WebGPU browser."""
import argparse
from collections import deque
from contextlib import contextmanager
from pathlib import Path
import re
import runpy
import subprocess
import sys
from threading import Thread
import time
from urllib.parse import urlencode, urlsplit

class Failed(Exception):
    pass


def require(test, message):
    if not test:
        raise Failed(message)


def change(a, b, rect):
    from PIL import ImageChops, ImageStat

    delta = ImageChops.difference(a.crop(rect), b.crop(rect))
    return sum(ImageStat.Stat(delta).mean) / 3


@contextmanager
def address(args):
    if args.url:
        url = urlsplit(args.url)
        require((url.scheme == "https" or (url.scheme == "http" and url.hostname == "127.0.0.1"))
                and url.hostname and not (url.username or url.password or url.query or url.fragment)
                and url.path.endswith("/"), "Expected an HTTPS or loopback folder URL")
        yield args.url
        return
    require(args.engine and (args.stage / "index.html").is_file(), "Supply --engine and a packaged --stage")
    server = args.engine / "Engine/Platforms/Wasm/Build/Tools/web/serve.py"
    # Keep the server alive only for the test and let the OS choose the port.
    command = [sys.executable, str(server), "--root", str(args.stage), "--immutable",
               "--bind", "127.0.0.1", "--port", "0"]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as child:
        drain = None
        try:
            match = re.match(rb"serve: (http://127\.0\.0\.1:\d+/) ", child.stdout.readline())
            require(match, "Engine loopback server did not start")
            # Discard request logs while the server runs so the pipe never fills.
            drain = Thread(target=deque, args=(child.stdout, 0))
            drain.start()
            yield match[1].decode("ascii")
        finally:
            if child.poll() is None:
                child.terminate()
            if drain:
                drain.join(timeout=5)


def check_host(engine, base):
    """Run Epic's checks with a descriptive HTTP user agent, including all container hashes."""
    path = engine / "Engine/Platforms/Wasm/Build/Tools/deploy/webdoctor.py"
    require(path.is_file(), "UE 5.9 Wasm host checker not found")
    tool = runpy.run_path(str(path))
    # Cloudflare can return 1010 for the generic Python-urllib agent. This
    # opener belongs to webdoctor. Keep its address, TLS and redirect checks.
    agent = "OpenLevelKit-CloudLab (+https://github.com/OpenLevelKit/OpenClouds)"
    tool["OPENER"].addheaders = [("User-Agent", agent)]
    report = tool["doctor"](base, hash_containers=True)
    failed = [row["check"] for row in report["checks"] if not row["pass"]]
    for name in failed:
        print("Failed host check:", name)
    require(report["pass"] and report["checks"] and not failed, "WebAssembly host verification failed")
    print(f"Passed {len(report['checks'])} Unreal host checks")


VIEWS = {"cumulus": [], "tower": ["-CloudTower"], "rain": ["-CloudRain"],
         "sunset": ["-CloudSunset"], "night": ["-CloudNight"],
         "flight": ["-CloudFlight"], "fog": ["-CloudFog"]}
SKY = (100, 45, 1820, 550)
HILLS = (60, 565, 1860, 870)
PANEL = (15, 910, 1900, 1065)


def exercise(page, base, scene, tier, shots):
    from io import BytesIO
    from PIL import Image, ImageStat

    flags = VIEWS[scene]
    failures, tiers = [], set()

    def log(message):
        if match := re.search(r"WebGPU tier: (\w+)", message.text):
            tiers.add(match[1])
        if message.type == "error" or re.search(
                r"PAGE STOP|WebGPU (?:validation )?error|Fatal error:|Using a stub .* shader", message.text, re.I):
            failures.append("Browser or WebGPU error")

    page.on("console", log)
    page.on("pageerror", lambda _: failures.append("Page error"))
    page.on("response", lambda r: failures.append(f"HTTP {r.status}") if r.status >= 400 else None)
    page.add_init_script("""
        window.labEvents = {}
        for (const name of ['ue-ready', 'ue-first-canvas-frame']) {
          addEventListener(name, () => { window.labEvents[name] = performance.now() })
        }
    """)
    query = {"tier": tier, "scene": scene, "tab": "browser"}
    if scene == "cumulus":
        query["args"] = "-CloudRain"  # Attempt to change the scene through the disabled argument channel.
    page.goto(base + "?" + urlencode(query), wait_until="domcontentloaded", timeout=60000)
    require(page.evaluate("crossOriginIsolated && !!navigator.gpu"), "Missing isolation or WebGPU")
    page.wait_for_function("Object.keys(window.labEvents).length === 2", timeout=180000)
    page.locator("#cover").wait_for(state="hidden", timeout=30000)
    # Edge shows a temporary Chrome recommendation over the sky. Dismiss just
    # this hint before comparing frames, preserving all real engine warnings.
    hint = page.locator("#toast").filter(has_text="plays best in Chrome")
    if hint.is_visible():
        hint.locator("#toast-close").click()
        hint.wait_for(state="hidden", timeout=3000)
        page.locator("#canvas").focus()
    require(page.evaluate("window.ueExtraArgs") == flags, "Incorrect launcher flags")
    require(page.locator('meta[name="ue-query-args"]').get_attribute("content") == "off", "Unsafe arguments")
    require(tiers == {tier}, "Wrong tier or silent fallback")

    def frame():
        if failures:
            raise Failed(failures[0])
        image = Image.open(BytesIO(page.screenshot(timeout=15000))).convert("RGB")
        require(image.size == (page.viewport_size["width"], page.viewport_size["height"]), "Unexpected canvas size")
        return image

    def snapshot(label):
        image = frame()
        if shots:
            shots.mkdir(parents=True, exist_ok=True)
            image.save(shots / f"{label}-{tier}.png")
        return image

    def key(name):
        page.keyboard.press(name, delay=155)
        page.wait_for_timeout(380)

    def button(index):
        scale = page.viewport_size["width"] / 1600
        x = 30 + index * (1550 / 11) + 65
        page.mouse.click(round(x * scale), round(page.viewport_size["height"] - 40 * scale), delay=175)
        page.wait_for_timeout(420)

    def scrub(fraction):
        scale = page.viewport_size["width"] / 1600
        bottom = page.viewport_size["height"]
        page.mouse.move(round(881 * scale), round(bottom - 92 * scale))
        page.mouse.down()
        page.wait_for_timeout(160)
        page.mouse.move(round((263 + fraction * 1307) * scale), round(bottom - 92 * scale), steps=4)
        page.wait_for_timeout(310)
        page.mouse.up()
        page.wait_for_timeout(350)

    def brightness(image):
        return sum(ImageStat.Stat(image.crop(SKY)).mean)/3

    end = time.monotonic() + 25
    while min(ImageStat.Stat(frame().crop(PANEL)).stddev) < 15 and time.monotonic() < end:
        page.wait_for_timeout(250)
    page.wait_for_timeout(650)
    first = snapshot(scene)
    require(min(ImageStat.Stat(first.crop(PANEL)).stddev) > 15, "Missing controls")
    require(sum(ImageStat.Stat(first.crop(SKY)).stddev) > 5, "Flat sky")
    require(sum(ImageStat.Stat(first.crop(HILLS)).stddev) > 5, "Missing mountain range")
    if scene == "cumulus":
        require(brightness(first) > 70, "Missing daylight")
        button(1)
        require(change(first, snapshot("next"), SKY) > 3, "Next cloud did not change sky")
        key("ArrowLeft")
        button(4)
        dusk = snapshot("dusk")
        require(change(first, dusk, SKY) > 15, "Daylight did not change")
        button(4)
        require(brightness(snapshot("moonlight")) < brightness(first)*0.55, "Moonlight not darker")
        button(10)
        require(change(first, frame(), PANEL) > 15, "Cannot hide panel")
        key("h")
    elif scene == "flight":
        scrub(.02)
        overhead = snapshot("billows")
        button(3)
        flat = snapshot("flat-deck")
        require(change(overhead, flat, HILLS) > 4, "No difference in the reference deck")
        key("b")
        require(change(overhead, frame(), HILLS) < 2, "Billows did not return at the same pose")
        scrub(0.28)
        inside = snapshot("inside")
        require(change(first, inside, SKY) > 7, "No cloud entry")
        button(7)
        require(change(inside, snapshot("no-wing"), HILLS) > 2, "Cannot remove the wing")
        button(7)
        scrub(0.47)
        low = snapshot("below")
        button(9)
        require(change(low, snapshot("fog-on"), HILLS) > 16, "No valley fog")
        key("g")
        scrub(0.28)
        require(change(inside, snapshot("inside-repeat"), HILLS) < 2, "Flight did not replay")
        page.keyboard.down("ArrowUp")
        page.wait_for_timeout(2500)
        page.keyboard.up("ArrowUp")
        page.wait_for_timeout(450)
        require(change(inside, snapshot("held"), SKY) > 6, "Altitude override did not clear the layer")
        key("Home")
        require(change(inside, snapshot("resumed"), HILLS) < 2, "Route did not resume")
        button(8)
        require(change(inside, frame(), SKY) > 8, "Cannot land")
        key("f")
        require(change(inside, frame(), SKY) > 6, "Cannot return to flight")
    elif scene == "fog":
        button(9)
        clear = snapshot("fog-off")
        require(change(first, clear, HILLS) > 7, "No change when clearing the ground fog")
        key("g")
        require(change(first, frame(), HILLS) < 3, "Fog did not return")
        button(7)
        scrub(750/1800)
        centre = snapshot("bank")
        scrub(0)
        require(change(centre, snapshot("bank-clear"), HILLS) > 10, "Fog bank did not cross the runway")
        scrub(750/1800)
        require(change(centre, frame(), HILLS) < 1.5, "Moving fog did not replay")
        key("b")
        scrub(0)
        dense = snapshot("pallas-start")
        scrub(1)
        thin = snapshot("pallas-end")
        require(change(dense, thin, HILLS) > 12, "No observed clearing")
        require(change(dense, thin, (888, 914, 1410, 950)) > 1.5, "No change in runway beams")
        scrub(0)
        require(change(dense, frame(), HILLS) < 1.5, "Recorded range did not replay")
        button(3)
        require(change(first, frame(), HILLS) < 3, "Cannot reset observed fog")
    elif scene == "rain":
        button(6)
        stopped = snapshot("paused")
        page.wait_for_timeout(600)
        require(change(stopped, frame(), SKY) < 1.5, "Pause did not hold the sky")
        # The live view starts at 14x. Page startup and screenshot latency can
        # advance it many weather seconds before Pause lands. Use the same
        # slider pixel for both replay frames, independent of device speed.
        scrub(0.55)
        peak = snapshot("peak")
        button(7)
        shelter = snapshot("shelter")
        require(change(peak, shelter, SKY) > 0.01, "Shelter did not remove rain streaks")
        button(7)
        scrub(0.03)
        dry = snapshot("dry")
        require(change(peak, dry, SKY) > 7, "Scrubbing to growth did not lift the rain")
        scrub(0.55)
        replay_error = change(peak, snapshot("repeat"), SKY)
        require(replay_error < 1, f"Storm did not replay at the same time ({replay_error:.2f}/255)")
        scrub(0.99)
        require(change(peak, snapshot("clearing"), SKY) > 7, "Storm did not clear")
    elif scene == "tower":
        button(3)
        require(change(first, snapshot("under"), SKY) > 8, "The tower view did not return to ground")
        button(3)
        require(change(first, frame(), HILLS) < 25, "Did not return above the valley")
    elif scene == "night":
        require(brightness(first) < 87, "Night scene missing")
        key("n")
        require(brightness(frame()) > brightness(first)+35, "Night did not return to day")
    else:
        require(brightness(first) > 45, "Sunset scene missing")
        button(5)
        running = frame()
        page.wait_for_timeout(1750)
        require(change(running, snapshot("cycle"), SKY) > 2, "Solar clock did not move")
    require(not failures, "Browser or WebGPU error")
    print(f"PASS {tier} {scene} with interactive controls", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--stage", type=Path)
    source.add_argument("--url")
    parser.add_argument("--engine", type=Path)
    parser.add_argument("--host-only", action="store_true", help="Run UE Web Doctor and verify container hashes")
    parser.add_argument("--browser", choices=("chrome", "msedge"), default="chrome")
    parser.add_argument("--tier", nargs="+", choices=("forward", "deferred"), default=["forward", "deferred"])
    parser.add_argument("--scene", nargs="+", choices=VIEWS, default=list(VIEWS))
    parser.add_argument("--shots", type=Path)
    args = parser.parse_args()
    with address(args) as base:
        if args.host_only:
            require(args.engine and args.url, "Supply --engine and --url")
            check_host(args.engine, base)
            return 0
        from playwright.sync_api import sync_playwright
        failed = 0
        with sync_playwright() as api:
            browser = api.chromium.launch(channel=args.browser)
            for tier in args.tier:
                context = browser.new_context(viewport={"width": 1920, "height": 1080})
                for scene in args.scene:
                    page = context.new_page()
                    try:
                        exercise(page, base, scene, tier, args.shots)
                    except Exception as error:
                        failed += 1
                        reason = str(error) if isinstance(error, Failed) else type(error).__name__
                        print(f"FAIL {tier} {scene} / {reason}", flush=True)
                    finally:
                        page.close()
                context.close()
            browser.close()
        return int(bool(failed))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        sys.exit(str(error) if isinstance(error, Failed) else type(error).__name__)

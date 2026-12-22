"""Check the brightness of a native cloud from several sides against photon walks.

The default run needs only Python. It repeats Unreal's march for the constants in
OpenCloudsScattering.h over a range of step lengths. With --fit it searches for the
constants again, using only the rows in FIT. With --rebuild it computes the
reference again from Mie theory and Tests/radiance.cpp, and needs NumPy.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
import json
from math import ceil, cos, exp, expm1, log, pi, radians, sin, sqrt
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "Tests/radiance.json"
STEPS = (.15, .57, .9, 2.1, 3.1)  # Optical depth of one view step, High to Economy.
THIN_STEPS = (.15, .57, .9, 1.5, 2.1)  # The same for clouds drawn at a fraction of their depth.
CAPTURE = 7  # The live sky capture takes longer steps and loses some opacity.
FLOOR = .02  # Keeps near-black directions from dominating a ratio.
DEPTHS, SUNS = (.5, 1, 2, 4, 8, 12, 20, 40), (25, 45, 70)
FIT = {(sun, depth) for sun in (25, 45) for depth in (.5, 2, 8, 20)}
LIMIT = 1.85
NAMES = ("peak", "broad", "weight", "strength", "occlusion", "eccentricity", "backward")
OLD = dict(zip(NAMES, (-.58, .19, .25, .72, .34, .43, 0))) | {"thinning": 1, "storm": 1}


def lobes():
    text = (ROOT / "Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsScattering.h").read_text(encoding="utf-8")
    body = re.search(r"struct CloudLobes\s*\{(.*?)\};", text, re.S)[1]
    values = {key: float(value) for key, value in re.findall(r"(\w+) = ([-\d.]+)", body)}
    if set(values) != set(OLD):
        raise ValueError("Unexpected scattering constants")
    return values


def phase(g, cosine):
    return (1-g*g)/(4*pi*max(1.e-9, 1+g*g-2*g*cosine)**1.5)


@lru_cache(maxsize=None)
def places(sun, depth, polar, step, jitter):
    """View transmission and slant depth to the light at every sample of the march."""
    down, height = cos(radians(polar)), sin(radians(sun))
    path, result = depth/abs(down), []
    for j in range(jitter):
        for i in range(ceil(path/step)):
            t = (i+(j+.5)/jitter)*step
            if t < path:
                result.append((exp(-i*step)/jitter, (depth-t*down if down > 0 else -t*down)/height))
    return result


def march(case, step, c, corrected, jitter=8, drawn=False):
    """The loop in Unreal 5.9 VolumetricCloud.usf through a level, uniform slab.

    The named cloud types are drawn with a fraction of their real optical depth.
    For those, march the drawn depth and make repeated scattering fade faster.
    """
    sun, depth, scatter, polar = case[:4]
    ratio = c["thinning"] if drawn else 1
    depth, b = depth/ratio, c["occlusion"]*ratio
    direct = repeated = 0
    for view, above in places(sun, depth, polar, step, jitter):
        direct += view*exp(-above)
        repeated += view*exp(-b*above)
    first, excess = -expm1(-step), expm1(-b*step)/(b*expm1(-step))
    cosine = cos(radians(scatter))
    single = phase(c["peak"], cosine)*(1-c["weight"])+phase(c["broad"], cosine)*c["weight"]
    order = c["strength"]*exp(-c["backward"]*cosine)*((1-c["eccentricity"])/(4*pi)+c["eccentricity"]*single)
    total = first*(direct*single+excess*repeated*order)
    return total/excess if corrected else total


def errors(rows, step, c, corrected=True, drawn=False, thin=False):
    """Skip the glare within 5 degrees of the sun through thin cloud. No smooth lobe holds it."""
    return [log((march(row, step, c, corrected, drawn=drawn)+FLOOR)/(row[4]+FLOOR))
            for row in rows if (row[2] >= 5 or row[2] < 0 or row[1] >= 8) and (row[1] >= 4 or thin or not drawn)]


def factor(values):
    return exp(sqrt(sum(value*value for value in values)/len(values)))


def held_out(rows):
    return [row for row in rows if (row[0], row[1]) not in FIT]


def spread(rows, c, corrected=True, depth=8, drawn=False):
    """Largest ratio between step lengths, over every direction through a thick cloud."""
    depth *= c["thinning"] if drawn else 1
    worst = 1
    for row in rows:
        if row[1] >= depth and row[4] > FLOOR:
            values = [march(row, step, c, corrected, drawn=drawn) for step in (THIN_STEPS if drawn else STEPS)]
            worst = max(worst, max(values)/min(values))
    return worst


def fit(rows, start, rounds=260):
    """Nelder-Mead over the FIT rows at three step lengths."""
    rows = [row for row in rows if (row[0], row[1]) in FIT]
    low = (.9, .3, .5, .3, .02, 0, 0)
    high = (.99, .85, .99, 4, .5, 1, 1.5)

    def cost(point):
        edge = [min(max(value, a), b) for value, a, b in zip(point, low, high)]
        c = lobes() | dict(zip(NAMES, edge))
        total = sum(value*value for drawn in (False, True) for step in STEPS[1::2]
                    for value in errors(rows, step, c, drawn=drawn))
        return total+100*sum((value-e)**2 for value, e in zip(point, edge))

    simplex = [list(start)]
    for i, size in enumerate((.01, .05, .02, .2, .02, .1, .1)):
        simplex.append([value+(size if i == j else 0) for j, value in enumerate(start)])
    simplex = sorted((cost(point), point) for point in simplex)
    for _ in range(rounds):
        middle = [sum(column)/7 for column in zip(*(point for _, point in simplex[:-1]))]

        def move(scale):
            point = [m+scale*(m-w) for m, w in zip(middle, simplex[-1][1])]
            return cost(point), point

        trial = move(1)
        if trial[0] < simplex[0][0]:
            trial = min(trial, move(2))
        elif trial[0] >= simplex[-2][0]:
            trial = min(trial, move(.5), move(-.5))
        if trial[0] < simplex[-1][0]:
            simplex[-1] = trial
        else:
            best = simplex[0][1]
            shrunk = [[(a+b)/2 for a, b in zip(best, point)] for _, point in simplex[1:]]
            simplex[1:] = [(cost(point), point) for point in shrunk]
        simplex.sort()
    return simplex[0][1]


def droplets(radius=9.2, wave=.55, index=1.335, variance=.1, sizes=200):
    """Mie scattering per steradian for a gamma distribution of water spheres."""
    import numpy as np

    angle = np.concatenate([[0], np.geomspace(2e-4, .1, 220), np.linspace(.1, np.pi, 1200)[1:]])
    mu, total = np.cos(angle), np.zeros_like(angle)
    r = np.linspace(.15, 3.2, sizes)*radius
    number = r**((1-3*variance)/variance)*np.exp(-r/(radius*variance))
    for size, weight in zip(2*np.pi*r/wave, number/number.sum(), strict=True):
        orders = int(size+4*size**(1/3)+2)+1
        # The logarithmic derivative only settles from a start above index*size.
        inner = index*size
        start = max(orders, int(inner))+30
        log = np.zeros(start+1)
        for n in range(start, 0, -1):
            log[n-1] = n/inner-1/(log[n]+n/inner)
        psi0, psi1, chi0, chi1 = np.cos(size), np.sin(size), -np.sin(size), np.cos(size)
        pi0, pi1 = np.zeros_like(mu), np.ones_like(mu)
        s1, s2 = np.zeros_like(mu, complex), np.zeros_like(mu, complex)
        for n in range(1, orders+1):
            psi, chi = (2*n-1)/size*psi1-psi0, (2*n-1)/size*chi1-chi0
            wave0, wave1 = psi1-1j*chi1, psi-1j*chi
            t = log[n]/index+n/size
            a = (t*psi-psi1)/(t*wave1-wave0)
            t = log[n]*index+n/size
            b = (t*psi-psi1)/(t*wave1-wave0)
            tau, factor = n*mu*pi1-(n+1)*pi0, (2*n+1)/(n*(n+1))
            s1 += factor*(a*pi1+b*tau)
            s2 += factor*(a*tau+b*pi1)
            pi0, pi1 = pi1, ((2*n+1)*mu*pi1-(n+1)*pi0)/n
            psi0, psi1, chi0, chi1 = psi1, psi, chi1, chi
        total += weight*(abs(s1)**2+abs(s2)**2)
    return angle, total/(2*np.pi*np.trapezoid(total*np.sin(angle), angle))


def rebuild(program, photons, workers):
    angle, power = droplets()
    table = "\n".join(f"{a:.9g} {p:.9g}" for a, p in zip(angle, power, strict=True))
    cases = []
    for sun in SUNS:
        for depth in DEPTHS:
            # Positive angles turn towards the vertical, negative ones away from it.
            for scatter in (1.5, 5, 10, 20, 40, 90, -90, -140, 180):
                polar = (90-sun+(abs(scatter) if scatter < 0 else -scatter)+180) % 360-180
                if abs(cos(radians(polar))) >= .15:
                    cases.append((sun, depth, scatter, polar))

    def run(case):
        sun, depth, _, polar = case
        text = f"{len(angle)} {photons} 7\n{table}\n{depth} {sin(radians(sun))} {radians(polar)}\n"
        return float(subprocess.run([str(program.resolve(strict=True))], input=text, text=True,
                                    capture_output=True, check=True).stdout)

    with ThreadPoolExecutor(workers) as pool:
        values = list(pool.map(run, cases))
    return [[*case, round(value, 5)] for case, value in zip(cases, values, strict=True)]


def bias(rows, c, drawn):
    """Model over reference without the floor, by cloud depth and viewing side."""
    for name, side in (("near the sun", (1.5, 5, 10, 20)), ("across", (40, 90, -90)), ("away", (-140, 180))):
        line = []
        for low, high in ((.5, 1), (2, 4), (8, 12), (20, 40)):
            group = [log(march(row, .57, c, True, drawn=drawn)/row[4]) for row in rows
                     if row[2] in side and low <= row[1] <= high]
            line.append(f"depth {low}-{high}: {exp(sum(group)/len(group)):5.2f}")
        print(f"  {name:13}", "  ".join(line))


def check(rows):
    c, held = lobes(), held_out(rows)
    print(f"Typical error factor over held-out directions, with {FLOOR} of the sun added to both sides")
    failed = False
    for drawn, name in ((False, "full depth"), (True, f"drawn at 1/{c['thinning']:.0f} depth")):
        steps = THIN_STEPS if drawn else STEPS
        now = [factor(errors(held, step, c, drawn=drawn)) for step in steps]
        print("Step depth                        ", *(f"{step:6.2f}" for step in steps))
        tight, loose = spread(rows, c, drawn=drawn, depth=8), spread(rows, c, False, drawn=drawn, depth=8)
        print(f"{name:34}", *(f"{value:6.2f}" for value in now))
        if drawn:
            print(f"{'  including real depths below 4':34}",
                  *(f"{factor(errors(held, step, c, drawn=True, thin=True)):6.2f}" for step in steps))
        print(f"  range over all steps, drawn depth 8 and up: {tight:.2f}, without correction {loose:.2f}")
        bias(rows, c, drawn)
        failed |= max(now) > LIMIT or tight > 1.25 or loose < 1.5
    before = [factor(errors(held, step, OLD, False)) for step in STEPS]
    print(f"{'earlier constants, full depth':34}", *(f"{value:6.2f}" for value in before))
    print(f"Range down to depth 0.5: {spread(rows, c, True, .5):.2f}, without correction {spread(rows, c, False, .5):.2f}")
    face = (45, 20, 180, -135)
    coarse = march(face, CAPTURE, c, True)/march(face, STEPS[0], c, True)
    print(f"Sunlit face {march(face, .57, c, True):.3f}. In the sky capture, step depth {CAPTURE}: {coarse:.2f} of the view")
    if failed or coarse < .8 or min(before) < 3:
        raise ValueError("Cloud brightness depends on step length or misses the reference")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fit", action="store_true", help="Search for the constants again and print them")
    parser.add_argument("--rebuild", action="store_true", help="Trace the reference again and save it")
    parser.add_argument("--program", type=Path, default=ROOT / "build/radiance.exe")
    parser.add_argument("--photons", type=int, default=900_000)
    parser.add_argument("--workers", type=int, default=8)
    args = parser.parse_args()
    if args.rebuild:
        data = rebuild(args.program, args.photons, args.workers)
        TABLE.write_text("[\n"+",\n".join(json.dumps(row) for row in data)+"\n]\n", encoding="utf-8", newline="\n")
    table = json.loads(TABLE.read_text(encoding="utf-8"))
    if args.fit:
        found = fit(table, [lobes()[name] for name in NAMES])
        print("Fitted", *(f"{name} {value:.3f}" for name, value in zip(NAMES, found)))
        c = lobes() | dict(zip(NAMES, found))
        for drawn in (False, True):
            print("Error at each step", *(f"{factor(errors(held_out(table), step, c, drawn=drawn)):.2f}" for step in STEPS))
    check(table)

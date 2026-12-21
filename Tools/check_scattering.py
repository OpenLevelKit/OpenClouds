"""Offline single-scattering reference. See Docs/Optics.md for scope and units."""
from math import pi
from pathlib import Path
import argparse
import subprocess

import miepython as mie
import numpy as np
from scipy.optimize import least_squares

# Integrated fractions of total power, from the unresolved spike to backscatter.
ANGLES = np.array([0, 0.5, 1, 2, 3, 5, 8, 12, 18, 25, 35, 50, 70, 90, 110, 130, 145, 165, 180])
MU = np.cos(np.deg2rad(ANGLES))
RADII = [3, 4, 5, 6.4, 8, 9.2, 12, 16, 20, 25, 30]
# Midpoints excluded from the fit, with a different optical quadrature.
CHECK = [(a+b)/2 for a, b in zip(RADII, RADII[1:])]


def quadrature(radius, count, order):
    # Modified gamma number distribution with effective variance 0.10.
    # In units of the effective radius, n(t) is proportional to t^7 exp(-10t).
    # Weight by area t^2, then by Qsca for the scattering average.
    t = (np.arange(count) + 0.5) * 3.5 / count
    area = t**9 * np.exp(-10 * t)
    idx = 1.335
    size = 2*pi*t*radius / 0.55
    qext, qsca, _, mean_cos = mie.efficiencies_mx(idx, size)
    power = area*qsca
    asymmetry = np.average(mean_cos, weights=power)
    ext = np.average(qext, weights=area)
    # Gauss-Legendre quadrature in cos(theta). The 4pi convention has a
    # spherical average of one, so use half the integral over each cosine bin.
    z, w = np.polynomial.legendre.leggauss(order)
    diff = -np.diff(MU)
    mu = MU[1:, None] + diff[:, None]*(z + 1)*0.5
    weights = power / power.sum()
    phase = np.zeros_like(mu)
    for x, factor in zip(size, weights):
        if factor > 1.e-9:
            phase += factor*mie.i_unpolarized(idx, x, mu.ravel(), norm="4pi").reshape(mu.shape)
    return asymmetry, ext, mu, phase * w * diff[:, None] * .25


def solve(radius, count, order):
    asymmetry, ext, _, weights = quadrature(radius, count, order)
    bins = weights.sum(axis=1)
    if abs(bins.sum() - 1) > 0.01:
        raise ValueError("Increase integration order")
    return asymmetry, ext, bins / bins.sum()


def hg(g):
    # Analytic integral of the normalized Henyey-Greenstein phase over a bin.
    if abs(g) < 1.e-7:
        return -np.diff(MU)*0.5
    return -np.diff(1/np.sqrt(1+g*g-2*g*MU)) * ((1-g*g)/(2*g))


def mixture(a, b, weight):
    return hg(a)*(1-weight) + hg(b)*weight


def score(reference, model):
    # Maximum absolute error in the fraction entering any tabulated cone.
    return np.max(np.abs(np.cumsum(reference-model)))


def fit(g, bins):
    def model(x):
        a, b = x
        return mixture(a, b, (a-g)/(a-b))

    def error(x):
        pred = model(x)
        return np.r_[np.cumsum(pred-bins), .018*np.log(pred/bins)]
    a, b = least_squares(error, [0.985, .715], bounds=([g, .01], [.9989, g-.01])).x
    return a, b, (a-g)/(a-b)


def reference(radius, count, order, cache):
    file = cache / f"drops-{radius:g}-{count}-{order}.npz" if cache else None
    if file and file.is_file():
        with np.load(file, allow_pickle=False) as sample:
            return float(sample["g"]), float(sample["ext"]), sample["bins"]
    g, ext, bins = solve(radius, count, order)
    if file:
        with file.open("xb") as stream:
            np.savez(stream, g=g, ext=ext, bins=bins)
    return g, ext, bins


def compare(program, cache, training=False):
    radii = RADII if training else CHECK
    count, order = (512, 40) if training else (384, 44)
    output = subprocess.run([str(program.resolve(strict=True))], check=True, text=True, stdout=subprocess.PIPE,
                            input="".join(f"{r} 1 .5\n" for r in radii))
    scores, targets = [], []
    for r, line in zip(radii, output.stdout.splitlines(), strict=True):
        g, ext, bins = reference(r, count, order, cache)
        if training:
            targets.append(fit(g, bins))
        a, b, blend, *_ = map(float, line.split())
        diff = abs(a*(1-blend) + b*blend - g)
        single = score(bins, hg(.85))
        pair = score(bins, mixture(a,b,blend))
        scores.append((diff, single, pair))
        print(f"{r:5g} um    g {g:.5f}   Qext {ext:.4f}   fraction within 2 deg {bins[:3].sum():.4f}",
              f"   max cone error {single:.4f} to {pair:.4f}", flush=True)
    scores = np.array(scores)
    print("Median and worst cone errors (single, fitted)",
          np.median(scores[:,1:], axis=0).round(5),
          scores[:,1:].max(axis=0).round(5))
    print("Maximum error in mean cosine", round(scores[:,0].max(), 5))
    if training:
        x = 1/np.sqrt(radii)
        coeff = np.linalg.lstsq(np.stack((1+0*x, x, x*x), axis=1), targets, rcond=None)[0]
        print("Coefficients (constant, inverse root, inverse radius)", coeff.round(6), sep="\n")
    if not (np.isfinite(scores).all() and np.all(scores[:,2] < .05) and np.all(scores[:,0] < .01)):
        raise ValueError("Check phase function fit")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument("--program", type=Path, default=root / "build/light.exe")
    parser.add_argument("--fit", action="store_true", help="Recompute training coefficients")
    parser.add_argument("--cache", type=Path, help="Use an existing private folder for optional local results")
    args = parser.parse_args()
    compare(args.program, args.cache, args.fit)

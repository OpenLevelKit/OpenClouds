"""Compare the C++ two-stream budget against full-angle scattering random walks."""
import argparse
from pathlib import Path
import subprocess

import numpy as np

from check_scattering import quadrature

FIT = [(depth, mu) for depth in (.2, .64, 2, 5, 1.5*85.5/9.2, 35)
         for mu in (.1, .3, .6, .9, 1.)]


CHECK = [(depth, mu) for depth in (.05, .4, 1, 3, 7, 10, 25)
         for mu in (.05, .18, .42, .75, .98)]


def reference(radius, fit, cache):
    count, order = (384, 44) if fit else (320, 40)
    file = cache / f"angles-{radius:g}-{count}-{order}.npz" if cache else None
    if file and file.is_file():
        with np.load(file, allow_pickle=False) as sample:
            return float(sample["g"]), sample["mu"], sample["weights"]
    g, _, mu, weights = quadrature(radius, count, order)
    if file:
        with file.open("xb") as stream:
            np.savez(stream, g=g, mu=mu, weights=weights)
    return g, mu, weights


def check(program, photons, fit, cache):
    errors = []
    cases = FIT if fit else CHECK
    for radius in ((6.4, 9.2, 16) if fit else (4.5, 12, 22.5)):
        g, mu, weights = reference(radius, fit, cache)
        if abs((mu*weights).sum()/weights.sum()-g) > .001:
            raise ValueError("Check angular quadrature")
        lines = [f"{radius} {photons} {mu.size}"]
        lines.extend(f"{c} {p}" for c, p in zip(mu.ravel(), weights.ravel(), strict=True))
        lines.extend(f"{depth} {sun}" for depth, sun in cases)
        output = subprocess.run([str(program.resolve(strict=True))], check=True, text=True, stdout=subprocess.PIPE,
                                input="\n".join(lines)+"\n")
        for (depth, sun), line in zip(cases, output.stdout.splitlines(), strict=True):
            up, beam, model, exact, approx_g = map(float, line.split())
            v = 3*(1-approx_g)*depth
            bare = (v+(2-3*sun)*(-np.expm1(-(1-approx_g**2)*depth/sun)))/(v+4)
            error = model-up
            if not (0 <= up <= 1 and 0 <= beam <= 1-up+1.e-9 and 0 <= model <= 1):
                raise ValueError("Check transport")
            if abs(beam-exact) > 5*(max(1/photons, exact*(1-exact))/photons)**.5 + 2/photons:
                raise ValueError("Unscattered fraction differs from Beer law")
            print(f"{radius} um tau {depth:.3f} mu {sun}   reflected {up:.5f}  model {model:.5f}  gap {error:.5f}")
            errors.append((sun, depth, v, bare-up, error))
    all_angles = np.asarray(errors)
    if fit:
        from scipy.optimize import least_squares
        sun, tau, v, original, _ = all_angles.T

        def residual(params):
            a, b = params
            return original-a*(1-sun)**2*np.expm1(-b*tau*(1-sun)/sun)/(v+4)

        print("Fit before rounding", least_squares(residual, [.5, 1.], bounds=(0, np.inf)).x)
    for text, select in (("all", slice(None)), ("mu >= .3", all_angles[:, 0] >= .3)):
        diff = abs(all_angles[select, 3:])
        print(text, len(diff), "cases, absolute error p50 / p90 / max before and after",
              np.percentile(diff, [50, 90, 100], axis=0).T.round(5), flush=True)
    if np.mean(abs(all_angles[:, 4])) >= np.mean(abs(all_angles[:, 3])):
        raise ValueError("Recheck the grazing correction")
    if photons >= 150_000 and np.max(abs(all_angles[:, 4])) > .04:
        raise ValueError("Reflected energy differs by more than four percentage points")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument("--program", type=Path, default=root / "build/photons.exe")
    parser.add_argument("--photons", type=int, default=150_000)
    parser.add_argument("--fit", action="store_true", help="Recompute low-sun fit in place of the holdout")
    parser.add_argument("--cache", type=Path, help="Optional private folder for the angular quadratures")
    args = parser.parse_args()
    check(args.program, args.photons, args.fit, args.cache)

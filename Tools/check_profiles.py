"""Optional comparison against Cabauw ACTRIS Cloudnet retrievals. See Docs/Optics.md."""
import argparse
import csv
from datetime import date
from hashlib import sha256
from pathlib import Path
import re
import subprocess

import h5py
import numpy as np

root = Path(__file__).resolve().parents[1]


# Use complete paired dates with non-volatile products and immutable manifests.
PERIODS = {
    'calibration': ('cabauw.tsv', 6, range(1, 8)),
    'holdout': ('cabauw-holdout.tsv', 6, range(8, 31)),
    'autumn': ('cabauw-autumn.tsv', 9, range(11, 19)),
}


def dates(period):
    _, month, days = PERIODS[period]
    return [date(2024, month, day) for day in days]


def sources(folder, download, period):
    path = 'Tests/' + PERIODS[period][0]
    with (root / path).open(encoding='ascii') as stream:
        rows = list(csv.DictReader(stream, delimiter='\t'))
    expected = [f'{day:%Y%m%d}_cabauw_{product}.nc'
                for day in dates(period) for product in ('der', 'lwc-scaled-adiabatic')]
    if sorted(row['filename'] for row in rows) != expected:
        raise ValueError('Check product list')
    for row in rows:
        name = row['filename']
        if not re.fullmatch('[a-f0-9-]{36}', row['uuid']):
            raise ValueError('Invalid resource')
        path = folder / name
        if download and not path.exists():
            url = 'https://cloudnet.fmi.fi/api/download/product/' + row['uuid'] + '/' + name
            raw = subprocess.check_output(['curl', '-qfsS', '--max-time', '90', '--max-filesize', '10000000', url])
            if sha256(raw).hexdigest() != row['sha256']:
                raise ValueError('Product revision changed')
            with path.open('xb') as stream:
                stream.write(raw)
        if sha256(path.read_bytes()).hexdigest() != row['sha256']:
            raise ValueError('Check the local reference ' + name)


def timed_profiles(folder, period):
    for day in dates(period):
        prefix = f'{day:%Y%m%d}_cabauw_'
        with (h5py.File(folder / (prefix + 'lwc-scaled-adiabatic.nc')) as water,
              h5py.File(folder / (prefix + 'der.nc')) as drops):
            for key in ('time', 'height'):
                np.testing.assert_array_equal(water[key][:], drops[key][:])
            # Use only a single continuous layer with >=5 consecutive reliable
            # bins. Reject partial columns, drizzle, ice and inconsistent tops.
            hours = water['time'][:].astype(float)
            ls, rs = water['lwc_retrieval_status'][:], drops['der_retrieval_status'][:]
            use = (ls == 1) & (rs == 1)
            z = water['height'][:].astype(float)
            w = water['lwc'][:].astype(float) * 1000
            p = water['lwp'][:].astype(float) * 1000
            radii = drops['der'][:].astype(float) * 1e6
            for i in np.flatnonzero((use.sum(axis=1) >= 5) & (use == (ls > 0)).all(axis=1)):
                ix = np.flatnonzero(use[i])
                if ix[-1] - ix[0] + 1 != len(ix):
                    continue
                widths = np.gradient(z)[ix]
                if np.ptp(widths) > 0.01:
                    continue
                h, total = widths.sum(), p[i]
                base = z[ix[0]] - widths[0]/2
                q, r = w[i, ix], radii[i, ix]
                if not (np.all((q > 0) & (q < 10)) and np.all((r > 0) & (r < 100))):
                    continue
                radius = r.mean()
                if not (0 <= base <= 6000 and 50 <= h <= 3000 and 0 < total <= min(600, h*1.5)
                        and 3 <= radius <= 30):
                    continue
                # Large-sphere extinction using SI units and individual gate radii.
                tau = 3 * 2 * (q * 1e-3) / (4 * 1000 * (r * 1e-6)) * widths
                yield day, hours[i], (base, h, total, radius, len(ix)), tau


def profiles(folder, period):
    for _, _, args, tau in timed_profiles(folder, period):
        yield args, tau


def score(columns, program):
    data = ''.join(' '.join(map(str, args)) + '\n' for args, _ in columns)
    output = subprocess.run([str(program.resolve(strict=True))], input=data, text=True,
                            stdout=subprocess.PIPE, check=True)
    rows = []
    for ((_, _, _, _, bins), observed), line in zip(columns, output.stdout.splitlines(), strict=True):
        model = np.array([float(v) for v in line.split()])
        if len(model) != bins+2 or not np.isfinite(model).all():
            raise ValueError('Malformed optical column')
        total, fixed = model[:2]
        np.testing.assert_allclose(model[2:].sum(), total, rtol=1e-8)
        target = observed.sum()
        difference = abs(np.cumsum(model[2:])/total - np.cumsum(observed)/target)
        rows.append((target, 100*abs(fixed-target)/target, 100*abs(total-target)/target, 100*difference.max()))
    print(len(rows), 'single-layer profiles,', sum(len(v) for _, v in columns), 'bins')
    for metric, values in zip(('gate-integrated reference optical depth', 'fixed radius abs. error (%)',
                               'mean radius abs. error (%)', 'maximum vertical CDF gap (points)'),
                              np.array(rows).T, strict=True):
        print(metric, 'p10 / median / p90:', *np.percentile(values, [10, 50, 90]).round(3))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--program', type=Path, default=root / 'build/columns.exe')
    parser.add_argument('--download', action='store_true', help='Fetch missing files from ACTRIS Cloudnet')
    choices = parser.add_mutually_exclusive_group()
    choices.add_argument('--holdout', action='store_const', dest='period', const='holdout', help='8–30 June')
    choices.add_argument('--autumn', action='store_const', dest='period', const='autumn', help='11–18 September')
    parser.set_defaults(period='calibration')
    args = parser.parse_args()
    sources(args.folder.resolve(strict=True), args.download, args.period)
    score(list(profiles(args.folder, args.period)), args.program)

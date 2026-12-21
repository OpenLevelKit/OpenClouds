"""Optional comparison against ACTRIS Cloudnet retrievals in the Netherlands and Germany. See Docs/Optics.md."""
import argparse
import csv
from hashlib import sha256
from pathlib import Path
import re
import subprocess

import h5py
import numpy as np

from field_sites import PERIODS, field_period

root = Path(__file__).resolve().parents[1]


def sources(folder, download, period):
    study = PERIODS[period]
    path = 'Tests/' + study.manifest
    with (root / path).open(encoding='ascii') as stream:
        rows = list(csv.DictReader(stream, delimiter='\t'))
    expected = [f'{day:%Y%m%d}_{study.site}_{product}.nc'
                for day in study.dates() for product in ('der', 'lwc-scaled-adiabatic')]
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
    study = PERIODS[period]
    for day in study.dates():
        prefix = f'{day:%Y%m%d}_{study.site}_'
        with (h5py.File(folder / (prefix + 'lwc-scaled-adiabatic.nc')) as water,
              h5py.File(folder / (prefix + 'der.nc')) as drops):
            for key in ('time', 'height'):
                np.testing.assert_array_equal(water[key][:], drops[key][:])
            # Use only a single continuous layer with >=5 consecutive reliable
            # bins. Reject partial columns, drizzle, ice and inconsistent tops.
            hours = water['time'][:].astype(float)
            # Both paired profiles must be centred in their UTC half-minute.
            if (water['time'].attrs['units'] != f'hours since {day} 00:00:00 +00:00'.encode() or
                    not np.all((0 <= hours) & (hours < 24)) or not np.all(np.diff(hours)*3600 > 29) or
                    not np.all(np.abs((hours*3600) % 30 - 15) < .01)):
                raise ValueError('Check half-minute time grid and UTC date')
            ls, rs = water['lwc_retrieval_status'][:], drops['der_retrieval_status'][:]
            use = (ls == 1) & (rs == 1)
            # Use ground-relative geometry in the game. Cloudnet heights refer
            # to mean sea level. Read the altitude from each same-site record.
            if water['height'].attrs['long_name'] != b'Height above mean sea level':
                raise ValueError('Expected sea-level gate centres')
            altitude = np.broadcast_to(np.asarray(water['altitude'][()]), hours.shape)
            if not np.all(np.isfinite(altitude)) or np.ptp(altitude) > .01:
                raise ValueError('Expected a stationary instrument')
            z = water['height'][:].astype(float) - float(altitude[0])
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
    field_period(parser, 'calibration')
    args = parser.parse_args()
    sources(args.folder.resolve(strict=True), args.download, args.period)
    score(list(profiles(args.folder, args.period)), args.program)

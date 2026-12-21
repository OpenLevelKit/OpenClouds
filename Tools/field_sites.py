"""Experimental periods and ground station geometry for the optional field comparisons."""
from calendar import isleap
from dataclasses import dataclass
from datetime import date
from math import cos, exp, pi, radians, sin
from statistics import fmean


@dataclass(frozen=True)
class Period:
    site: str
    manifest: str
    year: int
    month: int
    days: range
    latitude: float
    longitude: float
    accession: int

    def dates(self):
        return [date(self.year, self.month, day) for day in self.days]

    def check_header(self, header):
        if (f"PANGAEA.{self.accession}" not in header or
                f"LATITUDE: {self.latitude:.6f} * LONGITUDE: {self.longitude:.6f}" not in header):
            raise ValueError("Check BSRN dataset and station coordinates")

    def sun_height(self, day, minute):
        # NOAA fractional-year approximation at the centre of a UTC minute.
        if (self.year, self.month) != (day.year, day.month) or not 0 <= minute < 1440:
            raise ValueError("Check station period or UTC minute")
        year_length = 366 if isleap(day.year) else 365
        y = 2*pi/year_length * (day.timetuple().tm_yday - 1 + ((minute+.5)/60 - 12)/24)
        correction = 229.18*(.000075+.001868*cos(y)-.032077*sin(y)-.014615*cos(2*y)-.040849*sin(2*y))
        dec = (.006918-.399912*cos(y)+.070257*sin(y)-.006758*cos(2*y)+.000907*sin(2*y)
               -.002697*cos(3*y)+.00148*sin(3*y))
        lat = radians(self.latitude)
        hour_angle = radians((minute+.5+correction+4*self.longitude)/4-180)
        return sin(lat)*sin(dec)+cos(lat)*cos(dec)*cos(hour_angle)


@dataclass(frozen=True)
class Radiation:
    total: float
    direct: float


def minute_sensitivity(paired, measured):
    """Hold the forecast fixed and move only the ground reading one minute either way."""
    offsets = (-1, 0, 1)
    common = [(d, m) for d, m in paired if all((d, m+i) in measured for i in offsets)]
    if not common:
        return 0, ()
    return len(common), tuple(fmean(abs(paired[d, m][0]-measured[d, m+i].total)
                                    for d, m in common) for i in offsets)


def ground_light(mu, total, normal, diffuse):
    # Cross-check three independent instrument channels before comparing
    # with the cloud model. Leave over-bright minutes in the sample.
    if not (.4 <= mu <= 1 and 0 < total < 1500 and normal >= -5 and diffuse > 0 and
            abs(total - diffuse - mu*normal) <= max(20, .05*total)):
        return None
    clear = 1098*mu*exp(-.059/mu)  # Haurwitz clear-sky horizontal irradiance
    return Radiation(total/clear, mu*normal/clear)


# Latitude and longitude are for the independent surface radiation station.
# Vertical reference comes separately from the matching Cloudnet profile.
PERIODS = {
    "calibration": Period("cabauw", "cabauw.tsv", 2024, 6, range(1, 8), 51.968, 4.928, 973260),
    "holdout": Period("cabauw", "cabauw-holdout.tsv", 2024, 6, range(8, 31), 51.968, 4.928, 973260),
    "autumn": Period("cabauw", "cabauw-autumn.tsv", 2024, 9, range(11, 19), 51.968, 4.928, 973262),
    "lindenberg": Period("lindenberg", "lindenberg.tsv", 2023, 8, range(1, 32), 52.210, 14.122, 991440),
}


def field_period(parser, default):
    choices = parser.add_mutually_exclusive_group()
    if default == "calibration":
        choices.add_argument("--holdout", action="store_const", dest="period", const="holdout",
                             help="Cabauw 8–30 June 2024")
    choices.add_argument("--autumn", action="store_const", dest="period", const="autumn",
                         help="Cabauw 11–18 September 2024")
    choices.add_argument("--lindenberg", action="store_const", dest="period", const="lindenberg",
                         help="Lindenberg 1–31 August 2023")
    parser.set_defaults(period=default)

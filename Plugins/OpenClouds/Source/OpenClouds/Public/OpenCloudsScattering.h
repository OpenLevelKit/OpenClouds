// Single-scattering direction and a conservative shortwave flux budget.
// See Docs/Optics.md and Tools/check_scattering.py for the fit and its limits.
#pragma once

#include <algorithm>
#include <cmath>

namespace OpenClouds
{
struct PhasePair
{
    double peak, broad, weight;
    double MeanCosine() const { return peak + weight*(broad-peak); }
};

// Two normalized Henyey-Greenstein lobes fit to water droplets at 550 nm.
// Positive g is forward. Only valid from 3 to 30 micrometres.
inline PhasePair LiquidPhase(double radiusMicrons)
{
    const double x = 1/std::sqrt(std::clamp(radiusMicrons,3.,30.));
    return {1.000660+x*(0.005750-0.110058*x),
            0.792526-x*(0.146612+0.142650*x),
            0.547506-x*(0.163778+0.024036*x)};
}

// Effective lobes for the native march, which adds one approximate order for all
// repeated scattering. Rounded near the flat optimum of photon walks through 9.2
// micron water. See Tools/check_radiance.py --fit. Never a property of the droplets.
struct CloudLobes
{
    double peak = 0.90, broad = 0.63, weight = 0.97;
    double strength = 1.80, occlusion = 0.05, eccentricity = 0.60, backward = 0.80;
    // The named cloud types are drawn with about a quarter of a real optical depth
    // to keep soft edges. Repeated light fades this much faster to make up for it.
    // A storm core stands for hundreds of optical depths, so its ratio is larger.
    double thinning = 4, storm = 10;
};

struct SlabLight
{
    double reflected = 0;
    double direct = 0;
    double diffuse = 0;
};

// Nonabsorbing plane-parallel slab over a black lower boundary. Delta-Eddington
// rescaling leaves (1-g)*tau unchanged. The unscaled optical depth gives the
// unscattered beam. Count the rest of the downward flux in the diffuse term.
inline SlabLight SolarBudget(double tau, double g, double sunZ)
{
    if (sunZ<=0) return {};
    if (tau<=0) return {0,1,0};
    const double mu = std::min(1.,sunZ);
    const double direct = std::exp(-tau/mu);
    const double transport = 3*(1-g)*tau;
    const double scattered = -std::expm1(-(1-g*g)*tau/mu);
    // Low sun sends more light back out of the top than two streams predict.
    // Small angular correction fitted to nonabsorbing photon walks. It vanishes
    // at zenith and in clear air. Its contribution decays for thick columns.
    const double grazing = 1-mu;
    const double correction = -0.5*grazing*grazing*std::expm1(-grazing*tau/mu);
    const double up = std::clamp((transport+(2-3*mu)*scattered+correction)/(transport+4),0.,1-direct);
    return {up,direct,std::max(0.,1-direct-up)};
}
} // namespace OpenClouds

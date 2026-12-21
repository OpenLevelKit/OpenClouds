// Visible-light reference column. Distances are metres above the weather origin.
// No dependency on Unreal, textures or renderer state. See Docs/Optics.md.
#pragma once

#include "OpenCloudsScattering.h"
#include <algorithm>
#include <cmath>

namespace OpenClouds
{
// Approximate large water spheres in visible light with Qext=2, rho=1000 kg/m^3.
// With LWC in g/m^3 and effective radius in micrometres the powers of ten cancel.
inline double LiquidExtinction(double gramsPerCubicMetre, double radiusMicrons)
{
    return 1.5 * gramsPerCubicMetre / radiusMicrons;
}

constexpr double LogTwenty = 2.9957322735539909934; // 5% direct transmission.

struct LiquidSettings
{
    // Marine layer defaults use MASE cloud 8 (cloud droplets only).
    double baseMetres = 193;
    double depthMetres = 377;
    double pathGramsM2 = 85.5;
    double radiusMicrons = 9.2;
    double relief = 1; // Zero gives the exact unperturbed column.
    // C-FOG C3 mean liquid content and effective radius. Depth is a scene choice.
    bool surfaceFog = false;
    double fogGramsM3 = 0.038;
    double fogRadiusMicrons = 6.4;
    double fogDepthMetres = 120;

    bool Valid() const
    {
        return baseMetres >= 0 && baseMetres <= 6000 && depthMetres >= 50 && depthMetres <= 3000 &&
            pathGramsM2 >= 0 && pathGramsM2 <= 600 && pathGramsM2 <= 1.5*depthMetres &&
            radiusMicrons >= 3 && radiusMicrons <= 30 && relief >= 0 && relief <= 1 &&
            fogGramsM3 >= 0 && fogGramsM3 <= 0.5 && fogRadiusMicrons >= 3 && fogRadiusMicrons <= 30 &&
            fogDepthMetres >= 10 && fogDepthMetres <= 2000;
    }
};

struct LiquidPoint
{
    double waterGramsM3 = 0;
    double extinctionPerM = 0;
    // Clear liquid paths have no finite range. Use zero as the reported sentinel.
    double OpticalRangeMetres() const { return extinctionPerM>0 ? LogTwenty/extinctionPerM : 0; }
};

struct LiquidColumn
{
    // Stratiform liquid grows approximately linearly above base. A smooth
    // entrainment cap removes the abrupt discontinuity at the inversion.
    static constexpr double Cap = 0.97;
    static constexpr double FogShelf = 0.20;
    double base = 0, depth = 1, meanGramsM3 = 0, extinction = 0;
    double fogDepth = 1, fogGramsM3 = 0, fogExtinction = 0;

    static LiquidColumn From(const LiquidSettings& s, bool hasDeck)
    {
        const double mass = hasDeck ? s.pathGramsM2/s.depthMetres : 0;
        const double fog = s.surfaceFog ? s.fogGramsM3 : 0;
        return {s.baseMetres, s.depthMetres, mass, LiquidExtinction(mass,s.radiusMicrons),
                s.fogDepthMetres, fog, LiquidExtinction(fog,s.fogRadiusMicrons)};
    }

    // Functions and exact antiderivatives in normalized height. Integrals of
    // Layer and Fog from 0 to 1 are 1 and (1+FogShelf)/2 respectively.
    static double Fade(double t) { return 1-t*t*(3-2*t); }
    static double IntegratedFade(double t) { return t*(1-t*t*(1-0.5*t)); }
    static double Layer(double h)
    {
        if (h<=0 || h>=1) return 0;
        return 2*(h<Cap ? h/Cap : Fade((h-Cap)/(1-Cap)));
    }
    static double IntegratedLayer(double h)
    {
        if (h<=0 || h>=1) return h<=0 ? 0 : 1;
        return h<Cap ? h*h/Cap : Cap+2*(1-Cap)*IntegratedFade((h-Cap)/(1-Cap));
    }
    static double Fog(double h)
    {
        return h<=FogShelf ? 1 : (h>=1 ? 0 : Fade((h-FogShelf)/(1-FogShelf)));
    }
    static double IntegratedFog(double h)
    {
        if (h<=FogShelf) return h;
        return h>=1 ? (1+FogShelf)/2 :
            FogShelf+(1-FogShelf)*IntegratedFade((h-FogShelf)/(1-FogShelf));
    }

    LiquidPoint At(double z) const
    {
        const double cloud = Layer((z-base)/depth);
        const double fog = Fog(z/fogDepth);
        return {meanGramsM3*cloud+fogGramsM3*fog, extinction*cloud+fogExtinction*fog};
    }

    // Exact line integral in the reference column. A horizontal ray uses the
    // continuous limit, also avoiding cancellation for tiny altitude changes.
    double OpticalDepth(double z0, double z1, double length) const
    {
        const double dz = z1-z0;
        if (std::abs(dz)<1.e-7) return length*At((z0+z1)*0.5).extinctionPerM;
        const double cloud = IntegratedLayer((z1-base)/depth)-IntegratedLayer((z0-base)/depth);
        const double fog = IntegratedFog(z1/fogDepth)-IntegratedFog(z0/fogDepth);
        return std::max(0.,length/dz*(cloud*depth*extinction+fog*fogDepth*fogExtinction));
    }
    // Vertical column from the weather origin to space. With overlapping
    // layers, approximate them by an extinction-weighted asymmetry factor.
    SlabLight ColumnLight(const LiquidSettings& s, double sunZ) const
    {
        const double deckTau = extinction*depth;
        const double fogTau = fogExtinction*fogDepth*IntegratedFog(1);
        const double tau = deckTau+fogTau;
        const double g = tau>0 ? (deckTau*LiquidPhase(s.radiusMicrons).MeanCosine() +
            fogTau*LiquidPhase(s.fogRadiusMicrons).MeanCosine())/tau : 0;
        return SolarBudget(tau,g,sunZ);
    }
    double SunTransmission(double z, double sunZ) const
    {
        if (sunZ<=0) return 0;
        const double top = std::max(base+depth,fogDepth);
        return z>=top ? 1 : std::exp(-OpticalDepth(z,top,(top-z)/sunZ));
    }
};
} // namespace OpenClouds

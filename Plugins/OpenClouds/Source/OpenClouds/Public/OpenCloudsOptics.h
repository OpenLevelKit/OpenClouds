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
    // Radius zero is unbounded. A local bank follows a fraction of the wind.
    double bankRadius = 0, bankX = 0, bankY = 0, bankWind = 0;

    // Empty uses the authored mass. Otherwise use 5% optical ranges at uniform
    // time steps. Interpolate extinction, so the implied liquid mass is linear.
    // A negative result rejects the entire forecast through Valid(), even if a
    // bad key would only be sampled much later.
    double FogMassAt(double seconds, const double* ranges, int count, double stepSeconds) const
    {
        if (count==0) return fogGramsM3;
        if (!ranges || count<1 || count>256 || !(stepSeconds>=1 && stepSeconds<=86400) ||
            !(seconds>=0 && std::isfinite(seconds)) || !(fogRadiusMicrons>=3 && fogRadiusMicrons<=30))
            return -1;
        const double factor = LogTwenty/LiquidExtinction(1,fogRadiusMicrons);
        for (int i=0; i<count; ++i)
            if (!(ranges[i]>=factor/0.5 && ranges[i]<=100000)) return -1;
        const double t = std::min(seconds/stepSeconds,double(count-1));
        const int i = int(t);
        const double a = factor/ranges[i];
        if (i==count-1) return a;
        return a + (factor/ranges[i+1]-a)*(t-i);
    }

    bool Valid() const
    {
        return baseMetres >= 0 && baseMetres <= 6000 && depthMetres >= 50 && depthMetres <= 3000 &&
            pathGramsM2 >= 0 && pathGramsM2 <= 600 && pathGramsM2 <= 1.5*depthMetres &&
            radiusMicrons >= 3 && radiusMicrons <= 30 && relief >= 0 && relief <= 1 &&
            fogGramsM3 >= 0 && fogGramsM3 <= 0.5 && fogRadiusMicrons >= 3 && fogRadiusMicrons <= 30 &&
            fogDepthMetres >= 10 && fogDepthMetres <= 2000 &&
            (bankRadius==0 || (bankRadius>=1 && bankRadius<=50000)) && bankWind>=0 && bankWind<=1 &&
            std::abs(bankX)<=100000 && std::abs(bankY)<=100000;
    }
};

struct LiquidPoint
{
    double waterGramsM3 = 0;
    double extinctionPerM = 0;
    // Clear liquid paths have no finite range. Use zero as the reported sentinel.
    double OpticalRangeMetres() const { return extinctionPerM>0 ? LogTwenty/extinctionPerM : 0; }
};

struct MetrePoint
{
    double x, y, z;
};

struct LiquidColumn
{
    // Stratiform liquid grows approximately linearly above base. A smooth
    // entrainment cap removes the abrupt discontinuity at the inversion.
    static constexpr double Cap = 0.97;
    static constexpr double FogShelf = 0.20;
    double base = 0, depth = 1, meanGramsM3 = 0, extinction = 0;
    double fogDepth = 1, fogGramsM3 = 0, fogExtinction = 0;
    double bankRadius = 0, bankX = 0, bankY = 0;

    static LiquidColumn From(const LiquidSettings& s, bool hasDeck)
    {
        const double mass = hasDeck ? s.pathGramsM2/s.depthMetres : 0;
        const double fog = s.surfaceFog ? s.fogGramsM3 : 0;
        return {s.baseMetres, s.depthMetres, mass, LiquidExtinction(mass,s.radiusMicrons),
                s.fogDepthMetres, fog, LiquidExtinction(fog,s.fogRadiusMicrons),
                s.bankRadius,s.bankX,s.bankY};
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

    double FogWeight(double x, double y) const
    {
        if (bankRadius==0) return 1;
        const double u = (x-bankX)/bankRadius, v = (y-bankY)/bankRadius;
        const double weight = std::max(0.,1-u*u-v*v);
        return weight*weight;
    }

    LiquidPoint At(double z, double x=0, double y=0) const
    {
        const double cloud = Layer((z-base)/depth);
        const double fog = Fog(z/fogDepth)*FogWeight(x,y);
        return {meanGramsM3*cloud+fogGramsM3*fog, extinction*cloud+fogExtinction*fog};
    }

    // Fraction of the ray filled by fog at its peak density. Clip first to
    // the cylindrical bank and then at the shelf and top of the fog. Each
    // nonempty interval has a quartic horizontal taper times a cubic vertical
    // profile. Four-point Gauss-Legendre quadrature integrates degree 7 exactly.
    double BankMean(MetrePoint a, MetrePoint b) const
    {
        const double dx = b.x-a.x, dy = b.y-a.y, dz = b.z-a.z;
        const double r2 = bankRadius*bankRadius;
        const double speed2 = dx*dx+dy*dy;
        double lo=0, hi=1;
        if (speed2>1.e-16)
        {
            const double ax = a.x-bankX, ay = a.y-bankY;
            const double mid = -(dx*ax+dy*ay)/speed2;
            const double u = ax+dx*mid, v = ay+dy*mid;
            const double inside = r2-u*u-v*v;
            if (inside<=0) return 0;
            const double span = std::sqrt(inside/speed2);
            lo = std::max(lo,mid-span);
            hi = std::min(hi,mid+span);
        }
        if (dz>0) hi = std::min(hi,(fogDepth-a.z)/dz);
        if (dz<0) lo = std::max(lo,(fogDepth-a.z)/dz);
        if (hi<=lo) return 0;
        const double split = dz==0 ? hi : std::clamp((fogDepth*FogShelf-a.z)/dz,lo,hi);
        auto value = [&](double t)
        {
            return FogWeight(a.x+t*dx,a.y+t*dy)*Fog((a.z+t*dz)/fogDepth);
        };
        auto interval = [&](double left, double right)
        {
            if (left>=right) return 0.;
            const double h = (right-left)*.5, c = (right+left)*.5;
            const double u = .3399810435848563*h, v = .8611363115940526*h;
            return h*(.6521451548625461*(value(c-u)+value(c+u))+
                      .3478548451374539*(value(c-v)+value(c+v)));
        };
        return interval(lo,split)+interval(split,hi);
    }

    // Integrate the falling smoothstep on the part of [lo,hi] inside
    // [peak,top]. With u measured down from the top, its cubic is
    // f(u)=u^2*(3-2u). The mean over m +/- r is f(m)+(1-2m)*r^2.
    // This avoids subtracting two nearly full columns on a grazing ray.
    static double TaperArea(double lo, double hi, double peak, double top)
    {
        const double a = std::max(lo,peak), b = std::min(hi,top);
        if (b<=a) return 0;
        const double inverse = 1/(top-peak);
        const double mid = 0.5*((top-a)+(top-b))*inverse;
        const double radius = 0.5*(b-a)*inverse;
        return (b-a)*(mid*mid*(3-2*mid)+radius*radius*(1-2*mid));
    }

    double OpticalDepth(MetrePoint a, MetrePoint b, double length) const
    {
        const double lo = std::min(a.z,b.z), hi = std::max(a.z,b.z);
        double cloud = 0;
        if (extinction>0 && hi>base && lo<base+depth)
        {
            if (hi==lo) cloud = Layer((lo-base)/depth);
            else
            {
                const double peak = base+Cap*depth;
                const double start = std::max(lo,base), end = std::min(hi,peak);
                const double ramp = end>start ? (end-start)*((end-base)+(start-base))/(Cap*depth) : 0;
                cloud = (ramp+2*TaperArea(lo,hi,peak,base+depth))/(hi-lo);
            }
        }
        double fog = 0;
        if (fogExtinction>0 && lo<fogDepth)
        {
            if (bankRadius>0) fog = BankMean(a,b);
            else if (hi==lo) fog = Fog(lo/fogDepth);
            else
            {
                const double shelf = FogShelf*fogDepth;
                const double full = std::max(0.,std::min(hi,shelf)-lo);
                fog = (full+TaperArea(lo,hi,shelf,fogDepth))/(hi-lo);
            }
        }
        return std::max(0.,length*(cloud*extinction+fog*fogExtinction));
    }

    // Convenience for a horizontally uniform column.
    double OpticalDepth(double z0, double z1, double length) const
    {
        return OpticalDepth({0,0,z0},{0,0,z1},length);
    }
    // Vertical column from the weather origin to space. With overlapping
    // layers, approximate them by an extinction-weighted asymmetry factor.
    SlabLight ColumnLight(const LiquidSettings& s, double sunZ, double x=0, double y=0) const
    {
        const double deckTau = extinction*depth;
        const double fogTau = fogExtinction*fogDepth*IntegratedFog(1)*FogWeight(x,y);
        const double tau = deckTau+fogTau;
        const double g = tau>0 ? (deckTau*LiquidPhase(s.radiusMicrons).MeanCosine() +
            fogTau*LiquidPhase(s.fogRadiusMicrons).MeanCosine())/tau : 0;
        return SolarBudget(tau,g,sunZ);
    }
    double SunTransmission(MetrePoint p, MetrePoint sun) const
    {
        if (sun.z<=0) return 0;
        const double top = std::max(base+depth,fogDepth);
        if (p.z>=top) return 1;
        const double length = (top-p.z)/sun.z;
        return std::exp(-OpticalDepth(p,{p.x+length*sun.x,p.y+length*sun.y,top},length));
    }
    double SunTransmission(double z, double sunZ) const
    {
        return SunTransmission({0,0,z},{0,0,sunZ});
    }
};
} // namespace OpenClouds

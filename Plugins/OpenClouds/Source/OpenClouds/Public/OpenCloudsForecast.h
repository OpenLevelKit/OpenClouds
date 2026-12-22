// A stateless, art-directed sky model. No engine headers or global random state.
#pragma once

#include "OpenCloudsBroken.h"
#include "OpenCloudsOptics.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OpenClouds
{
constexpr double Radians = 0.017453292519943295;
constexpr double MaxSeconds = 315576000.0;

enum class Preset : std::uint8_t
{
    Clear, Cirrus, Cirrocumulus, Cirrostratus, Altocumulus, Altostratus, Nimbostratus,
    Stratocumulus, Stratus, Cumulus, Cumulonimbus, StormFront, MarineLayer, CoastalFog, Count
};

struct Layer
{
    double baseKm, depthKm, scaleKm; // Scale is the repeat distance of the coverage field.
    double cover, extinction, puff, fibre;
};

struct Profile
{
    const char* name;
    Layer layer;
    double veil; // Coverage of a second, higher cirrus deck.
    double rain; // Nominal peak in mm/hour.
};

// The optical controls are dimensionless artistic values. Bases are above the sky origin.
constexpr std::array<Profile, static_cast<unsigned>(Preset::Count)> Profiles{{
    {"Clear",          {1.00, 1.00, 24, 0.00, 0.0, 0.00, 0.00}, 0.00,  0},
    {"Cirrus",         {8.20, 0.86, 44, 0.38, 0.4, 0.08, 1.00}, 0.00,  0},
    {"Cirrocumulus",   {6.50, 0.64, 15, 0.50, 0.6, 0.73, 0.36}, 0.00,  0},
    {"Cirrostratus",   {7.30, 0.81, 54, 0.78, 0.3, 0.00, 0.82}, 0.00,  0},
    {"Altocumulus",    {3.20, 1.23, 20, 0.51, 1.1, 0.82, 0.21}, 0.16,  0},
    {"Altostratus",    {2.80, 2.20, 48, 0.85, 0.8, 0.08, 0.24}, 0.10,  0},
    {"Nimbostratus",   {0.44, 4.30, 37, 0.99, 1.9, 0.18, 0.03}, 0.16,  7},
    {"Stratocumulus",  {0.83, 1.05, 17, 0.68, 1.4, 0.74, 0.09}, 0.19,  0},
    {"Stratus",        {0.32, 0.63, 31, 0.92, 1.0, 0.04, 0.09}, 0.00,  0},
    {"Cumulus",        {1.17, 2.18, 27, 0.43, 1.4, 0.97, 0.00}, 0.22,  0},
    {"Cumulonimbus",   {0.74,11.50, 39, 0.56, 2.2, 1.00, 0.00}, 0.18, 36},
    {"StormFront",     {0.74,11.50, 39, 0.56, 2.2, 1.00, 0.00}, 0.18, 36},
    {"MarineLayer",    {0.193,0.377,12, 1.00, 1.0, 0.40, 0.00}, 0.00,  0},
    {"CoastalFog",     {1.00, 1.00, 24, 0.00, 0.0, 0.00, 0.00}, 0.00,  0}
}};

struct Settings
{
    Preset sky = Preset::Cumulus;
    double startHour = 15.5;       // Local solar time at elapsed second zero.
    double daySeconds = 0;         // Zero holds the sun while the weather moves.
    double latitude = 44;
    int dayOfYear = 125;
    double northDegrees = 0;       // +X north, +Y east at zero.
    double speed = 8;              // m/s towards heading, in the world XY plane.
    double heading = 25;
    int seed = 17;
    double coverBias = 0;
    double altitudeScale = 1;
    double depthScale = 1;
    double windShear = 0.7;
    double highCoverScale = 1;
    double rainScale = 1;
    double radiusKm = 4.6;
    double duration = 1800;        // Simulated seconds for a single passage.
    bool lightning = false;
    LiquidSettings liquid{};
    BrokenSettings broken{};
};

inline bool Valid(const Settings& s)
{
    return s.liquid.Valid() && s.broken.Valid() && s.sky < Preset::Count && s.startHour >= 0 && s.startHour < 24 &&
        (s.daySeconds == 0 || (s.daySeconds >= 1 && s.daySeconds <= MaxSeconds)) &&
        s.latitude >= -90 && s.latitude <= 90 && s.dayOfYear >= 1 && s.dayOfYear <= 366 &&
        std::isfinite(s.northDegrees) && std::abs(s.northDegrees) <= 360 &&
        s.speed >= 0 && s.speed <= 100 && std::abs(s.heading) <= 360 &&
        std::abs(s.coverBias) <= 1 && s.altitudeScale >= 0.2 && s.altitudeScale <= 2 &&
        s.depthScale >= 0.25 && s.depthScale <= 2 && std::abs(s.windShear) <= 3 &&
        s.highCoverScale >= 0 && s.highCoverScale <= 3 && s.rainScale >= 0 && s.rainScale <= 5 &&
        s.radiusKm >= 0.25 && s.radiusKm <= 100 && s.duration >= 1 && s.duration <= MaxSeconds;
}

inline double Saturate(double x) { return std::clamp(x, 0.0, 1.0); }
inline double Blend(double a, double b, double weight) { return a + (b-a)*weight; }
inline double Ease(double a, double b, double x)
{
    const double u = Saturate((x-a)/(b-a));
    return u*u*(3-2*u);
}

struct Direction { double x = 0, y = 0, z = 0; };

// Solar declination approximation on a circular orbit. No time zones or refraction.
inline Direction SunDirection(double hour, double latitude, int day, double north)
{
    const double tilt = 23.44*Radians*std::sin((day-81)*360*Radians/365);
    const double a = (hour-12)*15*Radians, phi = latitude*Radians, yaw = north*Radians;
    const double n = std::sin(tilt)*std::cos(phi) - std::cos(tilt)*std::cos(a)*std::sin(phi);
    const double e = -std::sin(a)*std::cos(tilt);
    return {n*std::cos(yaw)-e*std::sin(yaw), n*std::sin(yaw)+e*std::cos(yaw),
        std::sin(phi)*std::sin(tilt)+std::cos(phi)*std::cos(tilt)*std::cos(a)};
}

struct Frame
{
    Layer deck{};
    LiquidColumn liquid{};
    BrokenDeck broken{};
    double veil = 0;
    Direction sun{}, wind{};
    double hour = 0, daylight = 0, twilight = 0;
    double seconds = 0, phase = 0, core = 0, anvil = 0;
    double cellX = 0, cellY = 0, radius = 1; // km relative to the weather origin.
    double peak = 0, flash = 0;
    bool local = false;

    double Footprint(double xKm, double yKm) const
    {
        const double x = (xKm-cellX)/radius, y = (yKm-cellY)/radius;
        return 1-Ease(0.10, 1.0, x*x+y*y);
    }
    double RainAt(double xKm, double yKm, double exposure=1) const
    {
        if (!std::isfinite(xKm) || !std::isfinite(yKm) || !std::isfinite(exposure)) return 0;
        return peak * (local ? Footprint(xKm,yKm) : 1) * Saturate(exposure);
    }
    double RainBelow(double xKm,double yKm,double zKm,double exposure=1) const
    {
        if (!std::isfinite(zKm) || !(deck.baseKm>0)) return 0;
        return RainAt(xKm,yKm,exposure)*(1-Ease(0.87,1.0,zKm/deck.baseKm));
    }
    Direction DropVelocity() const { return {0.34*wind.x,0.34*wind.y,-8.1}; }
    // Broken cloud shades each place separately. Do not dim the whole scene as well.
    double CloudShade(double xKm, double yKm) const
    {
        if (broken.active) return 0;
        return Saturate(0.74*Ease(0.42,1,deck.cover)*std::min(deck.extinction,1.) +
            0.72*core*Footprint(xKm,yKm));
    }
};

inline bool AcceptsBrokenDeck(Preset sky)
{
    return sky != Preset::Nimbostratus && sky != Preset::Cumulonimbus &&
        sky != Preset::StormFront && sky != Preset::MarineLayer;
}

// Caller can keep the previous frame if a value from a tool or replay is invalid.
inline bool Evaluate(const Settings& s, double seconds, Frame& out)
{
    if (!Valid(s) || !(seconds >= 0 && seconds <= MaxSeconds)) return false;
    const auto& p = Profiles[static_cast<unsigned>(s.sky)];
    Frame f;
    f.seconds = seconds;
    f.hour = std::fmod(s.startHour + (s.daySeconds > 0 ? 24*seconds/s.daySeconds : 0), 24.);
    f.sun = SunDirection(f.hour, s.latitude, s.dayOfYear, s.northDegrees);
    f.daylight = Ease(-0.115,0.14,f.sun.z);
    f.twilight = Ease(-0.17,0.01,f.sun.z)*(1-Ease(0.03,0.42,f.sun.z));
    f.deck = p.layer;
    f.veil = p.veil;
    f.local = s.sky == Preset::StormFront || s.sky == Preset::Cumulonimbus;
    const double dx = std::cos(s.heading*Radians), dy = std::sin(s.heading*Radians);
    f.radius = s.radiusKm;
    if (f.local)
    {
        // Keep a static mature preview distinct from the single pass. At phase 0.55
        // the moving rain core crosses the origin, even if duration or speed changes.
        const bool moving = s.sky == Preset::StormFront;
        const double t = moving ? Saturate(seconds/s.duration) : 0.55;
        f.phase = t;
        const double distance = (t-0.55)*s.duration*s.speed/1000.;
        f.cellX = dx*distance;
        f.cellY = dy*distance;
        f.core = Ease(0.03,0.44,t)*(1-Ease(0.63,0.96,t));
        f.anvil = Ease(0.23,0.52,t)*(1-Ease(0.76,1.0,t));
        const double wet = Ease(0.31,0.50,t)*(1-Ease(0.64,0.89,t));
        f.deck.baseKm = Blend(1.26,p.layer.baseKm,f.core);
        f.deck.depthKm = Blend(1.55,p.layer.depthKm,std::max(f.core,0.95*f.anvil));
        f.deck.cover = Blend(0.32,p.layer.cover,f.core);
        f.deck.extinction = Blend(1.12,p.layer.extinction,f.core);
        f.veil += 0.17*f.anvil;
        f.peak = p.rain*wet;
        // Optional soft intra-cloud illumination, one pulse at most per 37 weather seconds.
        if (s.lightning && wet > 0)
        {
            const double delta = std::fmod(seconds+double(std::uint32_t(s.seed)%37),37.0)-18;
            f.flash = wet*std::exp(-delta*delta/0.48);
        }
    }
    else f.peak = p.rain;

    f.deck.baseKm *= s.altitudeScale;
    f.deck.depthKm *= s.depthScale;
    f.veil = Saturate(f.veil*s.highCoverScale);
    f.deck.cover = Saturate(f.deck.cover+s.coverBias);
    auto liquid = s.liquid;
    liquid.surfaceFog |= s.sky == Preset::CoastalFog;
    f.liquid = LiquidColumn::From(liquid,s.sky == Preset::MarineLayer);
    if (s.sky==Preset::MarineLayer)
    {
        f.deck.baseKm = f.liquid.base*0.001;
        f.deck.depthKm = f.liquid.depth*0.001;
        f.deck.cover = f.liquid.extinction>0 ? 1 : 0;
        // Only a shading weight. The volume reads extinction directly in 1/m.
        f.deck.extinction = 1-std::exp(-f.liquid.extinction*f.liquid.depth);
    }
    if (s.sky==Preset::CoastalFog) f.deck.cover = 0;
    f.peak *= s.rainScale;
    f.wind = {dx*s.speed,dy*s.speed,0};
    if (f.liquid.bankRadius>0)
    {
        f.liquid.bankX += f.wind.x*seconds*s.liquid.bankWind;
        f.liquid.bankY += f.wind.y*seconds*s.liquid.bankWind;
    }
    // A broken deck replaces a dry artistic layer and its veil. Storms, steady
    // rain and the measured marine layer keep their own cloud.
    if (s.broken.enabled && AcceptsBrokenDeck(s.sky))
    {
        f.broken = BrokenDeck::From(s.broken,s.seed,f.wind.x,f.wind.y,seconds);
        f.deck.baseKm = s.broken.baseMetres*0.001;
        f.deck.depthKm = s.broken.depthMetres*0.001;
        f.deck.cover = s.broken.cover;
        f.veil = 0;
    }
    out = f;
    return true;
}

// One millimetre on one square metre is one litre.
inline double RainLitres(double rateMmHour, double areaM2, double seconds)
{
    if (!(rateMmHour >= 0 && areaM2 >= 0 && seconds >= 0)) return 0;
    const double volume = rateMmHour*areaM2*seconds/3600;
    return std::isfinite(volume) ? volume : 0;
}
} // namespace OpenClouds

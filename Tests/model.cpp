#include "OpenCloudsForecast.h"
#include "CloudNoise.h"
#include <cassert>
#include <iostream>
#include <limits>

using namespace OpenClouds;
namespace
{
bool Near(double a, double b) { return std::abs(a-b) < 1e-8; }

Frame At(const Settings& settings, double seconds)
{
    Frame f;
    assert(Evaluate(settings,seconds,f));
    return f;
}

void NoiseBasis()
{
    using namespace OpenClouds::Noise;
    for (auto sample : {Shape,Weather})
    {
        double sum = 0, squares = 0;
        for (int i = -4096; i < 4096; ++i)
        {
            const Point q{0.0034*i,0.0042*i,0.00005*i};
            const Pixel a = sample(q), b = sample(q+Point{1,-1,2});
            assert(a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a);
            sum += a.r/255.;
            squares += a.r*a.r/(255.*255.);
        }
        const double mean = sum/8192, variance = squares/8192-mean*mean;
        assert(mean > 0.4 && mean < 0.6 && variance > 0.004 && variance < 0.04);
    }
}

void SunAndClock()
{
    Settings s;
    s.startHour = 0;
    s.dayOfYear = 81;
    s.daySeconds = 240;
    s.latitude = 0;
    assert(Near(At(s,0).sun.z,-1));
    assert(Near(At(s,60).sun.y,1));
    assert(Near(At(s,120).sun.z,1));
    assert(Near(At(s,180).sun.y,-1));
    assert(Near(At(s,240).hour,0));
    s.northDegrees = 90;
    assert(Near(At(s,60).sun.x,-1));
    s.daySeconds = 0;
    assert(Near(At(s,MaxSeconds).hour,0));
    for (int lat = -90; lat <= 90; lat += 5)
    for (int day = 1; day <= 366; day += 5)
    for (int h = 0; h < 24; ++h)
    {
        auto d = SunDirection(h,lat,day,31);
        assert(Near(d.x*d.x + d.y*d.y + d.z*d.z, 1));
    }
}

void Front()
{
    Settings s;
    s.sky = Preset::StormFront;
    s.heading = 0;
    s.speed = 10;
    const auto before = At(s,0);
    const auto growth = At(s,0.25*s.duration);
    const auto peak = At(s,0.55*s.duration);
    const auto after = At(s,0.81*s.duration);
    assert(before.deck.depthKm < growth.deck.depthKm && growth.deck.depthKm < peak.deck.depthKm);
    assert(growth.peak == 0 && after.anvil > after.core && after.peak < peak.peak);
    assert(growth.cellX < 0 && after.cellX > 0 && Near(peak.cellX,0) && Near(peak.cellY,0));
    assert(Near(peak.RainAt(0,0),36) && Near(peak.RainAt(0,0,0.25),9));
    assert(peak.RainAt(0,0,0) == 0 && peak.RainAt(0,s.radiusKm) == 0);
    assert(peak.RainAt(0,0) > peak.RainAt(0,0.8*s.radiusKm));
    assert(peak.RainBelow(0,0,0)==36 && peak.RainBelow(0,0,peak.deck.baseKm)==0);
    assert(peak.RainBelow(0,0,peak.deck.baseKm*.94)>0 && peak.RainBelow(0,0,peak.deck.baseKm*.94)<36);
    assert(peak.DropVelocity().z<0 && peak.DropVelocity().x*peak.wind.x>0);
    assert(after.RainAt(after.cellX,after.cellY) > after.RainAt(0,0));
    assert(At(s,MaxSeconds).peak == 0 && At(s,s.duration).anvil == 0);
    assert(At(s,0.55*s.duration).RainAt(0,0) == peak.RainAt(0,0));
    assert(peak.CloudShade(0,0) > peak.CloudShade(12,12));
    assert(Near(RainLitres(peak.peak,100,60),60));
    assert(Near(RainLitres(1,1,3600),1));
    s.rainScale = 0;
    assert(At(s,990).RainAt(0,0) == 0);
    s.sky = Preset::Nimbostratus;
    s.rainScale = 1;
    assert(At(s,700).RainAt(100,-100) == 7);
}

void ProfilesAndInvalidInputs()
{
    Settings s;
    for (unsigned i = 0; i < Profiles.size(); ++i)
    {
        s.sky = Preset(i);
        for (int time = 0; time <= 3600; ++time)
        {
            const Frame f = At(s,time);
            assert(f.deck.baseKm > 0 && f.deck.depthKm > 0 && f.deck.scaleKm > 0);
            assert(f.deck.cover >= 0 && f.deck.cover <= 1 && f.veil >= 0 && f.veil <= 1);
            assert(f.flash == 0 && f.peak >= 0 && f.RainAt(0,0) <= f.peak);
        }
    }
    s.lightning = true;
    assert(At(s,963).flash > 0.9);
    Frame held = At(s,957);
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    assert(!Evaluate(s,-1,held) && !Evaluate(s,nan,held) && !Evaluate(s,MaxSeconds+1,held));
    assert(held.seconds == 957 && held.RainAt(0,nan) == 0 && held.RainAt(0,0,nan) == 0);
    for (auto field : {&Settings::startHour, &Settings::daySeconds, &Settings::latitude,
        &Settings::northDegrees, &Settings::speed, &Settings::heading, &Settings::coverBias,
        &Settings::altitudeScale, &Settings::depthScale, &Settings::windShear,
        &Settings::highCoverScale, &Settings::rainScale, &Settings::radiusKm, &Settings::duration})
    {
        auto invalid = s;
        invalid.*field = nan;
        assert(!Valid(invalid));
        invalid.*field = std::numeric_limits<double>::infinity();
        assert(!Valid(invalid));
    }
    s.sky = Preset::Count;
    assert(!Valid(s));
}
}

int main()
{
    NoiseBasis();
    SunAndClock();
    Front();
    ProfilesAndInvalidInputs();
    std::cout << "Passed periodic texture, forecast, solar clock, local rain, replay and invalid input tests.\n";
}

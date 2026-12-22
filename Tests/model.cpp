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

void Scattering()
{
    for (int i=30; i<=300; ++i)
    {
        const auto phase = LiquidPhase(i*.1);
        const double g = phase.MeanCosine();
        assert(phase.peak < .999 && phase.peak > phase.broad && phase.broad > 0);
        assert(phase.weight > 0 && phase.weight < 1 && g > .82 && g < .89);
        for (double mu : {-.2,0.,1.e-8,.02,.25,.4,.67,.9,1.})
        {
            double last = 0;
            for (double tau : {0.,1.e-8,.04,.2,.5,1.,2.,5.,12.,20.,75.,300.,650.})
            {
                const auto a = SolarBudget(tau,g,mu);
                assert(a.reflected>=0 && a.direct>=0 && a.diffuse>=0);
                assert(Near(a.reflected+a.direct+a.diffuse,mu>0?1.:0.));
                if (mu>0) assert(Near(a.direct,std::exp(-tau/mu)));
                assert(a.reflected>=last);
                last = a.reflected;
            }
        }
    }
    // A low sun over a thin slab is the sensitive case. A separate Mie
    // random walk gives about 0.282 reflected for these inputs.
    const double g = LiquidPhase(9.2).MeanCosine();
    const auto thin = SolarBudget(.2,g,.1);
    assert(std::abs(thin.reflected-.282)<.019);
    for (double tau : {.001,.05,.64,2.,13.94,25.,80.})
    {
        double last = 1;
        for (int i=1; i<=1000; ++i)
        {
            const auto budget = SolarBudget(tau,g,i*.001);
            assert(budget.reflected<=last+1.e-9);
            last = budget.reflected;
        }
    }
    LiquidSettings s;
    s.surfaceFog=true;
    s.baseMetres=0;
    const auto C = LiquidColumn::From(s,true);
    assert(Near(C.ColumnLight(s,.8).direct,C.SunTransmission(0,.8)));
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

void FogTrack()
{
    LiquidSettings s;
    s.surfaceFog = true;
    const double track[] = {100, 200, 80};
    auto range = [&](double t, int n=3) {
        auto c = s;
        c.fogGramsM3 = s.FogMassAt(t,track,n,60);
        assert(c.Valid());
        return LiquidColumn::From(c,false).At(2).OpticalRangeMetres();
    };
    assert(Near(range(30,1),100.) && Near(range(0),100.) && Near(range(60),200.));
    assert(Near(range(120),80.) && Near(range(2.e8),80.) && Near(range(30),400./3));
    s.fogRadiusMicrons = 14;
    assert(Near(range(30),400./3));
    assert(s.FogMassAt(0,nullptr,0,0)==s.fogGramsM3);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (double bad : {0., -1., 4., 100001., nan, std::numeric_limits<double>::infinity()})
    {
        const double invalid[] = {200, bad};
        assert(s.FogMassAt(0,invalid,2,60)<0);
    }
    assert(s.FogMassAt(nan,track,3,60)<0 && s.FogMassAt(0,track,3,0)<0);
    assert(s.FogMassAt(0,track,257,60)<0 && s.FogMassAt(0,nullptr,1,60)<0);
}

void MovingFog()
{
    Settings s;
    s.sky = Preset::CoastalFog;
    s.speed = 8;
    s.heading = 0;
    s.liquid.bankRadius = 120;
    s.liquid.bankX = -120;
    s.liquid.bankWind = .5;
    const auto bank = At(s,30).liquid;
    const double k = bank.fogExtinction;
    assert(bank.bankX==0 && At(s,0).liquid.At(2).extinctionPerM==0);
    assert(At(s,60).liquid.At(2).extinctionPerM==0);
    assert(Near(bank.At(2,-60).extinctionPerM,k*.5625));
    assert(Near(bank.At(2,120).extinctionPerM,0));
    assert(Near(bank.OpticalDepth({-240,0,2},{240,0,2},480),k*120*16/15));
    assert(bank.OpticalDepth({-240,120,2},{240,120,2},480)==0);
    assert(Near(bank.OpticalDepth({0,0,-4},{0,0,300},304),k*76));
    assert(bank.SunTransmission({150,0,0},{-.8,0,.6})<1);
    assert(bank.SunTransmission({150,0,0},{.8,0,.6})==1);
    assert(At(s,MaxSeconds).liquid.At(1).waterGramsM3==0);

    // Independent, finely spaced midpoint integral over oblique segments,
    // including a near-horizontal path and a crossing through both layers.
    s.sky = Preset::MarineLayer;
    s.liquid.surfaceFog = true;
    s.liquid.baseMetres = 40;
    const auto both = At(s,30).liquid;
    for (double zEnd : {-100.,2.0000001,110.,285.,620.})
    {
        const MetrePoint a{-135,24,2}, b{105,-55,zEnd};
        const double dz = b.z-a.z;
        const double length = std::sqrt(240*240+79*79+dz*dz);
        double integral = 0;
        for (int i=0; i<50000; ++i)
        {
            const double t = (i+.5)/50000;
            integral += both.At(2+dz*t,a.x+240*t,a.y-79*t).extinctionPerM;
        }
        const auto tau = both.OpticalDepth(a,b,length);
        assert(Near(tau,integral*length/50000));
        assert(Near(tau,both.OpticalDepth(b,a,length)));
    }
    s.liquid.bankWind = 1.1;
    assert(!Valid(s));
    s.liquid.bankWind = 0;
    s.liquid.bankRadius = .2;
    assert(!Valid(s));
    s.liquid.bankRadius = 0;
    s.liquid.bankY = std::numeric_limits<double>::infinity();
    assert(!Valid(s));
}

void GrazingOptics()
{
    LiquidSettings input;
    input.baseMetres = 200;
    input.depthMetres = 1500;
    input.pathGramsM2 = 600;
    input.radiusMicrons = 3;
    input.surfaceFog = true;
    input.fogGramsM3 = 0.5;
    input.fogRadiusMicrons = 3;
    input.fogDepthMetres = 2000;
    assert(input.Valid());
    const auto both = LiquidColumn::From(input,true);

    // Compare with point samples at the ends and midpoint. Simpson's
    // rule is exact inside a single linear or cubic piece of the profile.
    const auto check = [](const LiquidColumn& column, double a, double b, double metres)
    {
        const auto at = [&](double z) { return column.At(z).extinctionPerM; };
        const double expected = metres*(at(a)+4*at(0.5*(a+b))+at(b))/6;
        assert(Near(column.OpticalDepth(a,b,metres),expected));
        assert(Near(column.OpticalDepth(b,a,metres),expected));
    };
    check(both,1998.5187116813681,1998.5187117980877,100000);
    input.surfaceFog = false;
    const auto deck = LiquidColumn::From(input,true);
    check(deck,1699.9995718296655,1699.9995719302326,100000);
    check(deck,1699.99,1699.99,100000);
    check(deck,1699.99,1699.990000001,100000);
    check(deck,200.01,200.010000001,100000);
    // Crossing a corner needs the two partial integrals, even on a shallow ray.
    for (double z : {200.,1655.,1700.,400.,2000.})
    {
        const double low = z-0.00002, high = z+0.00002;
        const auto tau = both.OpticalDepth(low,high,100000);
        assert(Near(tau,both.OpticalDepth(low,z,50000)+both.OpticalDepth(z,high,50000)));
    }
}

void Optics()
{
    Settings s;
    s.sky = Preset::MarineLayer;
    const Frame f = At(s,0);
    const auto& column = f.liquid;
    assert(Near(f.deck.baseKm,0.193) && Near(f.deck.depthKm,0.377));
    // Cloud 8 of Lu et al. (2007), using the reported 85.5 g/m^2 and 9.2 um.
    // This is a derived reference optical depth, not a measured transmission.
    const double tau = 13.940217391304348;
    assert(Near(column.OpticalDepth(-50,1000,1050),tau));
    assert(Near(column.OpticalDepth(1000,-50,2100),2*tau));
    assert(Near(column.SunTransmission(0,0.5),std::exp(-2*tau)));
    assert(column.SunTransmission(800,1)==1 && column.SunTransmission(800,0)==0);
    assert(column.At(193).waterGramsM3==0 && column.At(570).waterGramsM3==0);
    assert(column.At(527).waterGramsM3>column.At(250).waterGramsM3);
    assert(column.At(192).OpticalRangeMetres()==0);
    // Test independent quadrature, including the deck boundaries.
    for (auto [path, radius] : std::array<std::array<double,2>,4>{{
        {16.2,5.8}, {85.5,9.2}, {72.4,10.6}, {0,8}}})
    {
        s.liquid.pathGramsM2 = path;
        s.liquid.radiusMicrons = radius;
        auto layer = At(s,0).liquid;
        double grams = 0, sum = 0;
        for (int i=0; i<10000; ++i)
        {
            const auto point = layer.At(layer.base+(i+0.5)*layer.depth/10000.);
            grams += point.waterGramsM3 * layer.depth/10000.;
            sum += point.extinctionPerM * layer.depth/10000.;
        }
        assert(Near(grams,path));
        assert(Near(sum,1.5*path/radius));
    }

    s.sky = Preset::CoastalFog;
    const auto fog = At(s,0).liquid;
    const auto point = fog.At(2);
    // C-FOG event C3. Compute via SI rather than duplicating the implementation.
    const double beta = 3*2*0.000038/(4*1000*6.4e-6);
    const double range = -std::log(0.05)/beta;
    assert(Near(point.extinctionPerM,beta) && Near(point.OpticalRangeMetres(),range));
    assert(Near(std::exp(-fog.OpticalDepth(2,2,range)),0.05));
    assert(Near(fog.OpticalDepth(2,2+1.e-10,10),10*beta));
    assert(Near(fog.OpticalDepth(0,120,120),beta*72));
    assert(fog.At(120).waterGramsM3==0 && fog.OpticalDepth(2,2,0)==0);
    assert(fog.At(2).waterGramsM3==fog.At(-1).waterGramsM3);

    s = Settings{};
    s.sky = Preset::MarineLayer;
    s.liquid.surfaceFog = true;
    s.liquid.fogDepthMetres = 380;
    auto both = At(s,0).liquid;
    assert(Near(both.OpticalDepth(0,900,900),tau+beta*380*.6));
    assert(Near(both.OpticalDepth(0,260,260)+both.OpticalDepth(260,900,640),
                both.OpticalDepth(900,0,900)));
    assert(both.At(220).extinctionPerM>column.At(220).extinctionPerM);
    s.liquid.radiusMicrons *= 2;
    assert(Near(At(s,0).liquid.extinction*2,both.extinction));
    assert(Near(At(s,0).liquid.meanGramsM3,both.meanGramsM3));
    for (auto field : {&LiquidSettings::baseMetres,&LiquidSettings::depthMetres,&LiquidSettings::pathGramsM2,
        &LiquidSettings::radiusMicrons,&LiquidSettings::relief,&LiquidSettings::fogGramsM3,
        &LiquidSettings::fogRadiusMicrons,&LiquidSettings::fogDepthMetres})
    {
        auto invalid = s;
        invalid.liquid.*field = std::numeric_limits<double>::quiet_NaN();
        assert(!Valid(invalid));
        invalid.liquid.*field = -1;
        assert(!Valid(invalid));
        invalid.liquid.*field = std::numeric_limits<double>::infinity();
        assert(!Valid(invalid));
    }
    s.liquid.pathGramsM2 = 550;
    s.liquid.depthMetres = 100;
    assert(!Valid(s));
    const auto dry = At(Settings{},0);
    assert(dry.liquid.OpticalDepth(-5,6000,10000)==0);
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

// The analytic counterpart is a plane-parallel or fully covered layer. Area
// statistics cover the whole repeat. Shadows use the same query as the sky.
void BrokenCloud()
{
    assert(SunField::Get().Checksum() == 0xe0350a75u);
    assert(Near(SunField::Get().At(0.2,0.7),SunField::Get().At(3.2,-1.3)));

    Settings s;
    s.sky = Preset::Stratocumulus;
    s.daySeconds = 0;
    const Frame plain = At(s,600);
    assert(!plain.broken.active);
    s.broken.enabled = true;
    const Frame f = At(s,600);
    const auto& d = f.broken;
    assert(d.active && f.veil == 0 && Near(f.deck.baseKm,1.2) && Near(f.deck.depthKm,0.45));
    assert(f.CloudShade(0,0) == 0 && Near(f.sun.z,plain.sun.z) && Near(f.RainAt(0,0),0));
    for (int i=0; i<int(Preset::Count); ++i)
    {
        s.sky = Preset(i);
        assert(At(s,600).broken.active == AcceptsBrokenDeck(s.sky));
    }
    s.sky = Preset::Stratocumulus;

    // Limits of the direct beam.
    const Direction sun = f.sun;
    assert(sun.z > 0.1);
    assert(d.SunTransmission(0,0,d.base+d.depth,sun.x,sun.y,sun.z) == 1);
    assert(d.SunTransmission(0,0,0,1,0,0) == 0 && d.SunTransmission(0,0,0,0,0,-1) == 0);
    assert(d.SunTransmission(0,0,0,std::sqrt(1-1e-4),0,0.01) == 0);
    assert(BrokenDeck{}.SunTransmission(0,0,0,0,0,1) == 1);
    auto extreme = s;
    extreme.broken.cover = 0;
    assert(At(extreme,0).broken.SunTransmission(50,60,0,0,0,1) == 1);

    extreme.broken.hazeRangeMetres = 1000;
    assert(Near(At(extreme,0).broken.haze,std::log(20.)/2000));

    // Requested area, vertical depth and the view from the ground.
    constexpr int n = 240;
    for (double cover : {0.1,0.3,0.6,0.75,0.9})
    {
        auto test = s;
        test.broken.cover = cover;
        const auto deck = At(test,0).broken;
        double deepest = 0, mean = 0;
        int covered = 0;
        for (int j=0; j<n; ++j)
        for (int i=0; i<n; ++i)
        {
            const double x = (i+0.37)*deck.repeat/n, y = (j+0.61)*deck.repeat/n;
            const double tau = deck.SlantDepth(x,y,0,0,0,1);
            covered += tau >= 1;
            deepest = std::max(deepest,tau);
            mean += deck.SunTransmission(x,y,0,sun.x,sun.y,sun.z);
        }
        assert(std::abs(covered/double(n*n)-cover) < 0.003);
        // Sparse decks never reach the full depth. Dense ones do.
        const double most = std::min(1.,(1-deck.threshold)/BrokenDeck::Rim);
        const double peak = test.broken.opticalDepth*BrokenDeck::Column(most)/BrokenDeck::Column(1);
        assert(deepest <= peak+1e-9 && deepest > 0.93*peak);
        assert(cover < 0.25 ? peak < 0.9*test.broken.opticalDepth : cover < 0.35 || Near(deepest,test.broken.opticalDepth));
        assert(std::abs(mean/(n*n)-deck.MeanTransmission(sun.x,sun.y,sun.z)) < 0.03);
    }
    // Sides hide some gaps from below. The default is broken, 5/8 to 7/8 of the dome.
    int seen = 0, rays = 0;
    for (int k=0; k<60; ++k)
    for (int e=0; e<20; ++e)
    for (int a=0; a<36; ++a)
    {
        const double z = std::sin((10+80*(e+0.5)/20)*Radians), r = std::sqrt(1-z*z), q = a*10*Radians;
        const int weight = int(1000*r);
        rays += weight;
        if (d.SlantDepth(k*2917.,k*k*631.,0,r*std::cos(q),r*std::sin(q),z) >= 1) seen += weight;
    }
    assert(seen > 0.625*rays && seen < 0.875*rays);

    double worst = 0;
    int lit = 0, dark = 0;
    for (int i=0; i<400; ++i)
    {
        const double x = i*37.1-4000, y = 5000-i*61.3;
        const double t = d.SunTransmission(x,y,0,sun.x,sun.y,sun.z);
        assert(t >= 0 && t <= 1);
        lit += t > 0.7;
        dark += t < 0.3;
        // The pattern repeats, and a shadow lies z cot(e) from its cloud.
        assert(std::abs(t-d.SunTransmission(x-d.repeat,y+2*d.repeat,0,sun.x,sun.y,sun.z)) < 1e-7);
        const double z = 700, reach = z/sun.z;
        assert(std::abs(t-d.SunTransmission(x+sun.x*reach,y+sun.y*reach,z,sun.x,sun.y,sun.z)) < 1e-7);
        // With a still sun the light moves over the ground at the wind speed.
        const double later = 1000;
        const auto next = At(s,600+later).broken;
        assert(std::abs(t-next.SunTransmission(x+f.wind.x*later,y+f.wind.y*later,0,sun.x,sun.y,sun.z)) < 1e-6);
        // Transmission along the ray inside the cloud never falls towards the sun.
        double last = 0;
        for (int k=0; k<=9; ++k)
        {
            const double h = d.base+d.depth*k/9, r = h/sun.z;
            const double inside = d.SunTransmission(x+sun.x*r,y+sun.y*r,h,sun.x,sun.y,sun.z);
            worst = std::max(worst,last-inside);
            last = inside;
        }
        assert(last == 1);
    }
    assert(lit > 40 && dark > 40 && worst < 0.05);

    // Exact replay in any order, including the last valid second.
    const auto end = At(s,MaxSeconds).broken;
    At(s,3);
    const auto again = At(s,MaxSeconds).broken;
    assert(end.driftX == again.driftX && end.driftY == again.driftY);
    assert(end.driftX >= 0 && end.driftX < 1 && end.driftY >= 0 && end.driftY < 1);
    auto other = s;
    other.seed = s.seed+1;
    assert(At(other,600).broken.driftX != d.driftX);

    for (auto field : {&BrokenSettings::cover,&BrokenSettings::baseMetres,&BrokenSettings::depthMetres,
        &BrokenSettings::opticalDepth,&BrokenSettings::repeatMetres,&BrokenSettings::hazeRangeMetres})
        for (double bad : {std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-1.,1e9})
        {
            auto invalid = s;
            invalid.broken.*field = bad;
            assert(!Valid(invalid));
            invalid.broken.enabled = false;
            assert(Valid(invalid) && !At(invalid,0).broken.active);
        }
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
    s.sky = Preset::StormFront;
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
    Scattering();
    Optics();
    GrazingOptics();
    MovingFog();
    FogTrack();
    Front();
    BrokenCloud();
    ProfilesAndInvalidInputs();
    std::cout << "Passed liquid optics, periodic texture, broken cloud, forecast, solar clock, local rain, replay and invalid input tests.\n";
}

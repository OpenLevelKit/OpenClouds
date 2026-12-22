// A broken water cloud deck with one horizontal field for every consumer.
// The volume, the ground light, the shafts and the CPU query all evaluate the
// functions here or their copy in Tools/Shading/Sunlit.hlsl. Distances are m.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace OpenClouds
{
struct BrokenSettings
{
    bool enabled = false;
    double cover = 0.60;         // Plan area with a vertical optical depth of at least one.
    double baseMetres = 1200;
    double depthMetres = 450;    // Tallest cloud. Thin edges stay shallower.
    double opticalDepth = 14;    // Vertical, through the thickest cloud.
    double repeatMetres = 12000; // The pattern tiles at this distance.
    double hazeRangeMetres = 50000; // 5% direct transmission below the base, at least 2000. Zero removes it.

    bool Valid() const
    {
        // The other values have no effect until the deck is enabled.
        return !enabled || (cover >= 0 && cover <= 1 && baseMetres >= 100 && baseMetres <= 6000 &&
            depthMetres >= 50 && depthMetres <= 1500 && opticalDepth >= 2 && opticalDepth <= 80 &&
            repeatMetres >= 4000 && repeatMetres <= 60000 &&
            hazeRangeMetres >= 0 && hazeRangeMetres <= 200000);
    }
};

// Periodic field with a uniform histogram. A threshold at 1-c selects exactly
// the fraction c of the area. Levels are multiples of 1/2048, which a 16 bit
// float stores without rounding, so the texture and this array are identical.
class SunField
{
public:
    static constexpr int Size = 512;
    static constexpr int Levels = 2048;

    static const SunField& Get()
    {
        static const SunField Field;
        return Field;
    }
    double Texel(int x, int y) const { return double(cells[Index(x,y)])/Levels; }
    // Bilinear with wrapping, matching a texture sample of mip zero.
    double At(double u, double v) const
    {
        const double x = (u-std::floor(u))*Size-0.5, y = (v-std::floor(v))*Size-0.5;
        const int i = int(std::floor(x)), j = int(std::floor(y));
        const double a = x-i, b = y-j;
        return (Texel(i,j)*(1-a)+Texel(i+1,j)*a)*(1-b)+(Texel(i,j+1)*(1-a)+Texel(i+1,j+1)*a)*b;
    }
    std::uint32_t Checksum() const
    {
        std::uint32_t h = 2166136261u;
        for (auto c : cells) { h = (h^(c&255u))*16777619u; h = (h^(c>>8u))*16777619u; }
        return h;
    }

private:
    std::vector<std::uint16_t> cells;

    static std::size_t Index(int x, int y)
    {
        return std::size_t(y&(Size-1))*Size+std::size_t(x&(Size-1));
    }
    static std::uint32_t Hash(int x, int y, int repeat, std::uint32_t salt)
    {
        const auto wrap = [repeat](int i) { return std::uint32_t((i%repeat+repeat)%repeat); };
        std::uint32_t h = (wrap(x)*0x8da6b343u)^(wrap(y)*0xd8163841u)^(salt*0xcb1ab31fu);
        h = (h^(h>>16))*0x7feb352du;
        h = (h^(h>>15))*0x846ca68bu;
        return h^(h>>16);
    }
    static double Value(double x, double y, int repeat, std::uint32_t salt)
    {
        x *= repeat; y *= repeat;
        const int i = int(std::floor(x)), j = int(std::floor(y));
        const auto smooth = [](double t) { return t*t*t*(t*(6*t-15)+10); };
        const double u = smooth(x-i), v = smooth(y-j);
        const auto at = [&](int a, int b) { return Hash(a,b,repeat,salt)/4294967295.0; };
        const double p = at(i,j)+(at(i+1,j)-at(i,j))*u, q = at(i,j+1)+(at(i+1,j+1)-at(i,j+1))*u;
        return p+(q-p)*v;
    }
    // Rounded lobes around one jittered point per cell.
    static double Lobes(double x, double y, int repeat, std::uint32_t salt)
    {
        x *= repeat; y *= repeat;
        const int i = int(std::floor(x)), j = int(std::floor(y));
        double best = 2;
        for (int b=-1; b<=1; ++b)
        for (int a=-1; a<=1; ++a)
        {
            const auto h = Hash(i+a,j+b,repeat,salt);
            const double dx = i+a+0.08+0.84*(h&1023u)/1023.-x, dy = j+b+0.08+0.84*((h>>10)&1023u)/1023.-y;
            best = std::min(best,dx*dx+dy*dy);
        }
        return 1-std::sqrt(best);
    }
    SunField() : cells(std::size_t(Size)*Size)
    {
        const int count = Size*Size;
        std::vector<std::int32_t> key(cells.size());
        for (int y=0; y<Size; ++y)
        for (int x=0; x<Size; ++x)
        {
            double u = (x+0.5)/Size, v = (y+0.5)/Size;
            u += 0.030*(Value(u,v,7,1)-0.5);
            v += 0.030*(Value(u,v,7,2)-0.5);
            const double f = 0.52*Value(u,v,5,3)+0.24*Value(u,v,11,4)+0.30*Lobes(u,v,12,5)+
                0.15*Lobes(u,v,27,6)+0.07*Lobes(u,v,58,7);
            key[std::size_t(y)*Size+x] = std::int32_t(std::lround(f*16777216));
        }
        // Integer keys with the index as a tie break keep the order total.
        std::vector<std::int32_t> order(cells.size());
        std::iota(order.begin(),order.end(),0);
        std::sort(order.begin(),order.end(),[&](int a, int b)
            { return key[a]!=key[b] ? key[a]<key[b] : a<b; });
        for (int i=0; i<count; ++i)
            cells[std::size_t(order[std::size_t(i)])] = std::uint16_t(std::int64_t(i)*Levels/count);
    }
};

struct BrokenDeck
{
    // The number of heights is part of the definition, like a constant. The
    // shaders use the same heights, so agreement never depends on refinement.
    static constexpr int Heights = 12;
    // Width of the cloud rim as a fraction of the field's area ranking.
    static constexpr double Rim = 0.34;
    static constexpr double MinSun = 0.02;

    bool active = false;
    double cover = 0, base = 0, depth = 1, repeat = 1;
    double threshold = 0, extinction = 0; // Per metre, for the unit profile.
    double driftX = 0, driftY = 0;        // Wrapped offset in repeats.
    double haze = 0;                      // Per metre, between the ground and the base.

    static double Ramp(double a, double b, double x)
    {
        const double t = std::clamp((x-a)/(b-a),0.,1.);
        return t*t*(3-2*t);
    }
    // Relative extinction at rank mass m and height h, both from zero to one.
    // Thin cloud is shallow. Liquid water increases with height above a flat base.
    static double Shape(double m, double h)
    {
        const double top = 0.30+0.70*m;
        return std::min(1.,3*m)*Ramp(0,0.07,h)*(1-Ramp(top-0.26,top,h))*(0.45+0.55*h);
    }
    static double Column(double m)
    {
        double sum = 0;
        for (int i=0; i<Heights; ++i) sum += Shape(m,(i+0.5)/Heights);
        return sum/Heights;
    }
    static BrokenDeck From(const BrokenSettings& s, int seed, double windX, double windY, double seconds)
    {
        BrokenDeck d;
        d.haze = 0;
        if (!s.enabled) return d;
        d.active = true;
        d.cover = s.cover;
        d.base = s.baseMetres;
        d.depth = s.depthMetres;
        d.repeat = s.repeatMetres;
        d.haze = s.hazeRangeMetres>0 ? std::log(20.)/std::max(2000.,s.hazeRangeMetres) : 0;
        static const double Unit = Column(1);
        d.extinction = s.cover>0 ? s.opticalDepth/(s.depthMetres*Unit) : 0;
        // Find the mass whose vertical optical depth is one.
        double lo = 0, hi = 1;
        for (int i=0; i<40; ++i)
        {
            const double mid = 0.5*(lo+hi);
            (Column(mid)*s.opticalDepth/Unit<1 ? lo : hi) = mid;
        }
        d.threshold = 1-s.cover-Rim*hi;
        // Independent whole texel offsets for the seed. Wrap in double precision.
        std::uint32_t h = std::uint32_t(seed)*747796405u+2891336453u;
        h = ((h>>((h>>28u)+4u))^h)*277803737u;
        h = (h>>22u)^h;
        const auto wrap = [](double x) { return x-std::floor(x); };
        d.driftX = wrap(windX*seconds/s.repeatMetres+double(h%SunField::Size)/SunField::Size);
        d.driftY = wrap(windY*seconds/s.repeatMetres+double((h>>12u)%SunField::Size)/SunField::Size);
        return d;
    }
    double Mass(double x, double y) const
    {
        return std::clamp((SunField::Get().At(x/repeat-driftX,y/repeat-driftY)-threshold)/Rim,0.,1.);
    }
    double ExtinctionAt(double x, double y, double z) const
    {
        const double h = (z-base)/depth;
        return active && h>0 && h<1 ? extinction*Shape(Mass(x,y),h) : 0;
    }
    // Along the direction (dx,dy,dz) towards the sun, from a point to the top.
    double SlantDepth(double x, double y, double z, double dx, double dy, double dz) const
    {
        if (!active || extinction<=0 || z>=base+depth) return 0;
        const double low = std::max(0.,(z-base)/depth), step = (1-low)/Heights;
        double sum = 0;
        for (int i=0; i<Heights; ++i)
        {
            const double h = low+(i+0.5)*step, reach = (base+h*depth-z)/dz;
            sum += Shape(Mass(x+dx*reach,y+dy*reach),h);
        }
        return extinction*depth*step*sum/dz;
    }
    // Unscattered direct beam through this deck alone. The sun is a point.
    double SunTransmission(double x, double y, double z, double dx, double dy, double dz) const
    {
        if (!(dz>0)) return 0;
        if (!active || extinction<=0 || z>=base+depth) return 1;
        if (dz<MinSun) return 0;
        return std::exp(-SlantDepth(x,y,z,dx,dy,dz));
    }
    // Average over the whole repeat at the ground, from a fixed 24 by 24 grid.
    double MeanTransmission(double dx, double dy, double dz) const
    {
        constexpr int Side = 24;
        double sum = 0;
        for (int j=0; j<Side; ++j)
            for (int i=0; i<Side; ++i)
                sum += SunTransmission(repeat*((i+0.5)/Side+driftX),repeat*((j+0.5)/Side+driftY),0,dx,dy,dz);
        return sum/(Side*Side);
    }
};
} // namespace OpenClouds

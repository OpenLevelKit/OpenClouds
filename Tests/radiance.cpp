// Offline reference for the light leaving a cloud in chosen directions. Photon
// walks through a level slab, with an estimate towards each viewer at every
// scattering event. Shares no transport code with the renderer.
// Input: angle count, photons, seed. Rows of angle in radians and phase per sr.
// Then depth, sine of solar elevation, and polar angle of light towards a viewer
// in the plane of the sun, measured from straight down, repeated.
// Output: radiance per unit of irradiance on a surface facing the sun.
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

int main()
{
    int nodes=0, count=0;
    unsigned seed=0;
    if (!(std::cin>>nodes>>count>>seed) || nodes<100 || nodes>100000 || count<1000 || count>100000000) return 2;
    std::vector<double> angle(nodes), phase(nodes), cdf(nodes);
    for (int i=0; i<nodes; ++i)
        if (!(std::cin>>angle[i]>>phase[i]) || !(phase[i]>0) || (i && angle[i]<=angle[i-1])) return 2;
    for (int i=1; i<nodes; ++i)
        cdf[i]=cdf[i-1]+std::numbers::pi*(phase[i-1]*std::sin(angle[i-1])+phase[i]*std::sin(angle[i]))*(angle[i]-angle[i-1]);
    if (std::abs(cdf.back()-1)>.01) return 2;
    const double total=cdf.back();
    const auto value=[&](double c)
    {
        const double a=std::acos(std::clamp(c,-1.,1.));
        const auto i=std::clamp<std::ptrdiff_t>(std::upper_bound(angle.begin(),angle.end(),a)-angle.begin(),1,nodes-1);
        const double t=std::clamp((a-angle[i-1])/(angle[i]-angle[i-1]),0.,1.);
        return std::exp((1-t)*std::log(phase[i-1])+t*std::log(phase[i]))/total;
    };
    std::cout<<std::setprecision(8);
    double depth, sun, polar;
    while (std::cin>>depth>>sun>>polar)
    {
        if (!(depth>0 && depth<=200 && sun>0 && sun<=1) || std::abs(std::cos(polar))<.02) return 2;
        std::mt19937 rng(seed);
        const auto unit=[&]{return (double(rng())+.5)/4294967296.;};
        const double vx=std::sin(polar), vz=std::cos(polar);
        double sum=0;
        for (int photon=0; photon<count; ++photon)
        {
            double x=std::sqrt(1-sun*sun), y=0, down=sun, z=0;
            for (int event=0;; ++event)
            {
                if (event==1000000) return 3;
                z-=down*std::log(unit());
                if (z<=0 || z>=depth) break;
                sum+=value(x*vx+down*vz)*std::exp(-(vz>0 ? depth-z : z)/std::abs(vz))/std::abs(vz);
                const double pick=unit()*total;
                const auto i=std::clamp<std::ptrdiff_t>(std::upper_bound(cdf.begin(),cdf.end(),pick)-cdf.begin(),1,nodes-1);
                const double a=angle[i-1]+(angle[i]-angle[i-1])*(pick-cdf[i-1])/std::max(1.e-300,cdf[i]-cdf[i-1]);
                const double c=std::cos(a), s=std::sin(a), phi=2*std::numbers::pi*unit();
                const double p=std::cos(phi)*s, q=std::sin(phi)*s, side=std::sqrt(std::max(1.e-12,1-down*down));
                const double nx=x*c+(x*down*p-y*q)/side, ny=y*c+(y*down*p+x*q)/side, nd=down*c-side*p;
                const double norm=1/std::sqrt(nx*nx+ny*ny+nd*nd);
                x=nx*norm; y=ny*norm; down=nd*norm;
            }
        }
        std::cout<<sun*sum/count<<std::endl;
    }
    return std::cin.eof() ? 0 : 1;
}

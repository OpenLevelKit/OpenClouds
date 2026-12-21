// Offline, independent transport check. A plane-parallel homogeneous slab is
// equivalent to any vertical profile in optical coordinates for a fixed phase.
#include "OpenCloudsScattering.h"
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

int main()
{
    int count = 0, nodes = 0;
    double radius = 0;
    if (!(std::cin >> radius >> count >> nodes) || !(radius>=3 && radius<=30) ||
        count<1000 || count>10000000 || nodes<2 || nodes>10000) return 2;
    std::vector<double> cdf(nodes), cosine(nodes);
    double sum = 0;
    for (int i=0; i<nodes; ++i)
    {
        double weight = 0;
        if (!(std::cin >> cosine[i] >> weight) || std::abs(cosine[i])>1 || !(weight>=0)) return 2;
        sum += weight;
        cdf[i] = sum;
    }
    if (std::abs(sum-1)>.01) return 2;
    for (auto& entry : cdf) entry /= sum;

    // Use open-unit-interval variates and the same random stream across runs.
    std::mt19937 rng(83923);
    const auto unit = [&](){ return (double(rng())+.5)/4294967296.; };
    std::cout << std::setprecision(12);
    double depth, mu;
    while (std::cin >> depth >> mu)
    {
        if (!(depth>0 && depth<=100 && mu>0 && mu<=1)) return 2;
        int reflected = 0, direct = 0;
        for (int photon=0; photon<count; ++photon)
        {
            double z = 0, down = mu;
            for (int event=0;; ++event)
            {
                if (event==1000000) return 3; // Never count an unfinished path.
                z -= down*std::log(unit());
                if (z<=0) { ++reflected; break; }
                if (z>=depth) { if (!event) ++direct; break; }
                const auto bin = std::lower_bound(cdf.begin(),cdf.end(),unit())-cdf.begin();
                const double c = cosine[bin];
                const double phi = 2*std::numbers::pi*unit();
                const double transverse = std::sqrt(std::max(0.,(1-down*down)*(1-c*c)));
                down = std::clamp(down*c+transverse*std::cos(phi),-1.,1.);
            }
        }
        const auto g = OpenClouds::LiquidPhase(radius).MeanCosine();
        const auto model = OpenClouds::SolarBudget(depth,g,mu);
        std::cout << double(reflected)/count << ' ' << double(direct)/count << ' '
                  << model.reflected << ' ' << model.direct << ' ' << g << '\n';
    }
    return std::cin.eof() ? 0 : 1;
}

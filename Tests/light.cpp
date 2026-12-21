// Drive the shipping phase function and transport budget from external samples.
#include "OpenCloudsScattering.h"
#include <iomanip>
#include <iostream>

int main()
{
    std::cout << std::setprecision(15);
    double radius=0, tau=0, mu=0;
    while (std::cin >> radius >> tau >> mu)
    {
        if (!(radius>=3 && radius<=30 && tau>=0 && mu>=0 && mu<=1)) return 2;
        const auto p = OpenClouds::LiquidPhase(radius);
        const auto light = OpenClouds::SolarBudget(tau,p.MeanCosine(),mu);
        std::cout << p.peak << ' ' << p.broad << ' ' << p.weight << ' '
                  << light.reflected << ' ' << light.direct << ' ' << light.diffuse << '\n';
    }
    return std::cin.eof() ? 0 : 1;
}

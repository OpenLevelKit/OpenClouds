// Batch driver for Tools/check_profiles.py. No netCDF library is linked into the game.
#include "OpenCloudsOptics.h"
#include <iomanip>
#include <iostream>

int main()
{
    using namespace OpenClouds;
    std::cout << std::setprecision(15);
    LiquidSettings input;
    int bins = 0;
    while (std::cin >> input.baseMetres >> input.depthMetres >> input.pathGramsM2 >> input.radiusMicrons >> bins)
    {
        if (!input.Valid() || bins<1 || bins>1000) return 2;
        const auto layer = LiquidColumn::From(input,true);
        const auto depth = input.depthMetres;
        std::cout << layer.OpticalDepth(input.baseMetres,input.baseMetres+depth,depth);
        input.radiusMicrons = LiquidSettings{}.radiusMicrons;
        const auto fixed = LiquidColumn::From(input,true);
        std::cout << ' ' << fixed.OpticalDepth(input.baseMetres,input.baseMetres+depth,depth);
        for (int i=0; i<bins; ++i)
        {
            const double a = input.baseMetres+depth*i/bins;
            const double b = input.baseMetres+depth*(i+1)/bins;
            std::cout << ' ' << layer.OpticalDepth(a,b,depth/bins);
        }
        std::cout << '\n';
    }
    return std::cin.eof() ? 0 : 1;
}

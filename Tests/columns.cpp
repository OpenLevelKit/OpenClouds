// Batch driver for the profile and visibility studies. No data files are linked into the game.
#include "OpenCloudsOptics.h"
#include <iomanip>
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    using namespace OpenClouds;
    std::cout << std::setprecision(15);
    LiquidSettings input;
    if (argc == 2 && std::string_view(argv[1]) == "--fog")
    {
        input.surfaceFog = true;
        while (std::cin >> input.fogGramsM3 >> input.fogRadiusMicrons)
        {
            if (!input.Valid() || input.fogGramsM3<=0) return 2;
            const auto sample = LiquidColumn::From(input,false).At(2);
            input.fogRadiusMicrons = LiquidSettings{}.fogRadiusMicrons;
            const auto fixed = LiquidColumn::From(input,false).At(2);
            std::cout << sample.OpticalRangeMetres() << ' ' << fixed.OpticalRangeMetres() << '\n';
        }
        return std::cin.eof() ? 0 : 1;
    }
    if (argc != 1) return 2;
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

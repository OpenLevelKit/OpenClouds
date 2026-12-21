#pragma once

#include "Math/Color.h"
#include <cmath>

namespace OpenClouds::Private
{
inline FLinearColor Four(double X, double Y, double Z = 0, double W = 0)
{
    return FLinearColor(float(X),float(Y),float(Z),float(W));
}

inline double Wrap(double X) { return X-std::floor(X); }
}

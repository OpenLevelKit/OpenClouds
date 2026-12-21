#pragma once

#include <cmath>
#include <numbers>

namespace CloudLab
{
// One coordinated right turn over the flat centre of the valley. Clock in
// simulated seconds, position in metres and angles in degrees. Use the same
// closed path for interactive playback, stills, seeks and the filmed pass.
inline constexpr double LapSeconds = 192;
inline constexpr double FlightRate = 3;
inline constexpr double EyeYaw = 109;
inline constexpr double EyePitch = -6;

struct RoutePoint
{
    double X, Y, Height, Heading, Climb, Bank;
};

inline RoutePoint Fly(double Seconds, double HeldAltitude = -1)
{
    constexpr double R = 1560, Rad = std::numbers::pi/180, W = 360*Rad/LapSeconds;
    constexpr double Speed = W*R;
    const double T = std::fmod(Seconds,LapSeconds)*W;
    const double Heading = T-189*Rad;
    const double Z = HeldAltitude>=0 ? HeldAltitude : 460+390*std::cos(T);
    const double Vz = HeldAltitude>=0 ? 0 : -390*W*std::sin(T);
    return {R*std::sin(Heading),-R*std::cos(Heading),Z,Heading/Rad,
            std::atan2(Vz,Speed)/Rad,std::atan(Speed*W/9.80665)/Rad};
}
}

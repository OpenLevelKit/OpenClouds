#pragma once

namespace CloudLab
{
// PaCE 2022 v3, Doulgeris et al., https://doi.org/10.5281/zenodo.19220993
// FD12P observations in metres, 27 September 2022 at 07:20–07:50 in the data table.
// Minute subset formatted as integers. CC BY 4.0, https://creativecommons.org/licenses/by/4.0/
inline constexpr double PallasRanges[] = {
    90, 100, 100, 110, 120, 120, 120, 140, 140, 160,
    180, 160, 170, 160, 170, 200, 210, 220, 260, 270,
    260, 300, 360, 390, 440, 470, 670, 740, 730, 740, 860
};
}

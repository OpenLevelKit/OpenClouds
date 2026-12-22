# From a droplet to a sight line

For the angular scattering fit, sunlight results and surface measurements, read [Where the light goes](Scattering.md).

Use **MarineLayer** for a stratocumulus deck with a measured water path. Choose **CoastalFog** for surface fog under a clear sky, or enable **Liquid → Surface Fog** with any weather preset. Distances are relative to the sky actor. Positive Z points up. A landscape above the fog top stays clear.

## What the numbers mean

A liquid droplet intercepts and scatters visible light. A beam loses direct energy even when the light that scattered out of it illuminates another part of the cloud. That is why the horizon can disappear while the inside of a cloud looks bright.

For water droplets large compared with visible wavelengths, use an extinction efficiency near two and a water density of 1,000 kg/m³. The ratio of the third to second moments of the radius distribution gives the effective radius. Dividing extinction cross section by mass gives the following approximation.

```text
extinction [1/m]  = 1.5 × liquid water content [g/m³] / effective radius [µm]
optical depth     = integral of extinction along the ray [m]
direct fraction   = exp(−optical depth)
optical range [m] = ln(20) / extinction [1/m]    in a homogeneous layer
```

See [NASA CERES, section 4.3](https://ceres.larc.nasa.gov/documents/ATBD/pdf/r2_2/ceres-atbd2.2-s4.3.pdf), the [Cloudnet optical depth retrieval](https://actris-cloudnet.github.io/cloudnetpy/_modules/products/cod.html) and the [UK Met Office definition of optical range](https://weather.metoffice.gov.uk/guides/observations/how-we-measure-visibility). Optical range uses 5% direct transmission. It is distinct from whether a player can pick out a particular object against its surroundings.

## Two field references

**A marine flight.** Cloud 8 in [Lu et al. (2007), MASE, Table 1](https://doi.org/10.1029/2006JD007985) gives a base of 193 m and a top of 570 m. Use the cloud-only retrievals, 85.5 g/m² total path and 9.2 µm effective radius. In a plane-parallel approximation, the 377 m layer has a column mean of 0.227 g/m³ and vertical optical depth 13.94. The paper reports separate in-cloud samples and integrated paths. Integrating the path avoids treating the sampled in-cloud mean as uniform over the whole thickness.

The [reference column](../Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsOptics.h) grows linearly with normalized height to 97% of the depth, then fades smoothly across a thin cap. Both portions together integrate to exactly the supplied liquid path. This approximates the [adiabatic layer model](https://faculty.washington.edu/robwood2/wordpress/wp-content/uploads/2014/06/optical_depth_relations.pdf). The shape of the inversion and the width of the cap are modelling choices. Increasing depth at fixed water path spreads the same mass over a thicker layer. Doubling radius halves optical depth at fixed path.

**A fog bank.** [Wang et al. (2021), C-FOG event C3, Table 1](https://doi.org/10.1007/s10546-021-00675-5) report 0.038 g/m³ and 6.4 µm. This gives 0.00890625 per metre and an estimated 336.36 m optical range. Those outputs are calculated from event means. Real fog varies over space and time. We choose a 120 m top for the sample. Liquid stays uniform up to 20% of that height and below the origin. A cubic curve fades it to zero at the top. The two liquid layers add extinction where they overlap.

If you know the **distance**, set [Fog Ranges Metres](Visibility.md). The PaCE comparison there measures how far the same droplet calculation can miss real horizontal visibility. The airstrip replays an observed clearing.

## Put a fog bank across a road, river or runway

Set **Fog Bank Radius Metres** to zero for a uniform layer. To limit its horizontal extent, enter a radius from 1 to 50,000 m. Set **Fog Bank Centre Metres** to an XY offset from the sky origin. The same vertical profile applies within the bank. A smooth horizontal taper multiplies the liquid content by `max(0, 1 − distance² / radius²)²`. At half the radius the liquid content is 56.25% of its value on the centreline. The patch shape is an artistic control.

**Fog Wind Fraction** moves the patch along the forecast wind in weather seconds. Zero keeps the centre fixed. The calculation uses elapsed time, so seeking works in either direction. CloudLab's coastal airstrip starts with uniform C-FOG conditions. Press **E** or choose **Fog bank** for a denser moving example with 0.095 g/m³ on axis, a 260 m radius and a 0.6 m/s drift. The centre passes the camera at 750 weather seconds. Drag the timeline beyond the crossing to see nearby lights reappear while the far end remains hidden.

For a bank, a local optical range assumes the **current** extinction continues indefinitely. It cannot tell you when a ray exits the patch. Query the complete path for that. Each ray is clipped to the circle and split at the shelf and the fog top. Four-point Gauss–Legendre integration is exact in real arithmetic on each piece because the product of the vertical and horizontal tapers has degree at most seven. The full-screen pass uses at most two such intervals. The uniform layer uses the faster analytic integral.

## Query a path

`SampleWeather` and `SampleAt` report local liquid content, extinction, optical range and the direct beam fraction towards the sun. Zero optical range is the sentinel for no finite liquid limit. The solar factor becomes zero below the horizon. For ground fog the result at 2 m is independent of the view height of the player.

Call `SampleLiquidPath` on an Open Cloud Sky with two world positions in centimetres. Check `bValid`. A zero-length valid path transmits 100%. For a forecast without an actor, use the [PlanCloudPath editor tool](Automation.md) with endpoints relative to the proposed sky and the same weather time for a moving patch. These read-only calls work without GPU readback.

For several targets at one time, use **Sample Liquid Paths** in Blueprint or `SampleLiquidPaths` in C++. It evaluates the current forecast once and replaces the output array in target order. Keep both arrays across ticks when the target list is stable. For example, aim down the runway at eye height.

```cpp
// Eye and the targets use world centimetres. +X points down CloudLab's runway.
const TArray<FVector> Targets{Eye+FVector(10000,0,0), Eye+FVector(20000,0,0), Eye+FVector(40000,0,0)};
TArray<FOpenCloudsPath> Beams;
Sky->SampleLiquidPaths(Eye,Targets,Beams);
for (const FOpenCloudsPath& Beam : Beams)
    if (Beam.bValid)
        UE_LOG(LogTemp,Display,TEXT("%.0f m, %.1f%% direct"), Beam.DistanceMetres, 100*Beam.DirectTransmission);
```

An invalid endpoint marks just its own result invalid. An invalid observer or forecast marks every result invalid. An empty target list clears the output. Each result describes the same segment as a single query at that instant. The [runway example](Visibility.md) shows why a local reading and an integrated beam can tell different stories.

The queries integrate the **reference column** for the marine layer and surface fog. They exclude texture relief, artistic clouds including the storm preset, absorption by other gases, rain, solid objects and the player's exposure settings. A result of one can still mean a mountain blocks the view. Check `bMarineLayer` and `bSurfaceFog`. The result is useful for consistent gameplay cues such as fading distant markers. Use an engine trace too when geometry matters. This approximation is for entertainment.

### Sight lines along a cloud top

For a nearly level ray, subtracting cumulative water at two nearby heights can lose the entire difference. The path query instead clips the segment at the base, peak and top. The linear ramp uses the mean of its two endpoints. In the taper, let `u` be distance down from the top divided by the taper thickness. Density relative to the peak is `f(u) = u²(3 − 2u)`. Its average from `m − r` to `m + r` is exactly `f(m) + (1 − 2m)r²`. This works as the slope tends to zero. Level paths sample the profile directly.

[The grazing tests](../Tests/model.cpp) check both directions against Simpson integration within a single cubic piece. One deliberately extreme 100 km ray rises by less than a micrometre near the top of a 2 km fog layer. The original calculation transmitted 82.68% of the direct beam. The integral gives 93.78%. These are numerical stress tests on a flat layer. At those distances curvature and atmospheric variation also matter in a real landscape.

## Test the light that reaches the camera

After the engine tests, run the following with Pillow installed. Set `OPENCLOUDS_CAPTURES` to an absolute directory outside the repository to relocate captures. Each run creates a fresh subdirectory.

```powershell
foreach ($mode in 'Volume','Projection','MobilePreview') {
    ./Tools/capture.ps1 -Mode $mode -Optics
}
```

[CloudLab's optical range](../Source/CloudLab/OpticalRange.cpp) renders pairs of black and luminous targets at 2, 12, 36, 75, 160, 336.36 and 670 m. Each measurement uses a 1920×1080 image with 82° horizontal field of view and 85 frames per view. The fixture omits terrain and landscape haze, disables the filmic tone curve and keeps the centre rays horizontal. [The image check](../Tools/check_optics.py) reverses display gamma, subtracts each pair to cancel light scattered into the path and compares the remaining signal against clear air at the same pixels. The tolerance is two percentage points of direct transmission. Changing depth conventions, units or visibility ordering can break the test even if the CPU result is correct.

The tests cover fog at 2 m, clear air at 204 m above the same fog, and a uniform marine layer seen from 390 m. Two more pairs look horizontally and down at 22° through a bounded 120 m radius patch. The check computes an independent 2,000-step midpoint solution for the true direction of each panel. Set **Relief** to zero for this comparison. With relief enabled, the local water path intentionally changes around billows and clearings. A further native test keeps a thin layer, camera, illumination and exposure fixed. It compares the halo 10° to 18° from the sun under three phase settings. In the tested Unreal 5.9 build, positive PhaseG produces the forward lobe. The check catches an inverted convention without relying on the name of a parameter. Mobile Preview runs on desktop hardware.

In the Unreal 5.9 checks for 0.2, the largest absolute transmission errors across the five target arrangements and seven distances were 0.009 for native volume, 0.007 for desktop projection and 0.008 for Windows mobile preview. At 336.36 m through uniform fog all three measured 0.052 against 0.050. These are scene measurements after display quantization. They test how closely the render follows the chosen optics. The field comparison below tests how closely those optics describe real clouds.

### See the horizon without bands

![Three luminous targets with bright and dark streaks near the horizon](Views/HorizonBefore.webp)

![The same targets through a smooth vertical fog gradient](Views/HorizonAfter.webp)

These are lossless crops of the 14, 20 and 30 km targets in Mobile Preview. Both runs used the same chart and camera. The first used the [previous liquid material](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.1/Tools/Shading/LiquidPath.hlsl). The second integrates the taper within the part of the ray that crosses it. The scene uses moonlight to avoid clipping the bright targets.

Run `./Tools/capture.ps1 -Mode Projection -Optics` after building the editor. Repeat with **MobilePreview** and **Volume**. The telephoto test adds seven distances from 2.5 to 30 km at 1.5° horizontal field of view. It reads each of the central 64 rows separately and averages 32 pixels across each row. It compares paired targets to clear air at the same distances. Anti-aliasing and tone mapping are off for the optical chart so adjacent sight lines stay separate. This does not change the game camera. The same run looks straight at the sun through a 4° lens and requires the drawn disc to measure 0.533° within 0.02°, centred on the light. All three modes measured 0.531–0.532° at 1920 × 1080.

- **Fog** looks from 1,996 m through a 2,000 m layer with 0.5 g/m³ at the surface and a 3 µm radius.
- **Cap** looks from 1,699.8 m through a layer from 200 to 1,700 m with 600 g/m² of water and a 3 µm radius. It tests the projected interval shader. The native volume has its own sampling grid.

Largest absolute error in direct transmission, in percentage points, against an independent 512-step midpoint calculation per ray in [check_optics.py](../Tools/check_optics.py). The gate is two points per row. Each line includes 448 readings. The before and after captures used the same Unreal 5.9 desktop installation.

| View | Target | Previous material | Revised material |
| --- | --- | ---: | ---: |
| Native | Fog | 24.59 | 1.26 |
| Projection | Fog | 24.76 | 0.90 |
| Projection | Cap | 31.39 | 0.94 |
| Mobile Preview | Fog | 25.55 | 1.27 |
| Mobile Preview | Cap | 50.43 | 1.08 |

**Reproduce the 192 fog readings in the website chart.** Install Pillow and run `python Tools/horizon.py` without Unreal. Each row lists the integral, the original reading and the revised reading as percentages. For the 30 km panel, row −6 gives 92.66%, 67.11% and 92.30%. We use the luminous targets above, their [unlit partners and clear references](../Tests/Horizon), and the same pixel and gamma calculation as the full test.

The four control images and the two bright images use pixels [1088, 1904) × [448, 632) from the 1920 × 1080 captures. Both passes had identical clear crops. To repeat the original measurement use this revision of the test scene in a separate checkout with `M_LiquidPath.uasset` from tag `v0.2.0-wasm.1`. The optical check will report the high errors. For comparison use an unmodified checkout at the current revision. Keep the raw capture directories private.

The inputs deliberately stress the numerical limits of a smooth game profile. This measures integration and image readback. It does not measure real sight distances, head-mounted displays or phone hardware. Crossing a textured layer, temporal filtering and camera exposure can all change what a player sees.

## Check against other clouds

We compared the compiled C++ model with seven days of [ACTRIS Cloudnet](https://cloudnet.fmi.fi/) retrievals from Cabauw, Netherlands, 1–7 June 2024 UTC. The [manifest](../Tests/cabauw.tsv) credits the individual daily liquid water content and droplet effective radius products by persistent identifier and pins their checksums. Data products are [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The measurements remain at the data provider. This repository contains our comparison code and derived summaries. See [CloudnetPy](https://doi.org/10.21105/joss.02123) for the retrieval methods.

We acknowledge ACTRIS and the Finnish Meteorological Institute for the [Cloudnet data](https://cloudnet.fmi.fi/), the [Cabauw](https://cloudnet.fmi.fi/site/cabauw) and [Lindenberg](https://cloudnet.fmi.fi/site/lindenberg) observatories and ECMWF for IFS model data used in the retrievals. For all sites we subtract the instrument altitude from the reported heights above mean sea level before placing the cloud relative to the ground.

The [comparison script](../Tools/check_profiles.py) pairs time and height arrays and requires at least five consecutive reliable bins in a single liquid layer. It uses only profiles with matching reliable radii, regular spacing, physical values and inputs in the plugin range. The reference sums extinction over each height bin using that bin's water content and effective radius. Both simulations receive the retrieved total water path. One holds radius at 9.2 µm across all profiles. The other uses the arithmetic mean of the valid radii in each profile.

| Across 1,646 profiles and 21,888 bins | 10th percentile | Median | 90th percentile |
| --- | ---: | ---: | ---: |
| Reference optical depth | 1.073 | 7.699 | 26.784 |
| Absolute relative error at fixed radius | 18.054% | 31.416% | 44.147% |
| Absolute relative error with mean radius | 0.662% | 2.713% | 5.466% |
| Maximum vertical gap in cumulative optical depth, normalized to each column total | 3.575 points | 5.058 points | 7.981 points |

The vertical gap compares the fraction of optical thickness below each bin boundary. An earlier cap beginning at 86% of the layer gave a 13.44 percentage point median maximum gap. We used these profiles to tune the cap. The reference products already use retrieval assumptions, including a scaled adiabatic water profile. These numbers test how a simplified column represents those retrievals. They cannot establish pixel accuracy, visual realism, weather prediction skill or performance in mixed-phase storms. A local radius helps when the game has site data. The default is specific to the marine example.

**Held-out dates.** We then froze the cap and evaluated the remaining 23 days of June with the same selection criteria. The [second manifest](../Tests/cabauw-holdout.tsv) credits the additional 46 CC BY 4.0 ACTRIS Cloudnet products. This is a temporal holdout at the same site and shares the same retrieval assumptions.

| Across 1,945 additional profiles and 26,650 bins | 10th percentile | Median | 90th percentile |
| --- | ---: | ---: | ---: |
| Reference optical depth | 0.879 | 8.309 | 35.623 |
| Absolute relative error at fixed radius | 17.663% | 35.190% | 49.469% |
| Absolute relative error with mean radius | 0.611% | 2.898% | 5.911% |
| Maximum vertical gap in cumulative optical depth | 2.833 points | 4.499 points | 6.991 points |

**Different season.** We repeated the unmodified test for 11–18 September 2024, the contiguous dates that had finalized paired products in the September query. The [autumn manifest](../Tests/cabauw-autumn.tsv) credits all 16 additional ACTRIS Cloudnet products. Across 262 profiles and 4,237 gates the median error was 2.660% with the retrieved mean radius and 17.643% at fixed radius. The median maximum vertical gap was 4.337 points. These are eight days at the same Dutch site. The [independent sunlight check](Scattering.md) is a more demanding test than recovering a column from its own inputs.

**A different site.** We kept the profile shape, filters and code fixed for an entire month at [Lindenberg, Germany](https://cloudnet.fmi.fi/site/lindenberg), August 2023. We chose a month with paired, finalized daily products and a separate radiation record before calculating the errors. The [manifest](../Tests/lindenberg.tsv) pins all 62 files. The site is 104 m above sea level. The Cabauw instrument sits 1 m below sea level. These offsets affect placement above terrain but leave the water path and the normalized vertical comparison unchanged.

| Across 3,247 Lindenberg profiles and 54,479 bins | 10th percentile | Median | 90th percentile |
| --- | ---: | ---: | ---: |
| Reference optical depth | 1.297 | 7.723 | 32.527 |
| Absolute relative error at fixed radius | 21.650% | 41.987% | 56.479% |
| Absolute relative error with mean radius | 0.851% | 3.665% | 6.987% |
| Maximum vertical gap in cumulative optical depth | 3.623 points | 5.943 points | 9.689 points |

Across the two sites the test used 7,100 columns. The small error with retrieved inputs measures how well a single radius and a vertical ramp can represent a selected liquid column. It says little about whether the game picked the right cloud. For a real level, compare the reference deck with nearby imagery and adjust the water path, droplet radius, coverage and lighting separately.

To reproduce the comparison, use Python 3.10+ with NumPy and h5py, the Windows C++ tools and curl. Choose a new private folder outside the source tree. The optional downloader verifies the digest of every requested product against its manifest. Omit `--download` to reuse verified inputs offline.

```powershell
. ./Tools/compiler.ps1
Build-CloudsUtility Tests/columns.cpp columns
$folder = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
python Tools/check_profiles.py $folder.FullName --download
python Tools/check_profiles.py $folder.FullName --download --holdout
python Tools/check_profiles.py $folder.FullName --download --autumn
python Tools/check_profiles.py $folder.FullName --download --lindenberg
```

For offline regressions, run `./Tools/test.ps1`. This checks the mass integral, independent numerical quadrature, range threshold, overlapping layers, horizontal and oblique rays, solar transmission and invalid settings. Use `./Tools/test_engine.ps1` and `./Tools/test_mcp.ps1` for world coordinates, editor calls and the transient preview.

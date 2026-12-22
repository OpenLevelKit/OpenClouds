# Where the light goes

A bright cloud can block almost every photon that was originally travelling directly towards the ground. The droplets redirect that energy. For a game it helps to distinguish three things.

* **Visibility along one ray** uses [the liquid optical depth](Optics.md). It tells you how much of a distant object’s direct signal survives.
* **The angle of a single scattering event** influences glare near the sun and the appearance of a bright edge.
* **Light reaching the ground from the whole sky** includes photons scattered many times. It can remain substantial in the middle of a grey day.

## Sun halos

[The phase fit](../Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsScattering.h) uses two normalized Henyey–Greenstein lobes. One captures the narrow forward peak. The broader lobe carries light to larger angles. A mixture of two lobes already fits the native cloud material interface in Unreal 5.9. The portable liquid shader evaluates both once per pixel, outside its sampling loop. Fog and cloud droplets can have different radii. Radius changes the shape as well as the amount of scattering.

To choose those parameters we computed an unpolarized [Mie scattering reference](https://miepython.readthedocs.io/en/stable/api/miepython.core.i_unpolarized.html) for water spheres in air. We used 550 nm as a representative visible wavelength and 1.335 as the approximate real refractive index. We neglected visible absorption. We used a modified gamma size distribution with effective variance 0.10 following the liquid model in the [NASA MODIS guide, section 2.9](https://modis-images.gsfc.nasa.gov/_docs/C6MOD06OPUserGuide.pdf). These are modelling choices. Real droplet distributions, ice crystals and rain differ. For a broader discussion of phase function approximations see [Jendersie and d'Eon (2023)](https://research.nvidia.com/labs/rtr/approximate-mie/publications/approximate-mie.pdf).

[The fit script](../Tools/check_scattering.py) weights each radius by number, projected area and scattering efficiency. It integrates angular power over 18 bins from 0° to 180°. The optimizer preserves the average cosine of the scattering angle and penalizes errors in cumulative energy and log bin energy. It fits 11 effective radii from 3 to 30 µm, then approximates each parameter with three coefficients. The runtime pays for one inverse square root and three quadratics per radius. It never runs the optimizer.

For the 9.2 µm example, the calculation places 40.85% of the power in a cone with a 2° half-angle. This narrow peak is easy to miss in a general-purpose sky. In the same calculation the ensemble extinction efficiency is 2.095. Using the common large-sphere value of two for [beam extinction](Optics.md) is an approximation, particularly for small droplets.

**Test on unseen radii.** We passed the ten midpoints between training radii through the compiled C++ function. For each radius, take the largest absolute error in the fraction of light inside any of the tabulated cones. The check uses 384 size samples and 44 quadrature nodes per angular bin. Training uses 512 and 40, respectively.

| Phase model | Median maximum cone error | Worst cone error |
| --- | ---: | ---: |
| Single lobe, g = 0.85 | 39.29 points | 44.68 points |
| Radius-dependent pair | 3.28 points | 3.76 points |

The largest error in mean cosine was 0.00040. These errors concern **single scattering in the mathematical model**. They do not measure the accuracy of a final image. The finite sun, engine sampling, film curve and the portable display compression all change the displayed halo. Sharp features such as glories, rainbows, polarization and the wavelength dependence of colour are outside the fit.

## The light in a native cloud

Look towards the sun and a real cloud has bright edges. Put the sun behind you and its thick faces are the brightest thing in the sky. Unreal adds light that scattered many times as one extra approximate order, with weaker extinction and a softer phase function. The setup has to get both views right.

We traced photons through level layers of 9.2 µm water droplets and recorded the light leaving in 216 directions. That covers optical depths from 0.5 to 40, sun elevations of 25°, 45° and 70°, and views from 1.5° to 180° from the sun. [The photon program](../Tests/radiance.cpp) uses the full Mie phase function. [The check](../Tools/check_radiance.py) repeats Unreal's march through the same layers and compares the brightness.

The constants in `CloudLobes` are a **rendering fit**. They stand in for Unreal's missing orders of scattering and do not describe a droplet. The strength of the extra order also depends on the angle to the light, because a thick cloud returns more light towards the sun than it passes on.

**Step length.** Unreal integrates the extra order with its own weak extinction. For a step of optical depth δ and a relative extinction b, it adds this many times too much light:

> (1 − e^(−bδ)) / (b (1 − e^(−δ)))

A long step is therefore brighter than a short one, so the same cloud changed with quality and distance. The material repeats the engine's step length, including where terrain cuts the ray, and divides the albedo by this excess. That also removes some skylight, which returns as emission.

**Thinly drawn clouds.** The named cloud types are drawn with roughly a quarter of the optical depth of a real cloud, which keeps their edges soft. Without help their undersides would glow. The extra order fades four times as fast in them, and the check compares each with a layer four times as deep. A mature storm core stands for hundreds of optical depths, so there it fades ten times as fast. We chose that storm value by eye. The reference stops at depth 40 and does not check it. A [broken deck](BrokenClouds.md) uses the optical depth you give it, so it needs no such factor.

| Typical error factor in directions left out of the fit | Step depth 0.15 | Longest step (its depth) |
| --- | ---: | ---: |
| Earlier constants | 5.06 | 4.63 (3.1) |
| Full depth | 1.78 | 1.77 (3.1) |
| Drawn at a quarter depth, real depth 4 and up | 1.62 | 1.69 (2.1) |
| Drawn at a quarter depth, all depths | 1.63 | 2.15 (2.1) |

A factor of one would be exact. We add 2% of the sun to both sides, so directions that are almost black do not dominate. Without the correction, a layer drawn at depth 8 or more changes by up to 3.02 times between the shortest and longest steps. With it the range is 1.17, or 1.24 for the thinly drawn types.

**In the renderer.** We captured the same views at each quality with the tone curve off and compared their linear brightness, leaving out clipped pixels. The table gives the mean of the sky and of its brightest tenth, which holds the sunlit rims, as a share of High.

| View | Economy, sky | Economy, rims | Balanced, sky | Balanced, rims |
| --- | ---: | ---: | ---: | ---: |
| Cumulus | 1.00 | 0.90 | 1.01 | 0.92 |
| Altocumulus | 0.96 | 0.94 | 0.97 | 0.93 |
| Stratocumulus | 0.99 | 0.97 | 0.97 | 0.95 |
| Broken deck, afternoon | 0.99 | 0.96 | 0.98 | 0.97 |
| Broken deck, low sun | 0.99 | 0.83 | 0.96 | 0.94 |
| Sunset | 1.09 | 0.85 | 1.09 | 0.86 |
| Mature storm | 1.12 | 1.04 | 1.11 | 1.08 |
| Moonlight | 0.96 | 0.93 | 1.00 | 0.99 |

**The named cloud types march towards the light at every quality.** Economy used to read a cloud shadow map, which left its sunset rims at 0.57 of High and its moonlit clouds flat. The map stores one front and one mean density along each ray, so it fills the gaps between clouds. A sharper map gave the same 0.57. Two to four light samples were too bright under a storm, so Economy takes five like Balanced and saves on view steps instead. The marine layer and the broken deck still read the map at Economy. The projected sky uses the same lobes for its broken deck and for the edges of other clouds, with no step correction to make.

**Limits.** These are level, uniform layers under a black sky. The underside of a thick cloud is still too dark well away from the sun, and the side of a very thin one is too bright. The glare within 5° of the sun through thin cloud is left out of the fit. **Thin cloud still changes with step length.** Dividing the albedo also dims light that scattered once, which had no excess. Down to depth 0.5 the range is 5.59 with the correction and 3.02 without it, so thin bright edges near the sun fade at lower quality or farther away. Ice clouds use the same water fit. The marine deck keeps its own phase function and the settings its [Earth lighting](EarthLighting.md) was measured with.

## Direct, diffuse and reflected light

The weather sample exposes `ColumnDirect`, `ColumnDiffuse` and `ColumnReflected`. They describe incoming sunlight split into direct downward, scattered downward and upward flux for the **entire reference column**, above the sky datum at the sample’s XY position. At a local fog bank this approximates a horizontally uniform column at the sampled weight. They sum to one in daylight. All three are zero below the horizon. `LiquidSunTransmission` instead follows the direct ray from the **sample position**. An aircraft in clear air above a cloud has an unobstructed beam even when the ground below it is in shadow.

The estimate follows the conservative two-stream approximation in [Davis, Polonsky and Marshak, equation 5.24 and section 5.4.2.1](https://doi.org/10.1007/978-3-540-74276-0_5). Let τ be vertical optical depth, g the extinction-weighted mean cosine and μ the sine of solar elevation. We use a black lower boundary and δ-Eddington rescaling. We add a fitted grazing-angle correction to the two-stream result.

```text
transport = 3 (1 − g) τ
reduced   = (1 − g²) τ
grazing   = 0.5 (1 − μ)² (1 − exp(−τ (1 − μ) / μ))
reflected = [transport + (2 − 3 μ) (1 − exp(−reduced/μ)) + grazing] / [transport + 4]
direct    = exp(−τ/μ)
diffuse   = 1 − reflected − direct
```

The reflected fraction is bounded by the energy remaining after direct transmission. Very low sun angles are especially approximate. This calculation omits absorption, multiple reflections from the ground and horizontal cloud structure. The simple column is useful as a gameplay signal. It is a poor substitute for resolving a broken sky.

The native renderer still marches directional shadows through the 3D density. Its lighting also uses a diffuse fill weighted by the calculated upper and lower fluxes. The material uses a luminance-per-metre input for this contribution and fades it near the sunlit top. This is a rendering approximation for the plugin-managed lights. Portable rendering uses a short sunward probe on the higher tiers, a bounded glow and a vertical estimate of the path above each sample. Neither renderer is a calibrated radiometer.

## A check with many orders of scattering

Near sunset, incoming light travels almost parallel to a layer. The unmodified two-stream estimate let too much of it reach the ground in our simulation. We tested it with a separate [photon transport program](../Tests/photons.cpp), outside the renderer. The program draws an exponential free path in optical units, then a scattering direction from the numerical Mie distribution and an azimuth uniformly around the incoming ray. It follows every photon until it escapes from the top or bottom of the layer. The fraction leaving the top estimates reflected energy. The program checks the unscattered fraction against the analytic beam.

We used 150,000 photons per case. The binomial standard error is at most 0.13 percentage points per case, excluding angular discretization and model assumptions. We used a fixed random seed for repeatability. The solver and the game share the same idealized water, wavelength, plane-parallel geometry and black ground. The reference uses neither the two-lobe approximation nor the two-stream solution to move photons.

We tried smooth corrections that vanish in clear air and at zenith. On the [90 fitting cases](../Tools/check_transport.py) the two constants in the grazing term fit to about 0.51 and 1.03. We rounded them to 0.5 and 1. This adds one exponential per column estimate on the CPU. The correction decays in the thick limit after division by the denominator. It leaves the direct beam unchanged. We then changed the numerical quadrature and used three other droplet radii, seven other optical depths and five other sun angles.

| Absolute reflected energy error across 105 held-out combinations | Median | 90th percentile | Worst |
| --- | ---: | ---: | ---: |
| Two streams | 1.70 points | 8.47 points | 10.46 points |
| With grazing correction | 0.40 points | 1.63 points | 2.70 points |

The grid covers radii of 4.5, 12 and 22.5 µm, optical depths from 0.05 to 25 and solar elevation sines from 0.05 to 0.98. For the 63 cases with μ at least 0.3, the largest remaining gap was 1.00 point. Use caution at lower angles, where curvature, absorption and horizontal variation can matter. The test measures a fraction of energy under specified conditions. It says little about the accuracy of light reaching a particular place on a cloudy day.

## A check against independent sunlight measurements

We compared the budget with **209 paired minutes across 18 days** from the 8–30 June 2024 Cabauw [holdout](Optics.md). The ground measurements came from a separate instrument. They played no part in the fit.

The [comparison](../Tools/check_sunlight.py) requires two valid 30-second single-layer profiles in each minute and a solar elevation sine of at least 0.4. It checks global horizontal irradiance against diffuse plus projected direct irradiance within the greater of 20 W/m² and 5%. It uses the [NOAA solar position approximation](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF) and divides measured irradiance by a [Haurwitz clear-sky estimate](https://github.com/pvlib/pvlib-python/blob/main/pvlib/clearsky.py). Fourteen ratios exceeded one and remain in the comparison. A point measurement normalized this way differs from an ideal column transmittance.

| Prediction of ground brightness relative to clear sky | Mean absolute error |
| --- | ---: |
| Direct beam alone | 47.53 percentage points |
| Direct plus diffuse before grazing correction | 18.41 percentage points |
| Direct plus diffuse with correction | 18.12 percentage points |
| Constant 0.5 | 17.27 percentage points |

The corrected median was 0.464 versus 0.444 observed. Mean signed error was −2.32 percentage points and correlation was 0.39. **The constant baseline did slightly better on mean absolute error.** A small average bias hides substantial minute-by-minute errors. No claim of weather prediction accuracy follows from this experiment.

We also checked a possible explanation. The path to the sun crosses the middle of the layer horizontally displaced from the vertical instruments. Splitting at an approximate 1 km offset gave 20.60 points of error for 62 nearer minutes and 17.07 for 147 farther minutes. Proximity alone did not explain the misses. Only six minutes in two days were centred on five uninterrupted minutes of accepted data. That subset is too small for a conclusion. Horizontal structure, broadband absorption, retrieval assumptions and the clear-sky reference all warrant care. The samples are time-correlated.

**Second season.** We kept the model, the clear-sky reference and the selection rules fixed. Of the 11–18 September profiles, 39 minutes on four days qualified. The correction reduced mean absolute error from 13.88 to 13.22 points, compared with 32.96 for direct light alone and 17.28 for constant half-brightness. Correlation was 0.55. The model was too bright by 9.49 points on average. Every offset exceeded 1 km. The ranking changed across seasons and the second sample is very small. Use this model to drive plausible relative changes in a game.

**Another site and year.** We repeated the same test on the full month of August 2023 at [Lindenberg](Optics.md#check-against-other-clouds). We changed only the station inputs, calendar and coordinates. The 253 qualifying minutes covered 21 dates. Mean absolute error was 18.72 points with direct plus diffuse light, 50.53 with direct alone and 23.12 with constant half brightness. The model underestimated brightness by 6.98 points on average. Correlation was 0.54. There were 27 measured ratios above one. Only one minute lay at the centre of five uninterrupted minutes. The two sensors are nearby but their coordinates differ, and the offsets above ignore that separation.

### How much does a minute matter?

[BSRN archives one-minute statistics in UTC](https://bsrn.awi.de/faq/). We treat each label as the start of a minute and match the Cloudnet profiles centred at 15 and 45 seconds. As a sensitivity test we kept the clouds fixed and shifted only the ground readings. We used the same minutes in all three columns, dropping any minute without both neighbouring observations. Values are mean absolute errors of the reference column in percentage points.

| Period | Minutes | Previous minute | Same minute | Next minute |
| --- | ---: | ---: | ---: | ---: |
| Cabauw, June | 206 | 19.45 | 18.08 | 17.32 |
| Cabauw, September | 39 | 14.33 | 13.22 | 13.18 |
| Lindenberg, August | 251 | 19.63 | 18.43 | 19.51 |

At Cabauw in June the next reading scored better. At Lindenberg a shift in either direction hurt. Timing and cloud motion are two reasons to treat differences around a point with care. We kept the original pairing for all other tests.

### Can a game use this as a sun detector?

A single column can miss sunlight arriving through a break in the deck. We counted minutes when the column passed less than 1% of a direct beam yet measured direct sunlight on a horizontal surface exceeded 10% of estimated clear-sky global light. The observed numerator is the direct normal reading times the sine of solar elevation.

| Period | Nearly opaque in the model | Of those, minutes above the observed threshold | Dates with a discrepancy |
| --- | ---: | ---: | ---: |
| Cabauw, June | 159 | 18 | 9 |
| Cabauw, September | 34 | 0 | 0 |
| Lindenberg, August | 195 | 40 | 12 |

These thresholds make large disagreements easy to inspect. The two ratios have different denominators. [Pyrheliometers also admit light scattered close to the solar disk](https://amt.copernicus.org/articles/17/4041/2024/amt-17-4041-2024.html). The sample is selected and time-correlated. Use the column for smooth lighting responses. For example, fade caustics with the direct term while retaining diffuse fill. For gameplay that requires a hard visibility decision, also consider the geometry, breaks in the rendered clouds, and a short persistence threshold.

**Acknowledgement.** Knap, Wouter (2024), [Basic and other measurements of radiation at station Cabauw (2024-06)](https://doi.org/10.1594/PANGAEA.973260) and [Basic and other measurements of radiation at station Cabauw (2024-09)](https://doi.org/10.1594/PANGAEA.973262), Koninklijk Nederlands Meteorologisch Instituut, De Bilt, PANGAEA. Wacker, Stefan (2026), [Basic measurements of radiation at station Lindenberg (2023-08)](https://doi.org/10.1594/PANGAEA.991440), Meteorologisches Observatorium Lindenberg – Richard-Aßmann-Observatorium, PANGAEA. We acknowledge the Cabauw and Lindenberg stations, the Baseline Surface Radiation Network and the World Radiation Monitoring Center (WRMC) for the observations. See the [BSRN data conditions](https://bsrn.awi.de/data/conditions-of-data-release/). The research data remain with the provider. Only our analysis code and aggregate results accompany this project.

**Does the game actually show this light?** The [Unreal gray card study](EarthLighting.md#what-the-ground-station-saw) repeats the comparisons in the renderer with the original and adjusted diffuse light. It also checks how sensitive the result is to missing days.

## Reproduce the comparisons

Use a private folder outside the project. Neither Unreal nor shipping games require these Python dependencies. The original runs used NumPy 2.5.5, SciPy 1.18.1, miepython 3.4.0 and h5py 3.16.0. Calculations from scratch can take tens of minutes. Start with an empty cache when changing numerical settings.

```powershell
. ./Tools/compiler.ps1
Build-CloudsUtility Tests/light.cpp light
$cache = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
python Tools/check_scattering.py --fit --cache $cache.FullName
python Tools/check_scattering.py --cache $cache.FullName
Build-CloudsUtility Tests/photons.cpp photons
python Tools/check_transport.py --cache $cache.FullName --fit
python Tools/check_transport.py --cache $cache.FullName
```

The check of native clouds needs only Python. `--fit` searches for the constants again. `--rebuild` traces the reference again and needs NumPy.

```powershell
python Tools/check_radiance.py
Build-CloudsUtility Tests/radiance.cpp radiance
python Tools/check_radiance.py --rebuild --fit
```

For the optional radiation experiment, obtain the June and September Cabauw tables and August Lindenberg table directly from the linked research archive under its terms. Select tab-delimited UTF-8 and keep the headers, station coordinates and dataset identifiers. Prepare the matching Cloudnet inputs as described in [Optics](Optics.md) and use the same folder here.

```powershell
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'cab0624.tab')
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'cab0924.tab') --autumn
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'lin0823.tab') --lindenberg
```

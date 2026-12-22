# Light an outdoor level in Unreal units

Use **Earth Lighting** when the rest of a game already uses physical lighting units. The normal sky remains the default for fixed-exposure levels such as the browser demos.

## Try it

Build the editor target as described in [the setup guide](../README.md). Launch CloudLab with `-game -CloudEarth -CloudFlight`. Look along the wing, descend into cloud and look down through the lower boundary. Try `-CloudEarth -CloudFog` at the airfield. The [sample camera](../Source/CloudLab/CloudLabMode.cpp) uses a repeatable exposure curve based on the simulated sun height. The plugin itself never changes cameras, exposure, post-process volumes or global console variables.

In a game, start at noon with **Clear**. Use one managed Open Cloud Sky with a live skylight capture. Enable **Earth Lighting** and make sure the camera and any post-process volumes allow outdoor exposure. Check [Unreal's EV100 range, pre-exposure and HDR visualization](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) before setting cloud density. Avoid clipping emissive signs, windows and other game effects. A fixed reflection cube needs a suitable HDR range and its own calibration.

- In Blueprint use **Set Earth Lighting** and **Uses Earth Lighting**. The first stores a preference, the second reports what is active. Switching to projection or turning off light management disables the effect. Returning to a managed native volume restores the preference.
- In C++ call `Sky->SetEarthLighting(true)`. Sample the weather as usual. To match existing camera-facing effects to the change in brightness, multiply their artistic radiance by `Sky->EmissionScale(Sample.SunDirection.Z)`. Leave opacity and extinction alone.
- Under thick cloud, set **Local Light** to the fraction of clear-sky light that reaches the ground. It dims rain streaks and ground fog, which are not lit by the scene. The default of one changes nothing. It never alters the forecast, extinction, the sun or the sky light, and it has no effect without Earth lighting. Measure it with a gray card as described below.
- Unreal 5.9 draws height fog over the clouds in the live sky capture even when **Visible in Real Time Sky Captures** is off. Dense rain haze then darkens the sky light. Compare the card with the fog component hidden, and return the difference through **Ambient Scale** if you add your own fog.
- From [Unreal MCP](Automation.md), inspect the actor and use **SetCloudLighting** on a managed native sky. The forecast stays the same.

## Fly with Lumen

![Golden hour over the marine layer in a native Lumen run](Views/EarthSunset.webp)

To test a game using [Lumen](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-global-illumination-and-reflections-in-unreal-engine), start with the native volume. In this Windows test we enabled [mesh distance fields for software tracing](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine). We used a deferred desktop renderer, D3D12 SM6 and 100% screen percentage at 1920 × 1080. After building the editor target run both commands, first with normal lighting, then with the outdoor light scale and the [Near profile](Performance.md#tune-a-native-flight-camera).

```powershell
./Tools/capture.ps1 -Mode Volume -Flight -Lumen
./Tools/capture.ps1 -Mode Volume -Flight -Lumen -Earth -Near
```

The test captures GPU passes over the deck and again at the airfield. It checks for Lumen scene lighting, screen probe gather, voxel tracing, the full-size indirect diffuse composite and Lumen reflections. The first profile also requires volumetric cloud rendering and cloud shadows. A control with screen space reflections alone looked plausible and failed the GPU check. These passes establish that the renderer features ran together. They cannot establish the exact light path of each pixel. The test does not cover hardware tracing, stereo, consoles or a different landscape.

### A sudden jump to night

| Old capture at frame 65 | Updated capture at frame 65 |
| --- | --- |
| ![The white wing retained sunset light at night](Views/Afterglow.webp) | ![A dim wing against the night sky after the same jump](Views/ClearedHistory.webp) |

A camera jumps from solar hour 18.26 to 0 at the same position. The [Sky Light](https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-lights-in-unreal-engine) normally builds a reflection capture over multiple frames. The sudden increase in camera sensitivity revealed stale light on the wing. Lumen's history extended the effect. In a diagnostic run with time slicing off, the wing was already within one luma level of its eventual brightness at the second frame. With time slicing on and dynamic GI off it still clipped at frame 16.

The managed live skylight now reduces its contribution after a greater than fourfold drop in estimated illumination. The temporary multiplier uses the ratio of new to prior light scales. The guard covers a partial capture and a full refresh, **32 game frames** at two cube faces per frame in this UE 5.9 build. It depends on the actor ticking and the renderer updating. Pausing rendering, freezing the capture or changing engine scheduling can break that assumption. Keep the actor ticking during time changes. Fixed cubemaps, time slicing turned off and externally managed lights do not need this local correction.

In your camera, signal a cut when jumping between widely separated sun angles or radically different exposure settings. CloudLab calls `SetGameCameraCutThisFrame` to discard the old volume history. It also releases its camera overrides on the portable renderer. The sample never disables time slicing or speeds up Lumen globally. Gradual changes still benefit from accumulation.

The [regression](../Tools/check_flight.py) samples a fixed part of the wing, white pixel coverage and the whole image on frames 1–65, 128, 256 and 512. It switches to projection and back and checks both the exposure flags and the recovered image. These numbers describe displayed brightness on a 0–255 scale at a particular camera, independent of the lux measurements below.

| Earth lighting with Lumen | Wing at frame 65 | Wing at frame 512 |
| --- | ---: | ---: |
| Before | 226.1 | 44.5 |
| With local guard and camera cut | 44.5 | 44.5 |

## From lamp to cloud

[Unreal directional lights](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-physical-lighting-units-in-unreal-engine) specify direct normal illuminance. These settings follow [Epic’s Earth references](https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine).

| Source at zenith | Directional light setting | Angular diameter |
| --- | ---: | ---: |
| Sun | 120,000 lux | 0.545° |
| Full moon | 0.26 lux | 0.568° |

**A light setting is different from ground illuminance.** In the tested UE 5.9 build the atmosphere attenuates both lights, even at the zenith. Leave the source values fixed as the sun descends. Resetting the sun to compensate at every angle would undo part of the sunset.

The lights are white at the source. Sky Atmosphere supplies the slant-path colour. The native disk material uses both atmosphere light indices so the apparent sizes agree with the specular lights. Setting the luminance factor to white removes the default blue lift. The live skylight captures the scene with **Ambient Scale** as its multiplier. Start at one. The default and projected skies draw the disc at the same [mean solar radius of 0.267°](https://nssdc.gsfc.nasa.gov/planetary/factsheet/sunfact.html), with limited brightness, and leave it out of reflection captures because the directional light already supplies that highlight.

The [light update](../Plugins/OpenClouds/Source/OpenClouds/Private/OpenCloudRendering.cpp) fades out each light only below the horizon. Above it, direct sunlight no longer varies with the camera's local weather. The cloud shadow map controls ground shadows with unit strength when **Cloud Shadows** is on. The atmospheric and surface strengths have separate controls inside Unreal.

The night model uses an opposing full moon, procedural stars and no lunar calendar. The gain on rain streaks, flashes, marine diffuse fill and the fog source is a visual approximation for the wider dynamic range. The [liquid column](Scattering.md) still reports fractions of incident light, independent of exposure. The renderer approximates multiple scattering and uses a finite-resolution shadow map. A point in cloud can differ from the flat column.

## Check actual light at ground level

```powershell
./Tools/test_engine.ps1
./Tools/capture.ps1 -Mode Volume -Meter
./Tools/capture.ps1 -Mode Volume -Flight -Earth
```

The [editor test](../Source/CloudLab/LightCapture.cpp) places a horizontal, neutral 18% diffuse card 2 m above the weather origin. A linear RGBA16F scene capture points straight down from 1.2 m above the card. Ambient occlusion, direct specular and terrain are absent. After 95 engine frames the test reads the centre 16 × 16 pixels of the 64 × 64 capture, first with skylight disabled, then enabled. Only the diagnostic takes a synchronous readback.

The [checker](../Tools/check_light.py) estimates luminance from linear RGB using the default working space. For an ideal [Lambertian card](https://ocw.mit.edu/courses/4-430-daylighting-spring-2012/f5f4919ac7758214c6b1a5997872f6d3_MIT4_430S12_lec04.pdf#page=11), incident illuminance is π times luminance divided by reflectance. The result is a rendering regression check. Pixel format, material response, shadow filtering and scene capture settings all affect it.

The test uses day 81 at the equator and local solar hours. Two controls disconnect the directional lights from the atmosphere. For clear air, the reciprocal of [Unreal's source illuminance for one ground lux](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/USkyAtmosphereComponent/GetAtmosphericLi-?lang=en-US) predicts transmission to a normal surface. Multiply by the sine of the elevation for the horizontal card. The deck is [MarineLayer](Optics.md) with zero relief. Midnight is followed by a second clear noon to check recovery after a very large lighting change.

In a development editor run on Windows with D3D12 SM6 and Balanced quality, we measured the following values. All columns use lux. The predictions cover direct light only. The last column includes the sky.

| Sky | Predicted direct | Card direct | Card total |
| --- | ---: | ---: | ---: |
| Noon, atmosphere disabled | 120,000 | 121,056 | 121,056 |
| Moon, atmosphere disabled | 0.26 | 0.262 | 0.262 |
| Noon, sun at 90° | 102,307 | 103,210 | 112,359 |
| Sun at 60° | 86,481 | 87,304 | 96,137 |
| Sun at 30° | 43,863 | 44,325 | 51,025 |
| Sun at 7.5° | 5,587 | 5,678 | 9,067 |
| Full marine deck at noon | — | 0.068 | 54,304 |
| Moon at 90° | 0.222 | 0.224 | 0.244 |

The four day readings agree with the clear-air prediction within 1.7%. Even without the atmosphere the card reads about 0.9% high. Epic’s setup notes suggest about 150,000 lux with skylight at noon. Our smaller total is the actual result for this scene and measurement method. The [full moon measurement literature](https://academic.oup.com/astrogeo/article/58/1/1.31/2938119) describes exceptional circumstances for such bright moonlight.

## Light under a thick deck

A test of the direct beam can pass while the ground is much too dark. In that noon deck, the original native fill gave **18,185 lux** with the sky enabled. The ideal column transmits about 51% of incident light, almost all diffuse. The original image gave only 16% of clear noon. The new total reaches about 48%, while the measured direct component stays near 0.068 lux.

We compared paired measurements with the original fill restored and the active renderer. A third calibration pass measured the response to one unit of extra diffuse light at the bottom of the layer, distributing downward flux over a Lambertian hemisphere. The [test](../Tools/check_irradiance.py) divides each card's total illuminance by the clear reading at the same hour and checks it against [column direct plus diffuse](Scattering.md).

The [renderer adjustment](../Plugins/OpenClouds/Source/OpenClouds/Private/OpenCloudRendering.cpp) is empirical. For solar elevation sine μ and vertical cloud optical depth τ, the adjustment multiplies the original lower-face fill by this factor.

```text
smoothstep(0.10, 0.45, μ) × [1 + (60 / π) μ (0.125 + 1 / max(τ, 0.25))]
```

The factor 60 converts from the 6.9 game light scale and 0.115 shader gain. The inverse-depth term compensates for the limited material response of thinner layers. The cap bounds it in clear air. The fade removes excess fill when the sun is low. It changes one material parameter on the CPU and leaves shadow rays, density, optical queries and portable rendering unchanged. The adjustment applies to the marine deck with Earth lighting. Fog below the deck gets a separate pass.

```powershell
./Tools/capture.ps1 -Mode Volume -LightSweep
./Tools/capture.ps1 -Mode Volume -LightSweep -Holdout
```

The calibration used 24 combinations of effective radius 9.2 µm, six depths from 0.3 to 28 and solar elevations 7.5°, 30°, 60° and 90°. The second grid uses 54 different combinations of 4.5, 12 and 22.5 µm, six depths from 0.6 to 35 and elevations of 15°, 45° and 75°. Even the clear references are taken again.

We froze the adjustment before running the second grid. The table gives absolute errors in percentage points of clear-sky illumination. Direct errors are relative to the matching clear beam.

| Columns | Lower-face fill | Median | Mean | Worst |
| --- | --- | ---: | ---: | ---: |
| 24 calibration | Original | 21.69 | 24.16 | 50.59 |
| 24 calibration | Adjusted | 4.72 | 5.81 | 19.94 |
| 54 separate | Original | 16.85 | 21.62 | 51.30 |
| 54 separate | Adjusted | **2.94** | **3.77** | **12.47** |

The worst direct error on the second grid was 0.46 percentage points. The comparison is for a level, continuous cloud under the default atmosphere. Textured clouds, different ambient captures and different exposure or quality settings need their own review.

[Inspect the 54 held-out skies](https://openlevelkit.dev/plugins/openclouds/#ground-light). For example, set the sun to 45°, effective radius to 12 µm and vertical optical depth to 10. A water path of 80 g/m² makes the shadows very faint. In this scene the direct reading accounts for less than 0.01% of the clear total. The adjusted sky still delivers about 49% of the clear total, compared with about 20% before the adjustment. Lowering the sun to 15° shows a case where the original total is closer to the ideal column.

Run this in PowerShell 7 on the private capture folder from the second command above. It checks the complete synthetic grid and writes one JSON array to standard output. Every field is a number. `elevation` is degrees, `radius` is µm and `tau` is vertical optical depth. Multiply the latter two by 2/3 to recover the liquid water path in g/m². `model` is the ideal column's percentage of incident light. `previous`, `total` and `direct` are measured percentages of the **clear total** at the same solar elevation. This denominator keeps the direct component on the same scale as the other bars. The direct error reported above uses the clear direct beam instead.

```powershell
python Tools/check_irradiance.py $holdoutFolder Volume --holdout --chart
```

These comparisons test implementation consistency. A photopic lux estimate from an RGB card is a different quantity from the broadband watts per square metre in the [ground radiation comparison](Scattering.md).

## What the ground station saw

The independent check asks a different question. If we give the renderer observed liquid layers, does it darken the ground by roughly as much as an instrument saw? We used the same 501 accepted minutes at Cabauw and Lindenberg as the [sunlight study](Scattering.md#a-check-against-independent-sunlight-measurements), with dates, Cloudnet inputs, rejection rules and clear-sky model held fixed. The station data were already used to **evaluate** the math. They were kept out of the calibration of the lower-face adjustment.

For each 30-second profile, [the experiment](../Tools/render_columns.py) passes the cloud base, geometrical depth, retrieved water path, mean retrieved radius and an equivalent solar hour to Unreal. The local hour reproduces the elevation at the equator on day 81. It ignores azimuth because the deck is horizontally uniform. Only those inputs reach the game. The cloud base is relative to the ground. We use zero relief, Earth lighting, Balanced native volume, standard atmosphere and the same meter as above.

Each profile needs three readings of the same horizontal gray card. The first is a clear reference at the same elevation. The next two render the deck with adjusted and original fill. We take the ratio to clear for each, then average the two estimates within the minute. We also check the in-engine reference column against the standalone C++ calculation. The whole comparison uses 1,002 profiles and 3,006 lighting states. After each change the capture waits 95 frames and measures both direct and total light.

The observed ratio is [BSRN](https://bsrn.awi.de/) global horizontal irradiance divided by a clear-sky estimate. All errors below are percentage points of the clear reference. Positive bias means the estimate was too bright. The last column measures linear correlation.

| Site, period and sample size | Source | Mean bias | Mean absolute error | Median absolute error | Correlation |
| --- | --- | ---: | ---: | ---: | ---: |
| Cabauw, June 2024, 209 minutes | Reference column | −2.32 | 18.12 | 13.51 | 0.39 |
| | Original card | −24.44 | 26.12 | 20.12 | 0.34 |
| | Adjusted card | −1.09 | 17.64 | 12.81 | 0.39 |
| Cabauw, September 2024, 39 minutes | Reference column | +9.49 | 13.22 | 8.06 | 0.55 |
| | Original card | −10.52 | 14.46 | 12.04 | 0.32 |
| | Adjusted card | +9.76 | 13.16 | 8.34 | 0.55 |
| Lindenberg, August 2023, 253 minutes | Reference column | −6.98 | 18.72 | 11.93 | 0.54 |
| | Original card | −28.06 | 30.24 | 24.16 | 0.41 |
| | Adjusted card | −6.00 | 18.40 | 11.53 | 0.52 |

In June the adjusted fill reduced mean absolute error by **8.48 points** on the pooled sample. It did better on 15 of the 18 dates. Weighting dates equally gave 8.51 points of improvement. Removing any one date gave improvements between 7.805 and 11.474 points. The original renderer made the ground far too dark on average. A constant 0.5 estimate still scored slightly better than the new card on mean absolute error in June (17.27 points). In September the same constant gave 17.28 points.

In September the adjusted version did better on two of four dates. Dropping a single date changed the reduction in mean absolute error from **−1.78 to +16.15 points** depending on which date was omitted. Giving equal weight to each date instead of each minute gave +5.47 points. The small pooled improvement could reverse with a different set of days. The ranges describe sensitivity to coverage and cannot establish statistical confidence.

At Lindenberg the adjustment reduced mean absolute error by **11.84 points**. It helped on 17 of 21 dates. Giving each date equal weight yielded 9.56 points and dropping one date at a time gave reductions of 11.12 to 12.83 points. The constant 0.5 estimate scored 23.12 points. The adjusted sky still ran about 6 points too dark on average.

These ratios compare changes in brightness. A conversion between lux and broadband irradiance depends on the spectrum and sky conditions, as shown in [daylight efficacy measurements](https://doi.org/10.1177/096032718802000405). A game sky cannot reconstruct cloud breaks, nearby shadows, actual aerosol loading or the spectrum at the instrument from a single vertical retrieval. The brightness of a flat card also excludes changes in player exposure, terrain and reflections.

**Reproduce it.** Follow the [Cloudnet data and credit instructions](Optics.md) and [BSRN data conditions and acknowledgements](Scattering.md). We acknowledge ACTRIS Cloudnet, the BSRN stations and the World Radiation Monitoring Center. Ground observations at Cabauw come from Wouter Knap (2024), KNMI, PANGAEA [June](https://doi.org/10.1594/PANGAEA.973260) and [September](https://doi.org/10.1594/PANGAEA.973262). At Lindenberg they come from Stefan Wacker (2026), Meteorologisches Observatorium Lindenberg, PANGAEA [August 2023](https://doi.org/10.1594/PANGAEA.991440). Keep the tables, inputs, captures and logs private. Only aggregate results are recorded here.

Build the editor and the portable `light` utility as above and in the scattering guide. With PowerShell 7 on the path, point `$folder` to the prepared data directory and run the commands below. Each starts fresh offscreen processes, at most 96 profiles per batch.

```powershell
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'cab0624.tab') --render
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'cab0924.tab') --autumn --render
python Tools/check_sunlight.py $folder.FullName (Join-Path $folder.FullName 'lin0823.tab') --lindenberg --render
```

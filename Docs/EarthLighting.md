# Light an outdoor level in Unreal units

Use **Earth Lighting** when the rest of a game already uses physical lighting units. The normal sky remains the default for fixed-exposure levels such as the browser demos.

## Try it

Build the editor target as described in [the setup guide](../README.md). Launch CloudLab with `-game -CloudEarth -CloudFlight`. Look along the wing, descend into cloud and look down through the lower boundary. Try `-CloudEarth -CloudFog` at the airfield. The [sample camera](../Source/CloudLab/CloudLabMode.cpp) uses a repeatable exposure curve based on the simulated sun height. The plugin itself never changes cameras, exposure, post-process volumes or global console variables.

In a game, start at noon with **Clear**. Use one managed Open Cloud Sky with a live skylight capture. Enable **Earth Lighting** and make sure the camera and any post-process volumes allow outdoor exposure. Check [Unreal's EV100 range, pre-exposure and HDR visualization](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) before setting cloud density. Avoid clipping emissive signs, windows and other game effects. A fixed reflection cube needs a suitable HDR range and its own calibration.

- In Blueprint use **Set Earth Lighting** and **Uses Earth Lighting**. The first stores a preference, the second reports what is active. Switching to projection or turning off light management disables the effect. Returning to a managed native volume restores the preference.
- In C++ call `Sky->SetEarthLighting(true)`. Sample the weather as usual. To match existing camera-facing effects to the change in brightness, multiply their artistic radiance by `Sky->EmissionScale(Sample.SunDirection.Z)`. Leave opacity and extinction alone.
- From [Unreal MCP](Automation.md), inspect the actor and use **SetCloudLighting** on a managed native sky. The forecast stays the same.

## From lamp to cloud

[Unreal directional lights](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-physical-lighting-units-in-unreal-engine) specify direct normal illuminance. These settings follow [Epic’s Earth references](https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine).

| Source at zenith | Directional light setting | Angular diameter |
| --- | ---: | ---: |
| Sun | 120,000 lux | 0.545° |
| Full moon | 0.26 lux | 0.568° |

**A light setting is different from ground illuminance.** In the tested UE 5.9 build the atmosphere attenuates both lights, even at the zenith. Leave the source values fixed as the sun descends. Resetting the sun to compensate at every angle would undo part of the sunset.

The lights are white at the source. Sky Atmosphere supplies the slant-path colour. The native disk material uses both atmosphere light indices so the apparent sizes agree with the specular lights. Setting the luminance factor to white removes the default blue lift. The live skylight captures the scene with **Ambient Scale** as its multiplier. Start at one.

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

These comparisons test implementation consistency. A photopic lux estimate from an RGB card is a different quantity from the broadband watts per square metre in the [ground radiation comparison](Scattering.md).

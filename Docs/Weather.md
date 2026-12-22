# A sky you can sample

In CloudLab, press **R** for a passing storm. The camera is under the cell. Press **B** to look across the cell's path from 3.06 km up. Drag the strip to 55%, then towards the end. Watch the central updraft fade while the upper ice shelf remains. Press **B** again to return to the same time in the valley.

## Cross a low deck

Launch [Flight](https://openlevelkit.dev/play/cloudlab/?scene=flight) or press **F**. Look across the wing and drag the strip. The [route](../Source/CloudLab/CloudRoute.h) banks around a 1,560 m radius turn at about 51 m/s horizontally. The eye descends from 850 m to 70 m, then climbs through the layer. One 192-second circuit takes 64 real seconds. Adjust altitude with **Up** and **Down**. **Home** resumes the scripted climb or descent. Use **E** to hide the wing. Toggle **B** or **Billows** to compare the textured deck against the same flight through the unperturbed profile. This is a camera path with a procedural wing, without flight controls or collision physics.

The display samples the [reference column](Optics.md) at the camera. Local optical range describes the distance to 5% transmission if that density continued. Textured clouds contain holes and billows. For a finite path, including one that leaves the layer, query **Sample Liquid Path**. “No limit” means the flat column has zero extinction at this height. You can still be inside a billow, and the ray ahead can enter denser air.

![A foggy runway with the nearest markings still visible](Views/Fog.webp)

Start [Fog](https://openlevelkit.dev/play/cloudlab/?scene=fog) to look along the strip. Switch fog with **G**. Use **E** for a moving bank. Its centre passes the camera at 750 weather seconds. Scrub to compare the onset, peak and clearing from a fixed position. The 25 m intervals help show how the nearer objects keep their contrast.

## Pick a layer

These [profile values](../Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsForecast.h) are artistic starting points for a temperate valley. Real cloud classifications involve structure as well as altitude. The [research notes](Research.md) link the observations and references.

| Preset | Main base to top in km | Look for |
| --- | --- | --- |
| Clear | Empty | A control for light and atmosphere |
| Cirrus | 8.20–9.06 | Wind-stretched high fibres |
| Cirrocumulus | 6.50–7.14 | Small high ripples |
| Cirrostratus | 7.30–8.11 | A thin, broad veil |
| Altocumulus | 3.20–4.43 | Broken middle layers |
| Altostratus | 2.80–5.00 | A soft mid-level sheet |
| Nimbostratus | 0.44–4.74 | Widespread rain at 7 mm/h |
| Stratocumulus | 0.83–1.88 | Broad, low clumps |
| Stratus | 0.32–0.95 | A shallow, grey ceiling |
| Cumulus | 1.17–3.35 | Rounded, bright daytime lobes |
| Cumulonimbus | 0.74–12.24 | A mature cell with local rain |
| StormFront | Changes with age | A single moving life cycle |
| MarineLayer | 0.193–0.570 | Liquid water profile with adjustable relief |
| CoastalFog | Surface–0.120 | Uniform or localized fog with clear sky above |

The two liquid presets use **Liquid** settings. Enter their heights in metres, water path in g/m², fog concentration in g/m³ and droplet radii in µm. **Surface Fog** adds the low layer to any preset. The marine layer uses its own height and water path in place of the artistic scale and cover controls. The reported deck for CoastalFog is empty. Read fog parameters for its height.

For artistic layers, use **Cover Bias** to open gaps or fill them. **Altitude Scale** moves the base. **Depth Scale** changes thickness. **High Cover Scale** adjusts the optional secondary layer between 7.3 and 8.7 km, independently of the main cloud. The reported main base and top describe the envelope. Individual rays can miss the cloud. A clear profile has no optical density.

For sunlight through gaps and moving shadows, enable [Broken](BrokenClouds.md) on a dry preset.

## Set direction, time and scale

- Place one sky upright at unit scale. Its position is the weather origin. Distances in the level and actor queries use centimetres. The XY plane follows Unreal world axes. Heading zero travels towards +X, 90° towards +Y. The heading gives the direction **towards** which the cloud moves.
- For physical directional light units on a native HDR project, see [Earth lighting and the ground measurement](EarthLighting.md). The default game exposure and the WebGPU sky keep their original brightness scale.
- The solar clock uses local solar time, latitude, day of year and a north angle from +X. The moon is opposite the sun. Stars are procedural. This model omits time zones, refraction, a lunar ephemeris and civil calendar conversion. The sun direction points towards the sun. Negate it to get the direction of sunlight entering water.
- **Day Seconds** is the number of weather seconds in one solar day. Zero holds the sun. **Rate** is weather seconds per elapsed second. CloudLab normally advances at 14×. The clock starts at zero, allows direct seeks and stops increasing at 315,576,000 seconds.
- Individual drops move at visual speed, even during a time lapse. **Paused** holds both clocks. **Seek** sets both to the requested time. Identical inputs reproduce the forecast. Temporal rendering history, exposure, frame cadence and local geometry can still affect pixels.
- Seed offsets repeatable noise. Wind advects the primary field. Detail evolves separately. Shear bends the upper column and offsets the spreading shelf. The storm centre is computed analytically, so no simulation warm-up or network service is needed.

## Predict the rain

A default StormFront lasts 1,800 weather seconds. The core begins growing at 3% of the pass, rain starts after 31%, and the centre reaches the origin at 55%. Rain stops at 89% and the anvil fades out by the end. The storm stays clear after the pass. Seek back or load another forecast to replay it.

At peak, the default radius is 4.6 km. In the centre rain measures 36 mm/h, falling smoothly to zero by the radius. The static Cumulonimbus holds the mature profile over the origin. Nimbostratus wets the whole domain. Scale intensity with **Rain Scale**. Lightning is a soft optional illumination pulse in a wet cell. It defaults off.

```cpp
#include "OpenCloudSky.h"

bool ReadPeak(AOpenCloudSky& Sky, FVector SurfaceCm, FOpenCloudsSample& Out)
{
    FOpenCloudsForecast Storm;
    Storm.Preset = EOpenCloudsPreset::StormFront;
    return AOpenCloudSky::EvaluateWeather(
        Storm, 990.0, Sky.GetActorLocation(), SurfaceCm, 1.0, Out);
}
```

This reads a proposed sky. To sample the active one call `Sky.SampleWeather(SurfaceCm, Exposure)`. To inspect an earlier or later time call `Sky.SampleAt(Seconds, SurfaceCm, Exposure, Out)`. Both leave playback alone. Exposure ranges from 0 to 1. Rain fades through the last 13% below the cloud base and stops above it. Use the receiving **surface** position for a water sample.

For a placed sky, **Set Forecast** validates and replaces the full forecast and time. **Seek**, **Set Rate** and **Set Renderer** affect individual playback or display settings. Set **Paused** to inspect a fixed state. Use **Refresh Sky** after changing component options directly.

## Wind, shelter and water

A bounded GPU field places short streaks around each local player's camera. The drops move in world space and recycle outside the visible core. The default fall speed is 8.1 m/s with 34% of the wind carried horizontally. **Observer Exposure** scales streaks for everyone. The **Shelter** control in CloudLab toggles that exposure.

For split screen, call **Set Player Rain Exposure** with a local player controller and a scale from 0 to 1. Zero shelters this player. One clears the override. This multiplier affects only their near-camera field. Each view uses its own position in the storm. A controller never sees the other player's streaks, even if the cameras coincide. The default budget and optional roof check apply per wet view. The global light rig, weather clock and primary observer for sky shading remain shared. The sample tests two local players joining and leaving a game. Stereo headsets and capture cameras need their own validation.

Enable **Check Rain Shelter** to test for a roof while it rains. This costs one visibility trace per exposed local player up the incoming trajectory, ignoring that player’s pawn. **Shelter Height Metres** sets the vertical reach. It defaults to 30 m. **Is Rain Sheltered** offers an explicit trace at another point. A trace is binary. It cannot represent partial coverage, water running off a roof or every drop hitting geometry. Supply your own exposure for more complex receivers. Pure weather samples never trace.

Use the receiving area and actual elapsed hydrological time. Litres equal `rateMmPerHour × areaM2 × seconds / 3600`. One minute of steady 36 mm/h rain over 100 m² gives 60 litres. [OpenWater's rain gauge](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/Rain.md) accumulates fractions, applies uniform depths and tracks actual volume. Keep one gauge per domain. Drive optical impact rings separately. Keep the river wet when the player steps inside.

[Pinewater Valley](https://openlevelkit.dev/play/pinewater/?scene=weather) owns the bridge to other plugins. At 36 mm/h, a 48 by 30 metre catchment receives 14.4 litres per simulated second. Play a front at 32×, step under shelter and check that outdoor water still receives its own share. Wind drives OpenGrass and wetness darkens a worn OpenFootpaths trail without painting new foot traffic. OpenImpostor keeps static views of distant trees. An evolving, translucent storm exposes different internal structure as it grows. The projection samples a shared field instead of storing an atlas of storm ages. Rain streaks use one mesh per local player with GPU motion. The plugin has no dependency on a foliage baker.

## Rendering choices

| Choice | Native desktop | Projection |
| --- | --- | --- |
| Clouds | Unreal Volumetric Cloud, a 128³ procedural field and a separate 2D weather map | A lit weather layer, separate cirrus and up to 15 samples through the nearby tower |
| Light | Sky Atmosphere, two directional lights, optional cloud shadows and real-time sky capture | Analytic sky, changing light and shade. With no volumetric cloud shadow map, cloud shade alone dims the sun |
| Broken deck | Shaped volume, light function and haze shafts | Projected deck with the same light function, field and shafts |
| Marine layer | Textured 3D density in the native volume | Scene-depth integration with 10, 18 or 30 intervals depending on quality |
| Fog | Scene-depth integration to the first opaque surface | Same optical calculation |
| Rain | Streaks plus a low participating medium | Streaks plus projected curtains |
| Best view | Ground, aerial and cloud crossings | Outdoor scenes and distant cells |

Automatic selects native on SM5 or higher where available. Wasm uses the projection. **Economy** takes the fewest samples through each cloud. It lights the marine layer and a broken deck from a shadow map and traces light through the others. **Balanced** and **High** trace light through all of them. High also enables per-sample atmospheric transmittance. Read [the measured costs](Performance.md).

When integrating into an existing world, start with one atmosphere and lighting rig. Turning off **Manage Sun And Sky Light** hides the actor's lights. It still supplies its atmosphere on the native path. Drive your own light from the sampled sun direction and keep its atmospheric sun index consistent. Assign **Reflection Source** to use a fixed cube instead of live sky capture. A fixed cube retains its original image as lighting changes.

The regular projection works best from the ground or the elevated storm camera. The [Marine Layer](Optics.md) adds a local volume for close crossings on this renderer. Other projected decks remain distant sky layers. Multiple overlapping storm cells, physical lightning bolts and automatic replication remain outside this release. Test performance on the actual target. Desktop preview and WebGPU results do not establish console or mobile device support.

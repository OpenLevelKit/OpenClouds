# Designing the sky

This is a rendering study for games. The timeline gives artists repeatable control over a stylised weather cycle. Reference footage is linked for study. No video frames, materials, blueprints or third-party plugin code are distributed here.

## What moves

The [WMO International Cloud Atlas](https://cloudatlas.wmo.int/en/principles-of-cloud-classification-genera.html) names ten genera. Its [levels table](https://cloudatlas.wmo.int/en/some-useful-concepts-levels.html) describes overlapping bands that vary by latitude. Useful starting points in a temperate valley are low bases below 2 km, middle clouds around 2–7 km and high clouds around 5–13 km. A cumulonimbus can grow through all three. Altitude alone cannot distinguish the genera.

These are observations at playback times in accelerated footage. The timestamps refer to video playback. The elapsed atmospheric time varies by clip.

| Study | Visible change | Design consequence |
| --- | --- | --- |
| [Convection over Logroño](https://commons.wikimedia.org/wiki/File:Timelapse_CUMULONIMBUS_sobre_Logro%C3%B1o._Convecci%C3%B3n_07-05-2018.webm), 0–28 s | Towers rise from a common deck. One crown feathers downwind as another rises. | Grow depth separately from base altitude. Shear the upper part and keep a remnant after the core weakens. |
| [Cumulus over Troy](https://commons.wikimedia.org/wiki/File:Cumulus_cloud_over_troy_accel_10.webm), 18–110 s | Lower dark fragments cover a much brighter backlit tower. | Preserve separate drift and lighting across layers. Let the underside deepen before the shower. |
| [Clouds time lapse](https://commons.wikimedia.org/wiki/File:Clouds_time_lapse.webm), 0–28 s | A bright summit spreads into a thin cap. A new lobe pierces it later. | Keep soft anvils and denser cauliflower edges in the same cloud. |
| [Local cell lifting](https://commons.wikimedia.org/wiki/File:Lifting_of_a_Thunderstorm_Cell_timelapse_-_visualization.webm), 5–30 s | Irregular windows of light narrow overhead. The scene beneath changes with them. | Drive direct light, diffuse fill, wind and water from the same weather state. |
| [CIRA daytime cumulus](https://commons.wikimedia.org/wiki/File:Daytime_Cumulus_Clouds_Pepper_the_Upper_Midwest_(CIRA_2024-07-18_-_nolabels_portrait).webm), 1–7 s | New small cells develop over broad, patchy regions. | Evolve detail independently of horizontal advection. Avoid sliding one noise layer across the sky. |

The [National Weather Service cell life cycle](https://www.weather.gov/spotterguide/life) suggests dry growth, a mature rainy stage and dissipation. A [nimbostratus deck](https://cloudatlas.wmo.int/en/explanatory-remarks-nimbostratus.html) calls for a separate, widespread precipitation mode. A repeatable storm pass should be easy to seek, including moments before rain and after it has cleared.

## The Unreal tradeoffs

[Epic's 5.9 cloud guide](https://dev.epicgames.com/documentation/unreal-engine/volumetric-cloud-component-in-unreal-engine) describes a volume material, approximate multiple scattering, conservative density and two shadow paths. Start with one scattering octave and Beer shadow maps for ground views. Tune the shadow footprint and surface strength separately from atmospheric shafts. [Sky Atmosphere](https://dev.epicgames.com/documentation/unreal-engine/sky-atmosphere-component-in-unreal-engine) supplies the scattering medium and two atmospheric lights. Real-time [sky light capture](https://dev.epicgames.com/documentation/unreal-engine/sky-lights-in-unreal-engine) adds a separate budget for reflections and diffuse response.

The [5.9 release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes) describe experimental WebGPU support and a fix for cloud rendering in specific split-screen and cube capture configurations. Test actual packaged frames on both browser tiers. Run the native volume path separately. User reports of [shadow artifacts](https://forums.unrealengine.com/t/cloud-shadows-artifact-sky-atmosphere/2666618) and [noise](https://www.reddit.com/r/UnrealEngine5/comments/17ls9tq/) motivate sunrise, camera cuts, moving clouds, an explicit quality choice and independent shadow controls. Those reports are not benchmarks of 5.9.

- [Nubis, Evolved](https://www.guerrilla-games.com/read/nubis-evolved) discusses near-field cost and temporal issues with fast motion. [Frostbite's work on clouds](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/s2016_pbs_frostbite_sky_clouds.pdf) provides context for extinction and light transport. Separate large-scale shape from fine erosion so quality changes preserve the storm.
- [NVIDIA's rain study](https://developer.download.nvidia.com/SDK/10/direct3d/Source/rain/doc/RainSDKWhitePaper.pdf) splits movement, sprite expansion and shading. Keep a bounded local streak field and shade far rain as a continuous curtain. A static octahedral atlas fits distant trees. A storm changes shape and transmittance with every frame, so its distant representation also needs to respond to time, wind and lighting.
- [An Epic forum discussion on rain](https://forums.unrealengine.com/t/the-most-efficient-way-to-create-rain-particles/459742) highlights the problem of indoor exposure. Keep shelter explicit and separate from weather at the ground. Do not infer collision or hydrology from the number of visible streaks.

## Flight and fog

[Liquid optics](Optics.md) links the MASE and C-FOG observations to the model parameters. It also describes the ACTRIS Cloudnet profile tests and the visible targets in Unreal. [Scattering](Scattering.md) compares the angular distribution against a numerical droplet calculation and ground brightness against independent BSRN observations at Cabauw and Lindenberg. Use these tests to distinguish changes to density, light transport and the final display.

## Public feature survey

These are advertised capabilities, not performance or compatibility tests of competing products.

| Reference | What it offers | Question to test here |
| --- | --- | --- |
| [Ultra Dynamic Sky](https://www.fab.com/listings/84fda27a-c79f-49c9-8458-82401fb37cfb) | Multiple cloud renderers, a weather system, celestial simulation and multiplayer features | Can one seekable clock drive both a full desktop sky and a browser preview? |
| [Sky Creator](https://www.fab.com/listings/39b1579f-305c-47c5-809e-74fb7d5ec520) | Multi-layer weather presets, occlusion, particles and surface effects | Can a sample query local rain and hand it to water and ground systems without plugin dependencies? |
| [SkyCloudPro](https://www.fab.com/listings/7eae2041-4167-46e1-a8ed-8459f2aed59c) | Native cloud renderer, procedural data, C++ source and a single active genus | Can high wisps persist over a moving convective layer? |
| [Dynamic Volumetric Sky](https://www.fab.com/listings/42582516-7bd9-498c-8904-0bb871f846a3) | Fly-through volumes and time of day | How does a ground-view approximation differ from a true volume? |
| [Vapor](https://github.com/mxcop/vapor) | Public Unreal cloud rendering research inspired by Nubis | Can all density assets be regenerated and reviewed alongside source? |

The goal here is a small independent plugin that is easy to install, automate and measure, with a real multi-plugin scene. This study does not establish feature parity or a universal frame-rate advantage.

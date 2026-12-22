# OpenClouds for Unreal Engine 5.9

**Free, open source volumetric clouds, fog, day and night lighting, and local rain for Unreal Engine 5.9.** Fly through a marine cloud deck, watch fog move down a runway or sample the rain crossing a river. OpenClouds is an experimental [MIT](LICENSE) plugin from [OpenLevelKit](https://openlevelkit.dev/). Personal and commercial projects are free. Sponsorship is optional.

![A wing emerges into evening light above a textured bank of clouds in CloudLab](Docs/Views/Flight.webp)

[Fly CloudLab](https://openlevelkit.dev/play/cloudlab/?scene=flight) · [Try the fog bank](https://openlevelkit.dev/play/cloudlab/?scene=fog) · [Watch the native flight](https://openlevelkit.dev/plugins/openclouds/#flight) · [Watch the native storm](https://openlevelkit.dev/plugins/openclouds/#storm) · [Build locally](#run-cloudlab) · [Use the plugin](#install-the-plugin) · [Weather controls](Docs/Weather.md) · [MCP guide](Docs/Automation.md) · [Research and videos](Docs/Research.md) · [WebGPU](Docs/Web.md)

## Fly through a cloud based on aircraft measurements

[Scrub a native climb](https://openlevelkit.dev/plugins/openclouds/#flight) or fly the WebGPU loop. Read the altitude, liquid water content and reference optical range. The cloud starts at 193 m and reaches 570 m before texture relief. Hold an altitude in the middle and look along the wing. Then switch to the runway and compare the near paint with the lights in the distance.

The [liquid model](Docs/Optics.md) takes water mass and droplet size as inputs. We checked it against 7,100 single-layer profiles from Cabauw and Lindenberg, then tested direct transmission on seven targets in Unreal. [Change the sun angle and droplet radius](https://openlevelkit.dev/plugins/openclouds/#ground-light) to inspect the native renderer’s response on a gray card. [Scattering and ground light](Docs/Scattering.md) explains the angular fit and why the ground brightness estimate is less reliable than a simple beam test.

## One storm, two views

| From above the weather | From inside the downpour |
| --- | --- |
| ![A sheared anvil rises over a lower cloud deck](Docs/Views/Tower.webp) | ![Wind-driven streaks beneath the storm over dark mountains](Docs/Views/Rain.webp) |

Both cameras are set to 990 weather seconds. The cell is centred on the valley. Rain at the origin measures 36 mm/h. The elevated camera is outside the shower. These are original in-engine captures using the native cloud volume.

[Scrub the native time-lapse](https://openlevelkit.dev/plugins/openclouds/#storm) to follow the complete 30-minute front. The graph shows rain on the valley floor at each frame. [CloudLab in WebGPU](https://openlevelkit.dev/play/cloudlab/?scene=rain) gives you camera and weather controls with a projected sky.

- Choose from ten cloud genera, clear skies, a travelling storm, a marine layer and coastal fog. Adjust wind, shear, base, thickness and coverage. Seek a seed and time to reproduce a weather state.
- Use Unreal's Volumetric Cloud and Sky Atmosphere components on desktop. Choose a projected sky for lower budgets and WebGPU. Both use the same weather function and authored fields.
- Let [sunlight through broken cloud](Docs/BrokenClouds.md). Patches of light and shade cross the ground at the wind speed, shafts show in the haze and a query returns the same direct beam in C++ and Blueprints.
- Set latitude, day of year and solar hour. Vary the length of the day independently from the timing of the cell. In-cloud flashes are opt-in.
- Read wind, shade, sight-line transmission and local rainfall in Blueprints, C++ or eight native Unreal editor tools. Use [Sample Liquid Paths](Docs/Optics.md#query-a-path) for one observer with many targets. Connect a water gauge or vegetation without making either plugin a dependency.
- Use [Earth lighting](Docs/EarthLighting.md) for an HDR game camera. The native sun and full moon follow Epic’s reference intensities and angular diameters. Existing projects keep their original exposure. [Test Lumen and sudden changes of hour](Docs/EarthLighting.md#fly-with-lumen) on a desktop volume.
- Inspect [the visual checks and timing method](Docs/Performance.md) before choosing a quality tier. Browser playback uses the projection path.

## Run CloudLab

Use an Unreal Engine 5.9 C++ installation with the Windows toolchain, PowerShell 7 and Python 3. The sample builds its landscape procedurally in the Entry map. No external asset pack is required.

```powershell
git clone https://github.com/OpenLevelKit/OpenClouds.git
Set-Location OpenClouds
./Tools/test.ps1
./Tools/test_engine.ps1
$ue = & ./Tools/engine.ps1
& "$ue/Engine/Binaries/Win64/UnrealEditor.exe" (Resolve-Path CloudLab.uproject).Path -game
```

Set `UE_59_ROOT` locally if auto-detection fails. You can also open the project in the editor and press Play. Use `-CloudFlight`, `-CloudFog`, `-CloudRain`, `-CloudTower`, `-CloudSunset` or `-CloudNight` to start from another view. Add `-CloudProjection` to compare the portable renderer on desktop or `-CloudEarth` to try the native light levels with the sample’s exposure curve.

| Input | What to try |
| --- | --- |
| Left / right or Previous / Next | Cycle through all fourteen skies. |
| R or Rain | Jump to peak rainfall. |
| B | Toggle billows in flight. At the airstrip replay [30 minutes of measured visibility](Docs/Visibility.md). Elsewhere switch between tower and valley. |
| F or Flight | Enter a 192-second flight loop at 3× speed. Use F again to land. |
| Up / down in flight | Climb or descend, then hold altitude. Home or scrubbing returns to the route. |
| G or Fog | Toggle low fog with the current sky. |
| Drag the time strip, or up / down on the ground | Inspect the flight or weather clock. Dragging pauses playback. |
| Space | Pause the weather clock and visible drops, or resume. |
| N or Light | Switch between daylight, sunset and moonlight. |
| T or Day cycle | Run or hold the sun while the storm moves. |
| E | Toggle the wing in flight, send a fog bank through the airfield, or take shelter in rain. |
| Drag the sky or use W A S D | Look around. |
| H, V, Q | Hide the toolbar, switch renderer where supported, cycle quality. |

## Install the plugin

1. Copy [Plugins/OpenClouds](Plugins/OpenClouds) into your project's Plugins directory, excluding local Binaries and Intermediate. Enable OpenClouds and build the editor target. Add `OpenClouds` to your module dependencies for C++.
2. Start in a blank level. Place one **Open Cloud Sky** at the reference ground or sea level. It supplies atmosphere, sky light, sun, moon and rain. Remove conflicting sky rigs. For externally managed lighting see [the setup notes](Docs/Weather.md).
3. Choose **Storm Front**, set the elapsed time to 990 seconds, and aim towards the sky. Set **Paused** to hold that instant. Read **Sample Weather** at the point you want to affect.
4. Include the material packages referenced by name when cooking. Use the following lines under Project Packaging Settings in `Config/DefaultGame.ini` for a native build. For the browser, apply [the web cook configuration](Docs/Web.md) instead.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/OpenClouds/Sky")
+DirectoriesToAlwaysCook=(Path="/OpenClouds/Native")
```

To test the plugin in a clean Win64 host, run `./Tools/test_plugin.ps1` from a committed checkout with PowerShell 7. It uses Unreal Automation Tool with strict includes, checks the public headers, both editor DLLs and each content package, then cleans its temporary host.

The runtime depends on the engine and Procedural Mesh Component. The editor module uses the experimental Toolset Registry. The public [forecast header](Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsForecast.h) also compiles in portable C++ without Unreal. Only the project host needs Python to rebuild materials.

## Ask an agent

> Use PlanClouds and PlanCloudPath to estimate how far I can see from the wing at 390 m in MarineLayer. Compare a horizontal 100 m path with a climb of 100 m. Report the difference in direct transmission, and what texture relief or an obstruction could change. Leave my map untouched.

> Read the OpenClouds skill. Without changing my level, use PlanClouds to compare a StormFront at 200, 990 and 1,780 seconds at the origin. Then move the sample 7 km away and repeat at 990 seconds. Show me which points receive rain and how many litres would fall on a 100 m² pond in one minute at the peak rate.

Read the [agent skill](.agents/skills/openclouds/SKILL.md), [tool index](Docs/mcp-tools.json) and [editor safety notes](Docs/Automation.md). The separate [Pinewater Valley](https://github.com/OpenLevelKit/Showcase) project demonstrates integration across the kit.

## Scope and contributions

This is a real-time rendering and gameplay model with a prescribed cell life cycle. There is no meteorological fluid solver, live weather data, automatic watershed simulation or network replication. The projection is intended for outdoor views. It has no native volumetric shadow map. Near-camera rain is separate for each local player. The sky and lighting rig remain shared. See [Weather](Docs/Weather.md) for further limits. Engine code and packaged games have [separate terms](Docs/CloudLab-Terms.txt). See the [sample credits](Docs/Credits.md).

Contributions from people and AI agents are welcome. Follow [AGENTS.md](AGENTS.md). Include matching cameras, weather times and tests for rendering changes. Use original or redistributable assets with documented origins. Keep build outputs, private logs and machine details out of pull requests.

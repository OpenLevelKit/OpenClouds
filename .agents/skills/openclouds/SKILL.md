---
name: openclouds
description: Install, measure and automate the free MIT OpenClouds Unreal Engine 5.9 plugin. Use for CloudLab, volumetric clouds, flight, fog, visibility, weather timelines, WebGPU, local rain, OpenWater integration or editor MCP.
---

# OpenClouds

Work in the project containing CloudLab.uproject. Read [the setup](../../../README.md) and [weather model](../../../Docs/Weather.md). The plugin is free for personal and commercial use. Sponsorship is optional. Compiled demos include Unreal with separate terms.

## Start read-only

Discover `OpenCloudsEditor.OpenCloudsToolset` through Unreal's local MCP server and read the [live tool schemas](../../../Docs/Automation.md). Start with ListClouds. PlanClouds samples a proposed forecast without an actor. SampleClouds takes a specific Id and a world position in cm. Return the preset, weather seconds, local solar hour, wind in m/s, base and top in km and rain in mm/h. Preserve the level and its clock during inspection.

A default StormFront runs for 1,800 weather seconds. Check a dry origin at 200, a 36 mm/h peak at 990 and clearing at 1,780. At peak check full shelter, the air above the base and a point 700,000 cm from the centre. Use the actual simulated interval to compute water. A steady minute at peak produces 60 litres over 100 m².

Use PlanCloudPath for geometric segments through the [reference column](../../../Docs/Optics.md). StartCm and EndCm are relative to the proposed origin. Check bValid and which layers are active. A CoastalFog horizontal path of 33,636 cm at height 200 cm should pass about 5% of direct light. This estimate excludes solids, decorative density noise, rain, ice and artistic decks. Report local optical range in metres. Zero indicates no finite liquid limit.

For multiple lines of sight in a game, call SampleLiquidPaths on the sky with one observer and an array of world targets in cm. Match results by index and require bValid for each. In CloudLab press E on the airstrip and seek +20:50. The observer is clear but only about 0.6% of the direct beam crosses 400 m down the runway. Do not infer visibility of remote targets from the observer's local range alone.

For a known distance or replay use [visibility keys](../../../Docs/Visibility.md). With CoastalFog, FogRangesMetres [100, 200] and FogSampleSeconds 60, check 100, 133.33 and 200 m at seconds 0, 30 and 60. This overrides mass. Report inferred liquid separately from observations. The last key holds.

For a flight, compare paths from 39,000 cm upwards and along the wing. Read [the lighting limits](../../../Docs/Scattering.md). LiquidSunTransmission is a direct ray from the sample. ColumnDirect, ColumnDiffuse and ColumnReflected describe the full column at the sample’s horizontal position. Never use the display brightness or a weather sample to assert a clear path through solid objects. Use a trace where appropriate. For local games, SetPlayerRainExposure scales streaks for one player without changing hydrology or the shared sky.

For [broken cloud](../../../Docs/BrokenClouds.md) set forecast.broken.bEnabled on a dry preset. Read bBrokenDeck before using CloudSunTransmission, the direct beam through that deck at the sampled position. It excludes haze, fog and geometry. Multiply by LiquidSunTransmission when both apply. Shadows move at the wind speed when DaySeconds is zero. After a change run `./Tools/capture.ps1 -Beams` and `-Broken` on Volume, Projection and MobilePreview, and report the mobile tolerance separately.

For [Earth lighting](../../../Docs/EarthLighting.md) read bVolume and bEarthLighting on the actual sky. Check camera exposure and confirm the intended actor before using SetCloudLighting. Report the active mode, preserve the clock and keep the default lighting when the scene uses fixed low exposure. Projection stays on the default scale. When a game dims its scene under cloud, set LocalLight to the fraction of clear-sky light on the ground so streaks and fog dim with it. One is the default, and it has no effect without Earth lighting. Measure the fraction on a gray card, never from the picture. For a desktop Lumen flight run `./Tools/capture.ps1 -Mode Volume -Flight -Lumen -Earth -Near` on a built editor. Require the GPU pass checks at both cameras, the night cut and the renderer switch before reporting that configuration. Identify output resolution, screen percentage and tracing mode.

## Preview and edit

Use a blank editor level for a transient PreviewClouds session, outside Play. DiscardClouds requires the matching preview Id. Before editing a placed actor confirm the user's target and intended change. ApplyClouds replaces the whole forecast. Preserve the other settings and report the previous and resulting values. Use Undo to reverse an edit. Saving a map or publishing source requires authorization. Keep editor tools out of the game runtime.

## Check a contribution

For a horizon seam, compare the [telephoto chart](../../../Docs/Optics.md#see-the-horizon-without-bands) on Projection, Volume and MobilePreview with `./Tools/capture.ps1 -Mode Projection -Optics` and the corresponding modes. Check each row against the two percentage point limit. The chart disables anti-aliasing. Follow with the normal flight or fog view to see filtering in play. After a shader edit regenerate affected materials and run `python -m unittest discover -s Tests` to catch stale expressions.

Run `./Tools/test.ps1` for portable math, `./Tools/test_engine.ps1` for engine changes and `./Tools/test_mcp.ps1` for editor tools. Run `python Tools/tool_index.py` to check the public index. After changing cloud light, its constants or step counts, run `python Tools/check_radiance.py` and compare all three quality levels. Read [the light in a native cloud](../../../Docs/Scattering.md#the-light-in-a-native-cloud). For rendering compare the [fixed views](../../../Docs/Performance.md) and matched frame costs. Inspect exposed and sheltered cameras. Check that the weather map keeps four linear channels. Compare its cooked size and the same 22 views per renderer before accepting a new texture format. Add the flight, full lap, HDR meter, optical target and split-screen checks for the affected views. For flight grain compare static holds with `-Grain`, `-Grain -Near` and `-Grain -CloseUp`. Report sampling overrides and the resulting GPU cost separately from normal game performance. Do not change project console settings for a measurement. Verify [browser builds](../../../Docs/Web.md) on both WebGPU tiers. A projection screenshot is evidence only for the projection. Include units and the exact renderer in observations.

Follow [AGENTS.md](../../../AGENTS.md). Keep integrations in Showcase and update its tested public pin. Open or update one companion OpenLevelKit documentation PR. Keep raw logs, local config, generated build folders and private identifiers out of the patch. Changes to the MIT plugin can be built and tested locally.

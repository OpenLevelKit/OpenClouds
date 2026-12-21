# OpenClouds automation

OpenClouds is free MIT software. Copy the complete plugin folder into an Unreal Engine 5.9 project and rebuild the editor target. The editor module registers `OpenCloudsEditor.OpenCloudsToolset` with Toolset Registry. Use your editor's local MCP server. Inspect the live tool schemas before calling anything. The [machine-readable index](mcp-tools.json) summarizes names and access modes. The runtime and packaged games do not start an MCP server.

| Tool | Purpose |
| --- | --- |
| ListClouds | Read live skies and origin samples in Play or the current editor world. |
| PlanClouds | Read a proposed forecast at an offset in centimetres, without creating an actor. |
| PlanCloudPath | Read direct transmission between offsets in centimetres through the marine layer and fog. Pass seconds for a moving bank. Check bValid. |
| SampleClouds | Read an existing sky by Id at any time and world position in centimetres without seeking. |
| PreviewClouds | Create a transient preview in an editor level with no placed OpenCloudSky, outside Play. |
| ApplyClouds | Change the forecast and elapsed time on the specified editor actor outside Play. Placed actors support Undo. |
| SetCloudLighting | Enable or disable Earth lighting on a managed native sky by Id outside Play. Leaves the forecast and camera alone. Placed actors support Undo. |
| DiscardClouds | Remove only the matching transient preview outside Play. |

Use the exact Id returned by ListClouds or PreviewClouds. A preview is temporary. Replacing a preview invalidates its old Id. ApplyClouds changes the entire forecast, so carry through every setting you want to retain. The tools never save a level. Use a blank test level without another sky, directional light or atmosphere when previewing.

Check `bVolume` and `bEarthLighting` on the live actor. An agent can use SetCloudLighting with the target Id and a boolean Enabled. Check the game's [exposure range](EarthLighting.md) before opting in. Query the result and preserve the previous setting when making a temporary comparison. A light setting changes the render, so PlanClouds has no active renderer or light setting to report.

Pass explicit exposure for point samples. Rain fades near the base and vanishes above it. A local camera roof check affects visible streaks. It never performs a trace on behalf of these read-only queries.

## Try a read-only check

> Find the OpenClouds editor tools and inspect their schemas. Use PlanClouds on StormFront with a 1,800 second duration, a 4.6 km radius and wind at 8 m/s. Sample the origin at 200 and 990 seconds. At the later time also sample 700,000 cm north and the origin under full shelter. Return rain in mm/h, the base and top in km and the solar hour. Leave actors, clocks and files untouched.

At the origin expect 0 then 36 mm/h. With exposure zero or the offset above expect 0 at the peak. The origin sample is at the centre of the downpour at 55% of the timeline.

## Measure a sight line

> Use PlanClouds with CoastalFog at (0, 0, 200) cm. Read LiquidOpticalRangeMetres. Multiply by 100 to get centimetres. Call PlanCloudPath on the same forecast from that point to (range in cm, 0, 200). Require bValid and bSurfaceFog. Check the direct transmission. Do not create or edit an actor.

With the default mass expect about 336.36 m and 0.05. The [column model](Optics.md) excludes texture relief, other artistic decks and opaque occluders. With MarineLayer and default liquid settings, test a vertical line from zero to 80,000 cm. Expect an optical depth of about 13.94. Reject a failed call even if the numbers in its default struct look plausible.

To test an [authored visibility sequence](Visibility.md), use CoastalFog with `liquid.fogRangesMetres` set to `[100, 200]` and `liquid.fogSampleSeconds` set to 60. Read at 0, 60 and then 30 seconds. Expect 100, 200 and 133.33 m. The midpoint follows linear extinction. Repeat the path test for each of these ranges.

### Reproduce the moving bank

> Use the local OpenClouds editor MCP tools in read-only mode. Check their schemas. Match the CloudLab runway at 1,250 seconds with CoastalFog, 8 m/s wind at heading 0, fog mass 0.095 g/m³, bank radius 260 m, initial centre (-880, 0) m and fog wind fraction 0.075. Keep other defaults. Use PlanClouds at (-43000, 0, 2200) cm and PlanCloudPath from there to points 100, 200 and 400 metres along +X. Check validity and report local extinction and each direct percentage. Explain why the camera can be clear with fog ahead. Leave actors and files untouched.

The [readout at +20:50](Visibility.md) should show locally clear air, then 92.4%, 34.3% and 0.6% direct light. The equivalent runtime call is [Sample Liquid Paths](Optics.md#query-a-path). This example is checked by the editor MCP test and the camera regression.

## Try an editor preview

> In a blank level, list skies. Stop if a placed sky exists or Play is active. Use PreviewClouds for the storm at 990 seconds and keep the returned Id. Use SampleClouds to check its end at 1,800 seconds. Confirm that the original preview time is unchanged. Use ApplyClouds on that preview only to see Nimbostratus at 85 seconds. Then use DiscardClouds on the preview Id and verify that the original list is restored. Do not save.

Run `./Tools/test_mcp.ps1` after `./Tools/test_engine.ps1` to exercise a new disposable editor session. The script verifies it owns the session before any writes. Refresh the metadata after a tool change with `python Tools/tool_index.py --write`.

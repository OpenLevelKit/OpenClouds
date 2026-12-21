Fly through a marine cloud layer and send a bank of fog across an airstrip in CloudLab for Unreal Engine 5.9. The wing, fog and clouds share the same camera and clock. Try the fourteen skies, change the hour or follow a storm over the valley.

**Build 2** fixes bands when looking across the top of fog or a marine layer. It also improves long, nearly horizontal sight lines in the MIT plugin. [Compare the measured targets](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/Optics.md#see-the-horizon-without-bands) or [scan the fog horizon](https://openlevelkit.dev/plugins/openclouds/#horizon).

- [Fly the route](https://openlevelkit.dev/play/cloudlab/?scene=flight) and drag the time strip. Use the up and down arrows to hold an altitude, Home to rejoin, B for the flat reference layer and E to hide the wing.
- [Visit the airfield](https://openlevelkit.dev/play/cloudlab/?scene=fog) and press E for a moving bank. Drag to +20:50 and compare the 100, 200 and 400 m beams. Use G to compare with a clear view. Press B to replay [observed visibility at Pallas](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/Visibility.md).
- The MIT source adds liquid water and droplet inputs, sight-line queries in Blueprint, C++ and editor MCP, and local-player rain exposure. Sample Liquid Paths checks multiple targets in one call. Native projects can opt into [Earth lighting and the HDR meter](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/EarthLighting.md). Read the [optical tests](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/Optics.md) and [lighting limits](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/Scattering.md).

[Play CloudLab](https://openlevelkit.dev/play/cloudlab/) · [Controls and hosting](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/Web.md) · [Runtime terms](https://github.com/OpenLevelKit/OpenClouds/blob/v0.2.0-wasm.2/Docs/CloudLab-Terms.txt)

This experimental browser build uses a projected sky with scene-depth integration for marine clouds and fog, a local storm volume and a bounded rain field on the Forward and Deferred WebGPU paths. For the native volumetric cloud renderer, use the plugin in the source tree. The plugin is free under MIT. The compiled demo includes separately licensed engine code.

Verify the Shipping ZIP with the adjacent SHA-256 file and serve the extracted Wasm folder over an isolated web origin. Opening index.html from disk does not start the demo.

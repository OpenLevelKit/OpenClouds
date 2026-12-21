# Choosing a cloud budget

Match the camera and the weather before comparing renderers. The volume resolves a cloud from the inside and contributes to atmospheric lighting. The projection shades the sky with a 2D field and limits extra integration to the local storm. In the browser the projection is the only path.

| Native volume | Desktop projection |
| --- | --- |
| ![Balanced ray-marched cloud and lower layer](Views/Tower.webp) | ![Projected sky with a bounded local storm](Views/Projection.webp) |

The same CloudLab camera at 990 weather seconds sees the mature plume. The projected layer loses parallax, some self-shadowing, interaction with distant ground and the full lower deck when viewed from above. It preserves the cell's path, upper shear, timing and gameplay samples. The [forecast](Weather.md) also drives the rain and light over the river in Pinewater Valley.

## Profile the whole scene

Run these checks on Windows from the repository root after `./Tools/test_engine.ps1`. Install Pillow for the visual checks. Close other GPU workloads. Inspect the controls, layer examples, growing cell, anvil, clearing, backlighting, moon and shelter in each fresh capture folder.

```powershell
./Tools/capture.ps1 -Mode Volume
./Tools/capture.ps1 -Mode Projection
./Tools/capture.ps1 -Mode MobilePreview
foreach ($mode in 'Balanced','Projection','Economy','High') {
    ./Tools/benchmark.ps1 -Mode $mode -Pairs 3
}
```

The fixed camera suite checks 22 frames per mode at 1920 × 1080. [The comparator](../Tools/check_capture.py) checks the ordered state log, renderer, exposure and image changes between matched times or treatments. The Windows mobile preview uses D3D11 with ES3.1 feature level. Use the [WebGPU tests](Web.md) for the compiled game. A passing difference test alone says little about artistic quality.

## Follow a continuous storm

The [native time-lapse](https://openlevelkit.dev/plugins/openclouds/#storm) uses the tower camera. It looks across the front from 3.06 km up while the gauge stays on the valley floor. To reproduce it, run the following after rebuilding the editor target.

```powershell
./Tools/capture.ps1 -Mode Volume -Sequence
```

The editor steps the default StormFront at a fixed solar hour of 14. The 241 pictures are spaced 7.5 weather seconds apart, including the endpoints at zero and 1,800. Capture waits 51 engine frames per image for temporal effects. The sequence checker compares consecutive luminance frames and checks the rising and falling rain curve. Inspect motion and cloud edges in the results too.

The private capture directory contains `Storm000.png` through `Storm240.png` and `sequence.json`. Each row in `samples` gives the main layer's base in km, top in km and rainfall in mm/h at the weather origin. Row 132, counting from zero, is the same instant as the **Tower** still. At 15 images per second the film runs at 112.5× speed. The regular game uses a separate playback rate.

Repeat with `-Mode Projection -Sequence` to compare the portable representation on desktop. In a matched run the two renderers produced identical readings for all 241 frames. They resolve different detail, lighting and depth.

## Weather map cost

The 1024 × 1024 map packs regional cover, cloud lobes, edge erosion and ice filaments into four linear channels. The BC7 version keeps all channels and mip levels. In a matched WebGPU cook its exported payload measured 1,398,637 bytes, down from 5,592,918 for linear BGRA8. Those numbers describe one cooked texture before transport compression. Platforms can choose a different on-device format. The separate 128³ volume stays uncompressed on the native path.

Before and after changing the 2D map format, each renderer passed 22 fixed views. Equal weighting of all frames, pixels and RGB channels gave mean absolute differences of 0.30/255 in Balanced volume, 0.37/255 in desktop Projection and 0.29/255 in the Windows mobile preview. These differences include any variation from temporal rendering. Check any replacement map in the tower, backlit edges and high cloud filaments as well as the averages.

## Measured desktop run

The [BC7 weather map revision](https://github.com/OpenLevelKit/OpenClouds/tree/2daa5c2c339862342865075705e1e3e2b41c00c3) ran on Windows with the Unreal Engine 5.9 Development editor in offscreen game mode, D3D12 SM6, 1920 × 1080, VSync off, no texture streaming or HUD. Each cell below reports **median GPU time for the whole frame in milliseconds**. The [runner](../Tools/benchmark_clouds.py) requests 720 CSV frames per process, takes the final 480, alternates scene order and reports the median of three run medians. The clock holds cloud positions and lighting while drops continue moving. Sixty processes covered four modes and five scenes.

| Mode | Clear | Cumulus | Exposed rain | Sheltered rain | Tower |
| --- | ---: | ---: | ---: | ---: | ---: |
| Projection | 0.838 | 0.846 | 0.915 | 0.882 | 0.784 |
| Economy volume | 0.906 | 1.123 | 1.377 | 1.293 | 1.314 |
| Balanced volume | 0.905 | 1.196 | 1.709 | 1.682 | 1.695 |
| High volume | 0.906 | 1.457 | 2.702 | 2.566 | 2.926 |

Frame time includes CPU scheduling. The table pairs the median frame time and the median of each run's p95 frame time, in milliseconds.

| Mode | Cumulus median / p95 | Rain median / p95 | Tower median / p95 |
| --- | ---: | ---: | ---: |
| Projection | 1.622 / 2.292 | 1.653 / 2.299 | 1.514 / 2.078 |
| Economy volume | 1.848 / 2.463 | 1.907 / 2.560 | 1.723 / 2.338 |
| Balanced volume | 1.859 / 2.275 | 1.936 / 2.606 | 1.824 / 2.539 |
| High volume | 1.878 / 2.532 | 2.495 / 4.231 | 1.985 / 3.737 |

Start with Balanced for native desktop and measure on your target. Economy reduced storm GPU time here. High raised tower GPU time to 2.926 ms. The difference between exposed and sheltered rain ranged from 0.027 to 0.136 ms. These small differences include run-to-run variation. The order even reversed in an [earlier test using the linear weather map](https://github.com/OpenLevelKit/OpenClouds/blob/bf8c47d6206d3aa3ad376458baf5dc0ba20672f5/Docs/Performance.md). They cannot isolate a precise per-drop cost.

The tower looks from a different altitude, so compare modes within a column. Editor CSV timers overlap and timings depend on the device, driver, scene and frame pacing. These data do not predict mobile, console or browser performance.

## What changes with quality

The volume uses one cloud component, a 128³ procedural shape and detail texture, a 1024² weather texture, a conservative test for empty height bands and one approximate multiple-scattering octave. Economy uses cloud shadow maps. Balanced and High use ray-marched volume shadows. High raises view and reflection samples and enables per-sample atmospheric light transmittance. Assigning a fixed reflection cube can avoid continuous sky capture.

The projection reuses the weather texture, estimates the lower cloud front, looks up the field towards the light for relief and integrates the local tower in at most 15 steps. Browser packaging excludes the 3D texture and all three desktop materials. The rain field uses a single mesh with a bounded number of quads. The vertex shader moves and recycles streaks. No actor or collision query is created per drop.

| Quality | Maximum streak quads |
| --- | ---: |
| Economy on either renderer | 1,024 |
| Projection at Balanced or High | 2,048 |
| Native Balanced | 4,096 |
| Native High | 8,192 |

Set observer exposure to zero to hide streaks. The cloud deck and distant precipitation remain. Optional shelter testing adds one visibility query during local rain. For shallow water, compare optical rings and physical deposits [separately](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/Rain.md).

## Rebuild the original fields

The checked-in assets are ready for use. Rebuilding rewrites Unreal packages. Use a disposable checkout and a built editor target with the Python Script Plugin enabled.

```powershell
$ue = & ./Tools/engine.ps1
$file = (Resolve-Path CloudLab.uproject).Path
$editor = "$ue/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
& $editor $file -run=OpenCloudsBake -unattended -NoP4 -nosound
& $editor $file -run=pythonscript "-script=$PWD/Tools/build_materials.py" -AllowCommandletRendering -RenderOffscreen -d3d12 -sm6 -unattended -NoP4 -nosound
```

For shader-only work skip the texture bake and set `OPENCLOUDS_MATERIALS` locally to a comma-separated selection of `volume,beer,stars,projection,rain,terrain`. Rebuild all affected graphs. Inspect [the shader source](../Tools/Shading), rerun the captures and scan the changed assets for local paths and metadata. Keep raw CSVs, logs, intermediate files and private verification stages outside version control.

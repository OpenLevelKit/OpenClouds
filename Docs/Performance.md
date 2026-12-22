# Choosing a cloud budget

Match the camera and the weather before comparing renderers. The volume resolves a cloud from the inside and contributes to atmospheric lighting. The projection shades the sky with a 2D field and adds local integration for the storm, marine cloud deck and fog. In the browser the projection is the only path.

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

The fixed camera suite checks 22 frames per mode at 1920 × 1080. Resolutions here refer to output. Unless a test fixes the screen percentage, Unreal can render internally at a lower resolution and reconstruct the result. One native run used 1400 × 788 internally for a 1920 × 1080 output. [The comparator](../Tools/check_capture.py) checks the ordered state log, renderer, exposure and image changes between matched times or treatments. The Windows mobile preview uses D3D11 with ES3.1 feature level. Use the [WebGPU tests](Web.md) for the compiled game. A passing difference test alone says little about artistic quality.

## Inspect a cloud crossing

Use the same editor build in each mode. These checks use the default sample quality. Flight tests 29 poses, holds, lighting changes and airfield views. It includes four times in an [observed clearing](Visibility.md) and 33 horizontal beam readings. [Optics](Optics.md) measures target contrast. Split starts two local players in the same place, changes each player’s exposure, moves one outside the storm and returns to a single view.

```powershell
foreach ($mode in 'Volume','Projection','MobilePreview') {
    ./Tools/capture.ps1 -Mode $mode -Flight
    ./Tools/capture.ps1 -Mode $mode -FlightLap
    ./Tools/capture.ps1 -Mode $mode -Optics
    ./Tools/capture.ps1 -Mode $mode -Split
}
./Tools/capture.ps1 -Mode Volume -FlightSequence
```

**FlightLap** follows a complete descent and climb in daylight with normal quality settings. It runs through two more seconds after the 192 s route wraps. The 777 poses, spaced every quarter weather second, allow four engine frames per pose after warm-up. The check measures adjacent images during both crossings and around the seam. A pass measures continuous appearance at those poses. It cannot rule out flicker between them or guarantee a frame rate.

The flight recording follows 143 to 192 weather seconds at solar hour 18.15. There are 361 poses, eight engine frames at each and 56 extra warm-up frames. [The checker](../Tools/check_flight.py) matches each reading to an independent altitude, liquid content and optical range calculation. It also flags abrupt changes between consecutive frames.

For [the website film](https://openlevelkit.dev/plugins/openclouds/#flight), add **-CloseUp** to the last command. It uses a separate offscreen Unreal process with `r.VolumetricRenderTarget.Mode 1`, `r.VolumetricCloud.DistanceToSampleMaxCount 2` and `r.VolumetricCloud.SampleMinCount 8`. This spends more samples on nearby wisps and reduces grain at the top of the deck. Those settings apply only to the capture. They can increase rendering costs for the whole level. The plugin leaves the project's global settings alone.

Try [Earth lighting](EarthLighting.md) on a native volume using `./Tools/capture.ps1 -Mode Volume -Flight -Earth`. Run `./Tools/capture.ps1 -Mode Volume -Meter` to check the HDR gray card before judging the displayed image.

For a project using software Lumen, [check the actual GPU passes](EarthLighting.md#fly-with-lumen) and measure how the lighting recovers after a hard cut.

### Tune a native flight camera

For an aircraft that actually enters the clouds, start with **Near** on Balanced. [Epic's quality modes](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine) support opaque intersections in modes 0 and 1. These profiles share the same cloud material and use the same sun, camera and density. They trade ray length and resolution against cost.

| Profile | Render target mode | Distance to reach maximum samples | Minimum samples |
| --- | ---: | ---: | ---: |
| Engine settings in this test | 0 | 15 km | 2 |
| Near | 0 | 2 km | 8 |
| CloseUp | 1 | 2 km | 8 |

To fly the native sample with **Near**, run these commands from a built CloudLab checkout on Windows. Switch to `$profiles.CloseUp` to compare. Omit the last argument to restore the usual settings in a new process.

```powershell
$ue = & ./Tools/engine.ps1
$profiles = Get-Content ./Tools/flight_profiles.json -Raw | ConvertFrom-Json
& "$ue/Engine/Binaries/Win64/UnrealEditor.exe" (Resolve-Path CloudLab.uproject).Path -game -CloudFlight "-ExecCmds=$($profiles.Near)"
```

A large sample cap alone can leave a thin cloud close to the camera undersampled. Near uses more, shorter steps on short rays and keeps the lower trace resolution. CloseUp also raises trace resolution. Verify the GPU cost in each level before changing project settings. These console variables affect every view in the process. OpenClouds itself never sets them.

```powershell
./Tools/capture.ps1 -Mode Volume -Grain
./Tools/capture.ps1 -Mode Volume -Grain -Near
./Tools/capture.ps1 -Mode Volume -Grain -CloseUp
./Tools/benchmark.ps1 -Flight -Mode Balanced -Pairs 3
```

In five static poses we held the cloud, camera and lighting still for 64 frames, then compared 16 consecutive frames. [The test](../Tools/check_grain.py) measures a 640 × 760 region to the left of the wing in a 1920 × 1080 capture. These values are mean frame-to-frame RMS luma changes on a 0–255 scale.

| Weather time | Default | Near | CloseUp |
| --- | ---: | ---: | ---: |
| 0 s, above | 0.874 | 0.493 | 0.494 |
| 33.5 s, descending | 0.756 | 0.517 | 0.614 |
| 39 s | 0.689 | 0.533 | 0.718 |
| 53.5 s, inside | 0.498 | 0.483 | 0.485 |
| 159.25 s, climbing | 1.371 | 0.665 | 1.900 |

Near gave the smallest changes at every pose. The gain was most visible while climbing out. The higher trace resolution of CloseUp can reveal more fine detail and shimmer. Neither measurement covers head motion, moving shadows or stereo views.

| Engine settings | Near |
| --- | --- |
| ![Grain in a cloud wisp as the aircraft climbs](Views/EdgeDefault.webp) | ![The same view with more ray steps near the wing](Views/EdgeNear.webp) |

The images are frame 16 of the climb hold. Click either image for a larger view. The numerical comparison used the original captures before resizing.

### Native sampling cost

We measured the same three cameras in three separate passes per profile, rotating the order. The [benchmark](../Tools/benchmark_clouds.py) checks the active console variables, cloud samples and camera height before accepting a run. Times are whole-scene milliseconds at 1920 × 1080 in a UE 5.9 development editor process on Windows, D3D12 SM6, without VSync. Each figure is the median of three runs. Each run retained the final 480 frames of 720. The range spans all three GPU medians.

| Camera | Profile | GPU ms (range) | Frame median | Frame p95 | Frame mean |
| --- | --- | ---: | ---: | ---: | ---: |
| Above, 850 m | Engine | 2.04 (2.02–2.05) | 2.24 | 3.19 | 2.34 |
| | Near | 2.93 (2.88–2.93) | 2.63 | 5.71 | 3.14 |
| | CloseUp | 3.13 (3.03–3.14) | 2.35 | 4.85 | 3.44 |
| Crest, 638 m | Engine | 1.52 (1.49–1.52) | 1.93 | 2.60 | 1.99 |
| | Near | 1.91 (1.91–1.91) | 2.13 | 2.92 | 2.22 |
| | CloseUp | 1.96 (1.96–1.98) | 2.15 | 3.02 | 2.25 |
| Inside, 390 m | Engine | 1.53 (1.52–1.55) | 1.92 | 2.57 | 2.00 |
| | Near | 2.17 (2.13–2.18) | 2.40 | 3.41 | 2.48 |
| | CloseUp | 2.65 (2.65–2.68) | 2.76 | 4.44 | 2.96 |

Near cost about 0.40 to 0.88 ms more GPU time across these three views. Use differences **within** each set of runs. Even the same camera can give different timings in separate sessions. Editor overhead, queueing and the GPU clock can change while profiling.

### Remove bands at the cloud edge

A thin bright top can lie between two samples. Near the wing, even a small camera motion can make the samples skip the entire top. The [projected renderer](../Tools/Shading/LiquidPath.hlsl) now keeps each end of the interval, estimates the change in normalized height and integrates the [liquid profile](../Tools/Shading/Marine.hlsl) between them. It spends shorter steps at the inversion and uses a distance grid tied to the eye near grazing angles. Opaque depth can shorten the last interval without moving the earlier samples.

| Earlier midpoint samples | Integrated intervals |
| --- | --- |
| ![Parallel bands across the wing at the cloud edge](Views/PortableBefore.webp) | ![The same cloud crossing with the new sampling](Views/PortableAfter.webp) |

These images show the last frame of a stationary hold 33.5 weather seconds into the flight at Balanced quality on the desktop projection. [See the view from above](Views/PortableTop.webp). The browser runs the projected material with its own hardware and graphics settings.

The shader treats the sum of optical depths from the Sun and the eye as linear in optical distance within a step. For endpoint depths A and B and d = |B − A|, the interval average of the exponential is exp(−min(A, B)) × (1 − exp(−d)) / d. The small-d limit uses 1 − d/2 for the ratio. Two nearby height samples approximate how a crest shadows its neighbour. The projected illumination is an approximation. The flat calibration deck uses the closed-form optical depth.

- **Economy** allows 10 intervals, **Balanced** 18 and **High** 30. Carrying one endpoint adds one profile lookup for the ray. Opaque depth and low transmission can end the loop early.
- Each desktop test used the same 640 × 760 region, warm-up and 16 frames per pose as the native grain test. We compared each ordinary render to a separate 144-interval render **of the same shader**. Each entry below is the mean over poses of the mean per-frame RMS luma difference. Smaller means closer agreement under refinement. Light and sampling changed together. This test cannot measure agreement with real clouds.
- The second set uses different route times selected before scoring. Both sets share the same sky, camera route and weather seed.

| Weather seconds | Earlier Balanced | Revised Balanced | Worst pose, earlier → revised |
| --- | ---: | ---: | ---: |
| 0, 33.5, 39, 53.5, 159.25 | 7.35 | 3.70 | 16.08 → 8.65 |
| 18, 30, 37, 157.5, 171 | 7.61 | 4.09 | 12.81 → 7.92 |

For the desktop projection at Balanced with default lighting, the comparison flags a mean of 6 or more or any pose reaching 12. These are visual regression limits chosen between the two implementations. Other hardware and changes in reconstruction need visual review.

We repeated both sets with the [horizon correction](Optics.md#see-the-horizon-without-bands). The projection still gave means of 3.70 and 4.09 with worst poses of 8.65 and 7.92. On Windows Mobile Preview the means were 3.72 and 4.17 with worst poses of 8.84 and 8.10. Each comparison uses its own renderer for the reference. This checks how the image changes when we increase the sample count. It cannot predict image quality on a phone.

Run this pair and use the capture folders printed by each command. For the first set, omit `-Holdout` on both runs and `--holdout` in the comparison.

```powershell
./Tools/capture.ps1 -Mode Projection -Grain -Holdout
./Tools/capture.ps1 -Mode Projection -Grain -Holdout -Dense
python Tools/check_grain.py $ordinaryFolder Projection --holdout --reference $denseFolder
./Tools/benchmark.ps1 -Flight -Mode Projection -Pairs 3
```

### Projected flight cost

We profiled the integrated renderer before the horizon correction in 27 offscreen Unreal 5.9 Development editor sessions on Windows. Each of three passes rotated the quality order for each camera. D3D12 SM6, 1920 × 1080 output, normal screen percentage settings, VSync off. Each of the nine conditions uses three runs, retaining the final 480 of 720 frames per run. Figures are medians of run statistics for the whole scene in milliseconds. Ranges span the three GPU medians.

| Camera | Profile | GPU ms (range) | Frame median | Frame p95 | Frame mean |
| --- | --- | ---: | ---: | ---: | ---: |
| Above, 850 m | Economy | 0.950 (0.947–0.964) | 1.903 | 2.554 | 1.969 |
|  | Balanced | 0.986 (0.978–0.996) | 2.287 | 3.498 | 2.385 |
|  | High | 1.037 (1.027–1.044) | 2.209 | 3.491 | 2.380 |
| Crest, 638 m | Economy | 0.946 (0.945–0.950) | 2.166 | 3.455 | 2.277 |
|  | Balanced | 0.980 (0.972–1.001) | 2.361 | 3.668 | 2.494 |
|  | High | 1.010 (1.010–1.028) | 2.095 | 3.225 | 2.249 |
| Inside, 390 m | Economy | 0.964 (0.963–0.965) | 3.049 | 4.844 | 3.206 |
|  | Balanced | 1.000 (0.994–1.002) | 3.144 | 5.365 | 3.344 |
|  | High | 1.049 (1.047–1.060) | 2.078 | 3.614 | 2.316 |

On this desktop the increase from Economy to High was 0.064 to 0.087 ms of GPU time. The order can reverse for wall-clock frame times because CPU work and pacing dominate here. These timings include the wing, landscape and other passes. Profile your browser and hardware separately before choosing quality for a mobile project.

### Cost of the horizon correction

The [telephoto test](Optics.md#see-the-horizon-without-bands) exposed rounding errors when a long ray barely touches a layer. To check the fix we kept the editor build and scene constant and swapped just the saved projected liquid material between runs. The earlier material is from `v0.2.0-wasm.1`. Both use 18 intervals at Balanced.

The 40 fresh editor sessions used the same Windows, D3D12 SM6, 1920 × 1080, VSync off and 480 of 720 frames protocol as above. For each pair we alternated which material ran first across passes. The flight set used four passes per camera. The fog set used two and included the above and inside cameras as controls. Times are whole-scene GPU milliseconds, measured to 0.001 ms per run. Each material column gives the median across runs. The last column spans **individual** pairs, revised minus earlier.

| Camera | Pairs | Earlier | Revised | Paired change |
| --- | ---: | ---: | ---: | ---: |
| Above, 850 m | 6 | 0.988 | 0.990 | −0.007 to +0.004 |
| Crest, 638 m | 4 | 0.973 | 0.979 | −0.005 to +0.009 |
| Inside, 390 m | 6 | 0.986 | 0.991 | −0.007 to +0.008 |
| Uniform fog, 22 m | 2 | 0.927 | 0.927 | −0.001 to +0.001 |
| Moving bank, 22 m | 2 | 0.918 | 0.920 | −0.019 to +0.023 |

The median differences were small on this desktop. Individual changes had both signs in every view. Two pairs in the bank give a particularly weak estimate. These runs cannot resolve the cost of the shader alone or predict mobile GPU time.

### Cost of software Lumen in flight

```powershell
./Tools/benchmark.ps1 -Lighting -Mode Balanced -Pairs 4
```

These native flights use [Earth lighting](EarthLighting.md#fly-with-lumen), Near sampling, Balanced volume, mesh distance fields and 100% screen percentage. **Screen** requests no dynamic global illumination and screen space reflections. **Lumen** requests software Lumen global illumination and reflections. The [two profiles](../Tools/flight_profiles.json) share the same cloud budget. Use the separate GPU pass check before profiling. The timing runs verify requested settings without running the GPU profiler capture.

Windows UE 5.9 Development editor in offscreen game mode, D3D12 SM6, 1920 × 1080, no VSync. We rotated the two lighting settings across four passes per camera, retaining the last 480 of 720 frames from each of the 24 sessions. All columns show whole-scene milliseconds, with the median per-run statistic across the four passes. Ranges span the GPU medians.

| Camera | Profile | GPU ms (range) | Frame median | Frame p95 | Frame mean |
| --- | --- | ---: | ---: | ---: | ---: |
| Above, 850 m | Screen | 3.320 (3.300–3.325) | 2.709 | 5.350 | 3.755 |
|  | Lumen | 3.742 (3.695–3.753) | 3.839 | 6.041 | 4.341 |
| Crest, 638 m | Screen | 2.143 (2.135–2.165) | 2.480 | 3.800 | 2.639 |
|  | Lumen | 2.506 (2.499–2.542) | 3.221 | 4.402 | 3.307 |
| Inside, 390 m | Screen | 2.494 (2.462–2.513) | 2.809 | 4.264 | 2.940 |
|  | Lumen | 2.853 (2.810–2.935) | 3.602 | 5.490 | 3.788 |

Changing both lighting features added 0.36 to 0.42 ms of median GPU time in these sparse views. The cloud cost alone cannot be isolated here. A detailed environment can change Lumen costs substantially. Compare only the paired profiles in this table. The other flight measurements used different settings.

## Test many targets from one observer

For markers or AI sight lines use [Sample Liquid Paths](Optics.md#query-a-path). Run `./Tools/test_engine.ps1 -PathBenchmark` to compare a batch with 40 calls to the scalar function.

Both tests look horizontally down a line of targets at 2 m height, 25 m apart, from 25 m to 1 km. The marine layer and ground fog are active at weather second 70. The first case has two range keys and uniform fog. The second has 256 keys and a moving 450 m radius bank. Each batch validates and evaluates one forecast, then integrates each individual segment. The scalar loop repeats the forecast work for each ray.

| Query at 40 targets | Single calls, total µs | Batch µs | Speedup |
| --- | ---: | ---: | ---: |
| Uniform fog | 6.66 (6.60–6.87) | 1.48 (1.48–1.52) | 4.5× |
| Moving bank | 13.28 (13.18–13.43) | 3.21 (3.20–3.23) | 4.1× |

These are game thread times in microseconds in three Windows UE 5.9 Development editor processes on one desktop. Each process warms both paths with 250 repetitions per method, then alternates their order over ten pairs of 250 repetitions each. Each repetition tests all 40 targets with reused arrays. We report the median of the process medians with their range. The timed C++ section excludes Blueprint dispatch, constructing targets, collision queries and rendering. Resolution and GPU settings have no input to these queries. No speed threshold is enforced. The accompanying engine regression checks the values and ordering, including empty lists and invalid inputs.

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

Start with Balanced for native desktop and measure on your target. Economy reduced storm GPU time here. It then lit every cloud from a shadow map, so expect its present cost to be higher and nearer to Balanced. High raised tower GPU time to 2.926 ms. The difference between exposed and sheltered rain ranged from 0.027 to 0.136 ms. These small differences include run-to-run variation. The order even reversed in an [earlier test using the linear weather map](https://github.com/OpenLevelKit/OpenClouds/blob/bf8c47d6206d3aa3ad376458baf5dc0ba20672f5/Docs/Performance.md). They cannot isolate a precise per-drop cost.

The tower looks from a different altitude, so compare modes within a column. Editor CSV timers overlap and timings depend on the device, driver, scene and frame pacing. These data do not predict mobile, console or browser performance.

## Flight and fog costs

The [interleaved run](https://github.com/OpenLevelKit/OpenClouds/tree/7db56132b0fd9faf5e40c623802b8191891fae58) used the same desktop editor configuration and the original lighting. It predates the optional Earth setting and the revised projected sampling above. After warming materials, run `./Tools/benchmark.ps1 -Liquid -Mode Compare -Pairs 4`. The order of the cameras reverses on each pass and each mode takes each position once per camera.

- **Above** is the start of the flight over the marine layer at 850 m. **Inside** is 53.5 weather seconds into the same route at 390.18 m. Both show the wing.
- **Fog** sees the airstrip at 22 m through uniform surface fog. **Bank** uses the same camera with a moving patch at 750 seconds. The test checks that the camera is in its core.

Times are milliseconds for the **whole scene**. Each figure takes the median of four processes, using the last 480 frames of each 720-frame capture. The GPU column includes the lowest and highest run medians. In total 64 processes contributed 30,720 steady frames.

| Camera | Renderer | GPU ms (range) | Frame median | Frame p95 | Frame mean |
| --- | --- | ---: | ---: | ---: | ---: |
| Above | Projection | 1.01 (0.97–1.03) | 3.21 | 5.90 | 3.62 |
| Above | Economy | 0.96 (0.96–0.97) | 3.33 | 5.66 | 3.67 |
| Above | Balanced | 4.58 (2.07–4.74) | 3.36 | 7.51 | 6.36 |
| Above | High | 8.02 (7.75–8.35) | 3.32 | 8.12 | 10.58 |
| Inside | Projection | 1.01 (0.98–1.01) | 3.00 | 5.85 | 3.48 |
| Inside | Economy | 0.98 (0.96–0.98) | 3.13 | 5.85 | 3.63 |
| Inside | Balanced | 2.15 (2.01–2.23) | 3.07 | 7.67 | 5.21 |
| Inside | High | 5.57 (5.30–5.91) | 2.98 | 7.27 | 7.29 |
| Fog | Projection | 0.95 (0.95–0.97) | 3.05 | 5.63 | 3.40 |
| Fog | Economy | 1.05 (1.04–1.06) | 2.85 | 5.56 | 3.62 |
| Fog | Balanced | 1.05 (1.03–1.08) | 2.92 | 6.34 | 3.66 |
| Fog | High | 1.05 (1.05–1.07) | 2.89 | 6.15 | 3.69 |
| Bank | Projection | 0.96 (0.95–0.96) | 2.79 | 5.43 | 3.29 |
| Bank | Economy | 1.05 (1.05–1.05) | 2.92 | 5.67 | 3.61 |
| Bank | Balanced | 1.06 (1.05–1.07) | 2.97 | 5.87 | 3.72 |
| Bank | High | 1.06 (1.04–1.08) | 2.89 | 5.81 | 3.56 |

The view from above is a costly case for ray-marched self-shadowing. Compare the appearance of the cloud top with Economy before trading detail for speed. The spread of the Balanced measurements above the deck was particularly wide. Unreal’s GPU timer and game frame intervals cover different work and frames can queue. Frame spikes affect the mean even when the median stays low. These numbers cannot isolate a pass or predict a frame rate on another device.

## Broken deck costs

These commands compare one Stratocumulus sky as an even sheet and as a [broken deck](BrokenClouds.md):

```powershell
foreach ($Mode in 'Balanced','Projection','Economy','High') {
    ./Tools/benchmark.ps1 -Broken -Mode $Mode -Pairs 3
}
```

They ran on Windows with a dedicated graphics card that was otherwise idle, using the Unreal Engine 5.9 Development editor in offscreen game mode, D3D12 SM6, 1920 × 1080, VSync off, no texture streaming or HUD. The CloudLab camera sits at 70 m and looks towards the sun. Weather is held at time 0. Each process captures 720 frames, uses the first 240 as warm-up and measures the last 480. The order reverses on each pass. Four modes, four skies and three passes make 48 processes.

Figures are **median GPU milliseconds for the whole frame**, with the lowest and highest run medians for the full deck.

| Mode | Even sheet | Broken deck (range) | Added | Without shafts | Without shafts or cloud shadows |
| --- | ---: | ---: | ---: | ---: | ---: |
| Projection | 0.84 | 1.04 (1.04–1.04) | 0.20 | 0.90 | 0.89 |
| Economy volume | 1.09 | 1.38 (1.38–1.39) | 0.29 | 1.30 | 0.99 |
| Balanced volume | 1.13 | 1.87 (1.86–1.89) | 0.73 | 1.68 | 1.37 |
| High volume | 1.32 | 3.01 (2.91–3.09) | 1.69 | 2.80 | 1.93 |

Shafts add 0.09 to 0.21 ms. Set `HazeRangeMetres` to 0 to remove them. Turning off `bCloudShadows` saves about 0.3 ms at Economy and Balanced and 0.9 ms at High, but the sun then ignores the gaps. The median of the p95 frame times rose from 2.29 to 2.84 ms at Balanced and from 2.68 to 4.25 ms at High.

The scene has little geometry, so a dense level may pay more for the light on the ground. The mobile preview was not timed. These figures do not predict another device, a console or a browser.

The benchmark finishes shader compilation during the warm-up and rejects a run with anything left to compile. An earlier version did not, and reported a broken deck at Economy as cheaper than an even sheet because its material was not ready.

## What changes with quality

The volume uses one cloud component, a 128³ procedural shape and detail texture, a 1024² weather texture, a conservative test for empty height bands and one approximate multiple-scattering octave [corrected for the length of each step](Scattering.md#the-light-in-a-native-cloud). Balanced and High march through the volume towards each light. So does Economy, with fewer than half of the view samples of Balanced. For the marine layer and a broken deck, Economy reads a cloud shadow map instead. A broken deck takes four times as many reflection samples, because the default steps are longer than the deck is deep. We have not timed marched light at Economy, the step correction, its depth read per pixel, the coloured scattering or the extra reflection samples. Timings on this page predate them. High raises view and reflection samples and enables per-sample atmospheric light transmittance. Assigning a fixed reflection cube can avoid continuous sky capture.

The projection reuses the weather texture, estimates the lower cloud front, looks up the field towards the light for relief and integrates the local tower in at most 15 steps. Browser packaging excludes the 3D texture and all eight desktop materials. The rain field uses a single mesh with a bounded number of quads. The vertex shader moves and recycles streaks. No actor or collision query is created per drop.

| Quality | Maximum streak quads per local player |
| --- | ---: |
| Economy on either renderer | 1,024 |
| Projection at Balanced or High | 2,048 |
| Native Balanced | 4,096 |
| Native High | 8,192 |

Set observer exposure to zero to hide streaks. The cloud deck and distant precipitation remain. Optional shelter testing adds one visibility query per exposed local player during rain. Extra fields are created when the local player roster changes and released on removal or clearing. For shallow water, compare optical rings and physical deposits [separately](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/Rain.md).

## Rebuild the original fields

The checked-in assets are ready for use. Rebuilding rewrites Unreal packages. Use a disposable checkout and a built editor target with the Python Script Plugin enabled.

```powershell
$ue = & ./Tools/engine.ps1
$file = (Resolve-Path CloudLab.uproject).Path
$editor = "$ue/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
& $editor $file -run=OpenCloudsBake -unattended -NoP4 -nosound
& $editor $file -run=pythonscript "-script=$PWD/Tools/build_materials.py" -AllowCommandletRendering -RenderOffscreen -d3d12 -sm6 -unattended -NoP4 -nosound
```

For shader-only work skip the texture bake and set `OPENCLOUDS_MATERIALS` locally to a comma-separated selection of `volume,beer,stars,earth,projection,liquid,rain,terrain,airframe,meter,broken,brokenbeer,brokensky,beams,window,shafts,skyshafts`. Rebuild all affected graphs. Run `python -m unittest discover -s Tests` to check the embedded HLSL in 15 source materials. This catches stale expressions, including edits to shared blocks. It does not validate wiring, shader compilation or a cooked build. Inspect [the shader source](../Tools/Shading), rerun the captures and scan the changed assets for local paths and metadata. Keep raw CSVs, logs, intermediate files and private verification stages outside version control.

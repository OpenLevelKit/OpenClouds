# CloudLab for WebGPU

CloudLab is the Unreal Engine 5.9 sample compiled to WebAssembly. The browser uses the [projected cloud renderer](Weather.md#rendering-choices) with Forward or Deferred mobile shading. The marine layer adds local ray integration against opaque scene depth on both tiers. The native desktop path uses Unreal’s volumetric component. The source plugin is free under MIT. Read [the demo terms](CloudLab-Terms.txt) before running the compiled engine.

## Start a view

Use a current desktop WebGPU browser with hardware acceleration on HTTPS or loopback. Open the [CloudLab picker](https://openlevelkit.dev/play/cloudlab/) and choose flight, fog, cumulus, tower, rain, sunset or night. Launching downloads the engine and the cooked assets. The documentation alone starts no game. Press R to move under the rain, B to move above it, and drag the time strip to replay its growth. See [all controls](../README.md#run-cloudlab).

- [Flight](https://openlevelkit.dev/play/cloudlab/?scene=flight) follows the wing through 193–570 m of reference cloud. Drag the strip to 28% to look through the cloud and 47% to pass below it. Press **G** to fly into fog. **E** hides the wing and **B** toggles billows.
- [Fog](https://openlevelkit.dev/play/cloudlab/?scene=fog) looks down a runway. Use **G** for a clear control and **E** for the moving bank. Drag to +12:30 to stand in its centre. Try +20:50 to see a [clear observer looking into the bank](Visibility.md). Press **B** for a recorded clearing.

The sample accepts only named scenes and tier choices. For a direct link to a view, append `?scene=tower&tier=forward` to the versioned game folder. Arbitrary command-line arguments from a URL are disabled.

## Run a download locally

Use the [prerelease files](https://github.com/OpenLevelKit/OpenClouds/releases/tag/v0.2.0-wasm.1) and the engine's local server. A file URL cannot supply the isolation and byte-range headers the engine needs.

```powershell
$zip = 'CloudLab-0.2.0-wasm.1-Shipping.zip'
$hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
$pin = (Get-Content 'CloudLab-0.2.0-wasm.1-SHA256.txt' -Raw).Trim()
if ($pin -cne "$hash  $zip") { throw 'Checksum mismatch' }
Expand-Archive -LiteralPath $zip -DestinationPath ./cloudlab-browser
python "$env:UE_59_ROOT/Engine/Platforms/Wasm/Build/Tools/web/serve.py" --root ./cloudlab-browser/Wasm --bind 127.0.0.1
```

## Build a candidate

Use a clean checkout, Windows, PowerShell 7, the MSVC x64 tools, a current Git, Python 3.10+, Node.js, Chrome with WebGPU and Unreal Engine 5.9 with Wasm installed. Set `UE_59_ROOT` to the engine installation and `WASM_EMSDK_ROOT` to the activated engine-compatible SDK. This build uses Emscripten 6.0.10. Set `OPENLEVELKIT_RELEASE_CHECKS` to a private UTF-8 file outside the checkout, one excluded term per line. Include private identities, contact details, organisations, paths, host and hardware identifiers. Never publish the list or raw reports.

```powershell
python -m pip install brotli pillow playwright
python -m unittest discover -s Tests
node --test Tests/launcher.test.mjs
./Tests/verification.ps1
$out = Join-Path (Split-Path -Parent $PWD.Path) 'cloudlab-release'
./Tools/wasm.ps1 -OutputFolder $out
python Tools/package_wasm.py verify --folder $out --engine $env:UE_59_ROOT
```

Stop on failure. Choose a fresh external folder. The wrapper builds from committed inputs in an isolated workspace. It passes `-CustomConfig=CloudLabWeb` to the Windows cook host. The [cook profile](../Config/Custom/CloudLabWeb/DefaultGame.ini) removes native-only cloud materials and the 3D texture. The verifier checks the actual cooked inventory. Setting a staging option in the Wasm platform configuration alone is insufficient.

The wrapper checks engine manifests, the hosting plan, WebGPU browser scenes, extracted content, the archive and its independent checksum. Add `-KeepStage` to keep a private stage copy or `-CaptureFrames` for screenshots. Only this run's temporary workspace is eligible for cleanup. The separate release folder must contain the Shipping ZIP and its SHA-256 file. Keep the independent copy in `build/` for final verification.

## Verify an isolated host

The release sits on a versioned path with cross-origin isolation, correct MIME types, Brotli negotiation and byte ranges. Preserve the engine's notices. Keep storage private behind the static asset endpoint.

```powershell
$url = 'https://play.openlevelkit.dev/cloudlab/v0.2.0-wasm.1/'
python Tools/check_wasm.py --engine $env:UE_59_ROOT --url $url --host-only
python Tools/check_wasm.py --engine $env:UE_59_ROOT --url $url
python Tools/check_wasm.py --engine $env:UE_59_ROOT --url $url --browser msedge
```

The host check runs Unreal Web Doctor with container hashing. The browser check opens every entry on both tiers and exercises gameplay and input. Use `--shots <folder>` for private output. Use `--stage ./cloudlab-browser/Wasm` in place of the URL for loopback testing.

## Release review

Verify the external two-file folder immediately before upload. Tag the tested commit. Prepare a GitHub draft prerelease with title **CloudLab 0.2.0-wasm.1 for WebGPU**, [the reviewed notes](../.github/wasm-release.md) and the two files. Run **Publish Wasm prerelease** on main with the release ID, SHA-256 of the independent checksum file and publishing disabled. The workflow checks the draft, title, notes, downloads, tag, current main and test results. Review the successful dry run before enabling publication. Publish or deploy only with explicit authorization.

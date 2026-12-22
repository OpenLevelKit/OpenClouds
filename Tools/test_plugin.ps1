# Smoke test the plugin in UAT's fresh host without any CloudLab module.
[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT)

$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
. "$PSScriptRoot/verification.ps1"
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Repo=(Get-Item -LiteralPath "$PSScriptRoot/..").FullName
$Tracked=git -C $Repo status --porcelain -- Plugins/OpenClouds
if ($LASTEXITCODE -or $Tracked) { throw 'Use committed OpenClouds inputs.' }
$Run='plugin-'+[guid]::NewGuid().ToString('N')
$Logs=New-Item -ItemType Directory -Path "$Repo/build/$Run"
Write-Output "Private host log in build/$Run"
Invoke-CloudLabVerification {
    param($Work)
    $HostRoot=Join-Path $Work 'CloudLab'
    $InputRoot=Join-Path $HostRoot 'Plugins/OpenClouds'
    $Files=git -C $Repo ls-files -- Plugins/OpenClouds
    if ($LASTEXITCODE -or !$Files) { throw 'No tracked plugin files.' }
    git -C $Repo checkout-index "--prefix=$HostRoot/" -- $Files
    if ($LASTEXITCODE) { throw 'Unable to export the plugin.' }
    Invoke-CloudLabBuildPaths -EngineRoot $Root -ProjectRoot $HostRoot -Command {
        param($Engine,$Lab)
        & "$Engine/Engine/Build/BatchFiles/RunUAT.bat" BuildPlugin "-Plugin=$Lab\Plugins\OpenClouds\OpenClouds.uplugin" `
            "-Package=$Lab\Package" -TargetPlatforms=Win64 -StrictIncludes -NoP4 -utf8output *> "$Logs/host.log"
        if ($LASTEXITCODE) { throw 'Isolated Win64 plugin build failed.' }
    }
    $Package="$HostRoot/Package"
    foreach ($File in 'OpenClouds.uplugin','Binaries/Win64/UnrealEditor-OpenClouds.dll',
             'Binaries/Win64/UnrealEditor-OpenCloudsEditor.dll',
             'Source/OpenClouds/Public/OpenCloudSky.h','Source/OpenClouds/Public/OpenCloudsForecast.h',
             'Source/OpenClouds/Public/OpenCloudsOptics.h','Source/OpenClouds/Public/OpenCloudOpticalTypes.h',
             'Source/OpenClouds/Public/OpenCloudsScattering.h','Source/OpenClouds/Public/OpenCloudsBroken.h') {
        if (!(Test-Path -LiteralPath "$Package/$File" -PathType Leaf)) { throw "Missing $File" }
    }
    $Base=(Get-Item -LiteralPath $InputRoot).FullName.TrimEnd('\')+'\'
    $Assets=Get-ChildItem -LiteralPath "$Base/Content" -Recurse -Filter *.uasset -File
    if (!$Assets) { throw 'Missing source assets.' }
    foreach ($File in $Assets) {
        if (!$File.FullName.StartsWith($Base)) { throw 'Unexpected asset path.' }
        $Name=$File.FullName.Substring($Base.Length)
        if ((Get-FileHash -LiteralPath "$Package/$Name").Hash -cne (Get-FileHash -LiteralPath $File.FullName).Hash) {
            throw "Unexpected packaged content in $Name"
        }
    }
    Write-Output "Verified standalone Win64 build, editor modules, public headers and $($Assets.Count) assets."
}

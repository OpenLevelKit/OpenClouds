# Run after test_engine.ps1. Use a fresh capture directory each time.
[CmdletBinding()]
param(
    [ValidateSet('Volume','Projection','MobilePreview')][string]$Mode='Volume',
    [switch]$Sequence,
    [switch]$Optics,
    [switch]$Split,
    [switch]$Flight,
    [switch]$FlightSequence,
    [switch]$CloseUp,
    [string]$EngineRoot=$env:UE_59_ROOT
)
$ErrorActionPreference='Stop'
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$File=(Get-Item -LiteralPath "$PSScriptRoot/../CloudLab.uproject").FullName
$Project=Split-Path $File
$Run=[guid]::NewGuid().ToString('N')
$Parent=Join-Path $Project "Saved/Screenshots/CloudLab"
if ($env:OPENCLOUDS_CAPTURES) {
    if ($env:OPENCLOUDS_CAPTURES -notmatch '^[a-zA-Z]:[\\/]') { throw 'Capture path must be absolute.' }
    $Parent=$env:OPENCLOUDS_CAPTURES
}
$Folder=Join-Path $Parent $Run
New-Item -ItemType Directory -Path $Folder | Out-Null
$Render=@('-d3d12','-sm6','-rhivalidation','-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
if ($Mode -eq 'Projection') { $Render+='-CloudProjection' }
if ($Mode -eq 'MobilePreview') {
    $Render=@('-d3d11','-FeatureLevelES31','-ini:Engine:[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=0,[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0,[SystemSettings]:r.ForceDebugViewModes=2,[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
}
if ((@($Optics,$Split,$Flight,$FlightSequence,$Sequence) | Where-Object {$_}).Count -gt 1) { throw 'Choose one capture set.' }
$Checks=@()
if ($Sequence) {
    $Render+='-CloudSequence'
    $Checks+='--sequence'
}
$Validator='check_capture.py'
if ($Optics) {
    $Render+=@('-CloudRange','-ExecCmds=ShowFlag.Tonemapper 0')
    $Validator='check_optics.py'
}
if ($Split) {
    $Render+='-CloudSplit'
    $Validator='check_split.py'
}
if ($Flight -or $FlightSequence) {
    $Validator='check_flight.py'
    if ($FlightSequence) { $Render+='-CloudFlySequence'; $Checks+='--sequence' }
    else { $Render+='-CloudFlightViews' }
}
if ($CloseUp) {
    if ($Mode -ne 'Volume' -or !($Flight -or $FlightSequence)) { throw 'CloseUp requires native flight views.' }
    # Opt in only in this offscreen process. The plugin never changes global sampling.
    $Render+='-ExecCmds=r.VolumetricRenderTarget.Mode 1,r.VolumetricCloud.DistanceToSampleMaxCount 2,r.VolumetricCloud.SampleMinCount 8'
}
Write-Output "Private capture $Run"
& "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File -game -windowed -ForceRes -ResX=1920 -ResY=1080 `
    -RenderOffscreen -NoTextureStreaming -unattended -NoP4 -nosound -nosplash -NoCrashDialog -NoLiveCoding `
    -seconds=420 "-CloudCapture=$Run" "-AbsLog=$Folder/editor.log" @Render *> "$Folder/console.log"
if ($LASTEXITCODE) { throw 'CloudLab capture failed. Inspect the private logs.' }
& python "$PSScriptRoot/$Validator" $Folder $Mode @Checks
if ($LASTEXITCODE) { throw 'CloudLab visual regression.' }

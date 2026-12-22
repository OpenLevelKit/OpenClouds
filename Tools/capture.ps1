# Run after test_engine.ps1. Use a fresh capture directory each time.
[CmdletBinding()]
param(
    [ValidateSet('Volume','Projection','MobilePreview')][string]$Mode='Volume',
    [ValidateSet('Economy','Balanced','High')][string]$Quality='Balanced',
    [switch]$Sequence,
    [switch]$Optics,
    [switch]$Earth,
    [switch]$Meter,
    [switch]$LightSweep,
    [string]$Columns,
    [switch]$Holdout,
    [switch]$Split,
    [switch]$Flight,
    [switch]$FlightSequence,
    [switch]$FlightLap,
    [switch]$Grain,
    [switch]$Broken,
    [switch]$Beams,
    [switch]$Lumen,
    [switch]$Dense,
    [switch]$Near,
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
    $Render=@('-d3d11','-FeatureLevelES31','-ini:Engine:[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=0,[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0,[/Script/Engine.RendererSettings]:r.Mobile.LightFunctionAtlas=1,[SystemSettings]:r.ForceDebugViewModes=2,[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
}
if ($Holdout -and !($LightSweep -or $Grain)) { throw 'Holdout requires LightSweep or Grain.' }
if ($Columns) {
    if ($LightSweep -or $Quality -ne 'Balanced') { throw 'Use Columns alone at Balanced quality.' }
    $InputFile=Get-Item -LiteralPath $Columns
    if ($InputFile.PSIsContainer -or !$InputFile.Length -or $InputFile.Length -gt 32768) { throw 'Check column file size.' }
    Copy-Item -LiteralPath $InputFile.FullName -Destination "$Folder/columns.txt"
}
if ($LightSweep -or $Columns) { $Meter=$true }
if ((@($Optics,$Meter,$Split,$Grain,$Flight,$FlightSequence,$FlightLap,$Sequence,$Broken,$Beams) | Where-Object {$_}).Count -gt 1) { throw 'Choose one capture set.' }
if ($Quality -ne 'Balanced') { $Render+="-Cloud$Quality" }
$Checks=@()
$Commands=$null
if ($Sequence) {
    $Render+='-CloudSequence'
    $Checks+='--sequence'
}
$Validator='check_capture.py'
if ($Earth -or $Meter) {
    if ($Mode -ne 'Volume' -or $Optics -or $Split) { throw 'Use Earth lighting with a native sky or flight view.' }
    $Render+='-CloudEarth'
}
if ($Meter) {
    $Render+='-CloudMeter'
    $Validator='check_light.py'
    if ($Columns) {
        $Render+='-CloudColumns'
        $Validator='check_irradiance.py'
        $Checks+='--columns'
    }
    if ($LightSweep) {
        $Render+='-CloudSweep'
        $Validator='check_irradiance.py'
    }
}
if ($Holdout) { $Render+='-CloudHoldout'; $Checks+='--holdout' }
if ($Optics) {
    # The optical chart compares individual pixel rays to the analytic
    # profile. Keep neighbouring rays and temporal filters out of the meter.
    $Render+=@('-CloudRange','-ExecCmds=ShowFlag.Tonemapper 0,ShowFlag.AntiAliasing 0,r.ScreenPercentage 100')
    $Validator='check_optics.py'
}
if ($Split) {
    $Render+='-CloudSplit'
    $Validator='check_split.py'
}
if ($Flight -or $FlightSequence -or $FlightLap) {
    $Validator='check_flight.py'
    if ($FlightLap) { $Render+=@('-CloudFlySequence','-CloudFlyLap'); $Checks+='--lap' }
    elseif ($FlightSequence) { $Render+='-CloudFlySequence'; $Checks+='--sequence' }
    else { $Render+='-CloudFlightViews' }
}
if ($Dense) {
    if (!$Grain -or $Mode -eq 'Volume') { throw 'Dense requires Grain on a projected sky.' }
    $Render+='-CloudDense'
    $Checks+='--dense'
}
if ($Broken -or $Beams) {
    # Views of a broken deck, or its light on a plane against the forecast query.
    $Render+=if ($Beams) { '-CloudBeams' } else { '-CloudBroken' }
    $Validator='check_broken.py'
    if ($Beams) { $Checks+='--beams' }
}
if ($Grain) {
    $Render+='-CloudGrain'
    $Validator='check_grain.py'
}
if ($CloseUp -or $Near -or $Lumen) {
    $Profiles=Get-Content -LiteralPath "$PSScriptRoot/flight_profiles.json" -Raw|ConvertFrom-Json
}
if ($CloseUp -or $Near) {
    if ($CloseUp -and $Near) { throw 'Choose a single flight profile.' }
    if ($Mode -ne 'Volume' -or !($Flight -or $FlightLap -or $FlightSequence -or $Grain)) {
        throw 'Near and CloseUp require native flight views.'
    }
    # Opt in only in this offscreen process. The plugin never changes global sampling.
    $Commands=if ($CloseUp) { $Profiles.CloseUp } else { $Profiles.Near }
}
if ($Lumen) {
    if (!$Flight -or $Mode -ne 'Volume') { throw 'Use Lumen with native Flight views.' }
    $Render+='-CloudLumenCheck'
    $Render+=$Profiles.DistanceFields
    $Commands=(@($Commands,'r.ProfileGPU.ShowUI false','r.ProfileGPU.ThresholdPercent 0',
        $Profiles.Lighting.Lumen) |
        Where-Object {$_}) -join ','
    $Checks+='--lumen'
}
if ($Commands) { $Render+="-ExecCmds=$Commands" }
Write-Output "Private capture $Run"
& "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File -game -windowed -ForceRes -ResX=1920 -ResY=1080 `
    -RenderOffscreen -NoTextureStreaming -unattended -NoP4 -nosound -nosplash -NoCrashDialog -NoLiveCoding `
    -seconds=420 "-CloudCapture=$Run" "-AbsLog=$Folder/editor.log" @Render *> "$Folder/console.log"
if ($LASTEXITCODE) { throw 'CloudLab capture failed. Inspect the private logs.' }
$Light=if ($Earth -or $Meter) { 'earth' } else { 'default' }
$Tier=@{Economy=0; Balanced=1; High=2}[$Quality]
if (!(Select-String -LiteralPath "$Folder/editor.log" -Quiet -SimpleMatch "CloudLab lighting $Light quality $Tier")) {
    throw 'Unexpected light mode or quality.'
}
if ($Commands) {
    foreach ($Setting in $Commands.Split(',')) {
        $Key,$Value=$Setting.Split(' ')
        if (!(Select-String -LiteralPath "$Folder/editor.log" -Quiet -SimpleMatch "$Key = `"$Value`"")) {
            throw 'Flight rendering settings did not apply.'
        }
    }
}
& python "$PSScriptRoot/$Validator" $Folder $Mode @Checks
if ($LASTEXITCODE) { throw 'CloudLab visual regression.' }

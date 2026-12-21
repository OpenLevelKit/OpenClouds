# Run after test_engine.ps1. Use a fresh capture directory each time.
[CmdletBinding()]
param(
    [ValidateSet('Volume','Projection','MobilePreview')][string]$Mode='Volume',
    [switch]$Sequence,
    [string]$EngineRoot=$env:UE_59_ROOT
)
$ErrorActionPreference='Stop'
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$File=(Get-Item -LiteralPath "$PSScriptRoot/../CloudLab.uproject").FullName
$Project=Split-Path $File
$Run=[guid]::NewGuid().ToString('N')
$Folder=Join-Path $Project "Saved/Screenshots/CloudLab/$Run"
New-Item -ItemType Directory -Path $Folder | Out-Null
$Render=@('-d3d12','-sm6','-rhivalidation','-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
if ($Mode -eq 'Projection') { $Render+='-CloudProjection' }
if ($Mode -eq 'MobilePreview') {
    $Render=@('-d3d11','-FeatureLevelES31','-ini:Engine:[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=0,[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0,[SystemSettings]:r.ForceDebugViewModes=2,[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
}
$Checks=@()
if ($Sequence) {
    $Render+='-CloudSequence'
    $Checks+='--sequence'
}
Write-Output "Private capture in Saved/Screenshots/CloudLab/$Run"
& "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File -game -windowed -ForceRes -ResX=1920 -ResY=1080 `
    -RenderOffscreen -NoTextureStreaming -unattended -NoP4 -nosound -nosplash -NoCrashDialog -NoLiveCoding `
    -seconds=420 "-CloudCapture=$Run" "-AbsLog=$Folder/editor.log" @Render *> "$Folder/console.log"
if ($LASTEXITCODE) { throw 'CloudLab capture failed. Inspect the private logs.' }
& python "$PSScriptRoot/check_capture.py" $Folder $Mode @Checks
if ($LASTEXITCODE) { throw 'CloudLab visual regression.' }

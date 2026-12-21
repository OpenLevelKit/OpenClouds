# Warm the editor build and validate its materials with capture.ps1 first.
[CmdletBinding()]
param(
    [ValidateRange(1,12)][int]$Pairs=3,
    [ValidateSet('Projection','Economy','Balanced','High','Compare')][string]$Mode='Balanced',
    [switch]$Liquid,
    [string]$EngineRoot=$env:UE_59_ROOT
)
$ErrorActionPreference='Stop'
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$File=(Get-Item -LiteralPath "$PSScriptRoot/../CloudLab.uproject").FullName
$Suite=if ($Liquid) { 'liquid' } else { 'weather' }
& python "$PSScriptRoot/benchmark_clouds.py" "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File $Mode $Pairs $Suite
if ($LASTEXITCODE) { throw 'Profile failed. Inspect the local Saved/Profiling folder.' }

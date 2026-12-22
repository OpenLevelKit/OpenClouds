# Warm the editor build and validate its materials with capture.ps1 first.
[CmdletBinding()]
param(
    [ValidateRange(1,12)][int]$Pairs=3,
    [ValidateSet('Projection','Economy','Balanced','High','Compare')][string]$Mode='Balanced',
    [switch]$Liquid,
    [switch]$Flight,
    [switch]$Lighting,
    [switch]$Broken,
    [string]$EngineRoot=$env:UE_59_ROOT
)
$ErrorActionPreference='Stop'
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$File=(Get-Item -LiteralPath "$PSScriptRoot/../CloudLab.uproject").FullName
if ((@($Flight,$Liquid,$Lighting,$Broken) | Where-Object {$_}).Count -gt 1) { throw 'Choose one benchmark suite.' }
if ($Flight -and $Mode -eq 'Compare') { throw 'Use Flight with one quality tier or Projection.' }
if ($Lighting -and $Mode -in 'Compare','Projection') { throw 'Use Lighting with one native quality tier.' }
$Suite=if ($Flight) { 'flight' } elseif ($Liquid) { 'liquid' } elseif ($Lighting) { 'lighting' } elseif ($Broken) { 'broken' } else { 'weather' }
& python "$PSScriptRoot/benchmark_clouds.py" "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File $Mode $Pairs $Suite
if ($LASTEXITCODE) { throw 'Profile failed. Inspect the local Saved/Profiling folder.' }

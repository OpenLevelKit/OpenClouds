# Builds a private editor host and checks a new report on every run.
[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$PathBenchmark)
$ErrorActionPreference='Stop'
$Root=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Project=(Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$File=Join-Path $Project 'CloudLab.uproject'
$Folder=Join-Path "$Project/Saved/Automation" ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Folder | Out-Null
& "$Root/Engine/Build/BatchFiles/Build.bat" CloudLabEditor Win64 Development "-Project=$File" -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Folder/build.log"
if ($LASTEXITCODE) { throw 'Failed to build CloudLabEditor. Inspect the private build log in Saved/Automation.' }
$Additional=@()
if ($PathBenchmark) { $Additional+='-CloudPathBenchmark' }
& "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File @Additional -RenderOffscreen -unattended -NoP4 -nosound `
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' `
    -nosplash -NoCrashDialog -NoLiveCoding -d3d12 -sm6 -rhivalidation '-ExecCmds=Automation RunTests OpenClouds.' `
    '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$Folder/report" "-AbsLog=$Folder/editor.log" *> "$Folder/console.log"
if ($LASTEXITCODE -or !(Test-Path -LiteralPath "$Folder/report/index.json")) { throw 'No successful automation report.' }
$Report=Get-Content -LiteralPath "$Folder/report/index.json" -Raw | ConvertFrom-Json
$Passed=@($Report.tests | Where-Object state -eq 'Success' | ForEach-Object fullTestPath)
$Required='OpenClouds.Runtime.Optics','OpenClouds.Runtime.Weather','OpenClouds.Runtime.Renderers','OpenClouds.Runtime.EarthLight','OpenClouds.Runtime.Broken'
$Missing=@($Required | Where-Object { $_ -notin $Passed })
if ($Report.failed -or $Report.notRun -or $Missing.Count -or
    !(Select-String -LiteralPath "$Folder/editor.log" -Quiet -SimpleMatch 'RHI D3D12 with Feature Level SM6 is supported') -or
    (Select-String -LiteralPath "$Folder/editor.log" -Quiet -Pattern 'Log(?:D3D12)?RHI: (?:Error|Fatal):|Failed to compile Material|Using a stub .* shader')) {
    throw 'Missing or failed test or RHI validation. Inspect the private report in Saved/Automation.'
}
"Passed $($Passed.Count) Unreal automation tests under D3D12 with validation."
if ($PathBenchmark) {
    $Timings=@(Select-String -LiteralPath "$Folder/editor.log" -Pattern 'CloudPathTiming rays=40 readings=(?:2|256) scalar_us=[0-9.]+ batch_us=[0-9.]+ check=[0-9.]+' |
        ForEach-Object { $_.Matches[0].Value })
    if ($Timings.Count -ne 2) { throw 'Expected two path timings.' }
    $Timings
}

# Build a portable utility in an isolated MSVC command environment.
function Build-CloudsUtility([string]$Source, [string]$Name) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $installation=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$installation) {throw 'Install MSVC with the x64 build tools.'}
    $tools=Join-Path $installation 'Common7/Tools/VsDevCmd.bat'
    $dir='Plugins/OpenClouds/Source'
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $argsList=@("/I$dir/OpenClouds/Public", "/I$dir/OpenCloudsEditor/Public")
    & cmd.exe /d /c "call `"$tools`" -no_logo -arch=x64 && cl /nologo /std:c++20 /EHsc /W4 /WX /O2 $argsList $Source /Fo:build/ /Fe:build/$Name.exe"
    if ($LASTEXITCODE) {throw 'Portable utility compilation failed.'}
}

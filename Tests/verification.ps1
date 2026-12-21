# Smoke-test cleanup without a compiler, SDK or real release folder.
$ErrorActionPreference='Stop'
. "$PSScriptRoot/../Tools/verification.ps1"
$LocationRecord=@{}
foreach ($Case in 'success','failed','protected') {
    try {
        Invoke-CloudLabVerification -Command {
            param($Work)
            $LocationRecord[$Case]=$Work
            [IO.Directory]::CreateDirectory("$Work/Shipping") | Out-Null
            [IO.File]::WriteAllText("$Work/Shipping/sample.tmp",'temporary')
            if ($Case -eq 'failed') { throw 'Expected test failure' }
            if ($Case -eq 'protected') {
                [IO.File]::WriteAllText("$Work/Shipping/sample.zip",'simulated release')
            }
        }
        if ($Case -ne 'success') { throw "Expected an exception for $Case" }
    } catch {
        if ($Case -eq 'failed' -and $_.Exception.Message -ceq 'Expected test failure') {
            # The original build failure must reach the caller.
        } elseif ($Case -eq 'protected' -and $_.Exception.Message -like 'Unexpected verification content.*') {
            # The guard must leave the entire workspace intact.
        } else { throw }
    }
    $Path=$LocationRecord[$Case]
    if (!$Path) { throw 'Missing test directory' }
    $Run=Split-Path -Parent $Path
    if ($Case -eq 'protected') {
        $Id=[IO.File]::ReadAllText("$Path/.owner")
        $Base=Join-Path ([IO.Path]::GetTempPath()) 'CloudLabBuilds'
        if ($Id -cnotmatch '^[a-f0-9]{32}$' -or $Path -cne [IO.Path]::Combine($Base,"verify-$Id",'work') -or
            [IO.File]::ReadAllText("$Path/Shipping/sample.tmp") -cne 'temporary' -or
            [IO.File]::ReadAllText("$Path/Shipping/sample.zip") -cne 'simulated release') {
            throw 'Unexpected test fixture contents'
        }
        # Remove only the three known test files and empty directories.
        foreach ($Leaf in 'Shipping/sample.tmp','Shipping/sample.zip','.owner') {
            [IO.File]::Delete((Join-Path $Path $Leaf))
        }
        [IO.Directory]::Delete("$Path/Shipping",$false)
        [IO.Directory]::Delete($Path,$false)
        [IO.Directory]::Delete($Run,$false)
    }
    if (Test-Path -LiteralPath $Run) { throw "Leftover test directory for $Case" }
    Write-Output "Verification workspace check passed ($Case)"
}

# Simulate a late Windows log writer. The test owns both the process-local
# stream and the test folder. No launcher, child process or user log is used.
if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) {
    $Timer=[Threading.CancellationTokenSource]::new()
    $State=@{}
    try {
        Invoke-CloudLabVerification -Command {
            param($Work)
            $State.Path=$Work
            [IO.Directory]::CreateDirectory("$Work/Cache") | Out-Null
            $State.Handle=[IO.File]::Open("$Work/Cache/test.log",'CreateNew','Write','Read')
            # Use a .NET timer so the release never waits on runspace startup.
            $Close=[Delegate]::CreateDelegate([Action],$State.Handle,'Dispose')
            $State.Registration=$Timer.Token.Register($Close)
            $Timer.CancelAfter(250)
        }
        if ($State.Handle.CanWrite -or (Test-Path -LiteralPath (Split-Path -Parent $State.Path))) {
            throw 'Transient log lock left a verification workspace.'
        }
    } finally {
        if ($null -ne $State.Registration) { $State.Registration.Dispose() }
        $Timer.Dispose()
        if ($State.Handle) { $State.Handle.Dispose() }
    }
    Write-Output 'Verification workspace check passed (transient log lock)'
}

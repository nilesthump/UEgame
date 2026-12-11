#Requires -Version 7.2
[CmdletBinding()]
param([string] $Child, [string] $Message)
$ErrorActionPreference = 'Stop'
if ($Child -eq 'Echo') { [Console]::Write($Message); [Console]::Error.Write('diagnostic'); exit 13 }
if ($Child -eq 'Sleep') { Start-Sleep -Seconds 60; exit 0 }
if ($Child -eq 'LeaveChild') {
    $info = [Diagnostics.ProcessStartInfo]::new((Get-Process -Id $PID).Path)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($value in '-NoProfile','-File',$PSCommandPath,'-Child','Sleep') { $info.ArgumentList.Add($value) }
    $worker = [Diagnostics.Process]::Start($info)
    [IO.File]::WriteAllText($Message, [string]$worker.Id)
    $worker.Dispose()
    exit 0
}
Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1') -Force
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$out = Join-Path $repo ('.build/validation/process-' + [guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($out)
$shared = @{
    Program = (Get-Process -Id $PID).Path
    WorkingDirectory = $repo
    OutputDirectory = $out
}
$literal = 'A  B "test" & 123'
$params = @('-NoProfile','-File',$PSCommandPath,'-Child','Echo','-Message',$literal)
$echo = Wait-ValidationProcess (Start-ValidationProcess @shared -ArgumentList $params -TimeoutSeconds 20)
if (!$echo.Exited -or !$echo.Clean -or $echo.ExitCode -ne 13 -or
    [IO.File]::ReadAllText($echo.StdOut) -cne $literal -or [IO.File]::ReadAllText($echo.StdErr) -cne 'diagnostic') {
    throw "Process result or literal arguments changed: $($echo | ConvertTo-Json -Compress)"
}
$sleepParams = @('-NoProfile','-File',$PSCommandPath,'-Child','Sleep')
$other = Start-ValidationProcess @shared -ArgumentList $sleepParams -TimeoutSeconds 30
try {
    $timeout = Wait-ValidationProcess (Start-ValidationProcess @shared -ArgumentList $sleepParams -TimeoutSeconds 1)
    if (!$timeout.TimedOut -or !$timeout.Exited -or !$timeout.Clean -or $timeout.Cancelled) {
        throw 'Timeout was not recorded and isolated.'
    }
} finally {
    Stop-OwnedProcess $other
    $cancel = Wait-ValidationProcess $other
}
if (!$cancel.Cancelled -or !$cancel.Exited -or !$cancel.Clean -or $cancel.TimedOut) { throw 'Cancellation failed.' }
$childFile = Join-Path $out 'descendant.pid'
$leave = @('-NoProfile','-File',$PSCommandPath,'-Child','LeaveChild','-Message',$childFile)
$tree = Wait-ValidationProcess (Start-ValidationProcess @shared -ArgumentList $leave -TimeoutSeconds 4)
$childId = [int][IO.File]::ReadAllText($childFile)
if (!$tree.TimedOut -or !$tree.Clean -or $tree.ExitCode -ne 0 -or
    (Get-Process -Id $childId -ErrorAction SilentlyContinue)) { throw 'Surviving descendant was missed.' }
$shared.Program = Join-Path $out 'missing-program'
$missing = Wait-ValidationProcess (Start-ValidationProcess @shared -TimeoutSeconds 1)
if (!$missing.Error -or $null -ne $missing.ExitCode -or $null -ne $missing.ProcessId) { throw 'Invalid startup receipt.' }
@($echo,$timeout,$cancel,$missing,$tree) | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $out 'receipts.json')
Write-Output "ProcessCases=5; Evidence=$out"

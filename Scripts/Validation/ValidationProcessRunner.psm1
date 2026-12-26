#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (!$IsWindows) { throw 'The local validation process host requires Windows.' }
if (!('UEgame.Validation.ProcessGroup' -as [type])) {
    Add-Type -Path (Join-Path $PSScriptRoot 'ValidationProcessGroup.cs')
}
$owned = @{}

function Start-ValidationProcess {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [string] $Program,
        [string[]] $ArgumentList = @(),
        [Parameter(Mandatory)] [string] $WorkingDirectory,
        [Parameter(Mandatory)] [string] $OutputDirectory,
        [Parameter(Mandatory)] [ValidateRange(1, 86400)] [int] $TimeoutSeconds
    )
    $attemptId = [guid]::NewGuid().ToString('N')
    $root = (Get-Item -LiteralPath $OutputDirectory).FullName
    $receipt = [ordered]@{
        AttemptId = $attemptId
        Program = [IO.Path]::GetFullPath($Program)
        Arguments = $ArgumentList
        WorkingDirectory = (Get-Item -LiteralPath $WorkingDirectory).FullName
        StartedUtc = [datetime]::UtcNow.ToString('o')
        ProcessId = $null
        ProcessStartUtc = $null
        CompletedUtc = $null
        ExitCode = $null
        Exited = $false
        TimedOut = $false
        Cancelled = $false
        Clean = $false
        Error = $null
        StdOut = Join-Path $root "$attemptId.stdout.log"
        StdErr = Join-Path $root "$attemptId.stderr.log"
    }
    $attempt = @{
        Group = $null
        Receipt = $receipt
        Clock = [Diagnostics.Stopwatch]::StartNew()
        TimeoutMs = $TimeoutSeconds * 1000
    }
    $owned[$attemptId] = $attempt
    try {
        $attempt.Group = [UEgame.Validation.ProcessGroup]::Start(
            $receipt.Program, $ArgumentList, $receipt.WorkingDirectory, $receipt.StdOut, $receipt.StdErr)
        $receipt.ProcessId = $attempt.Group.Id
        $receipt.ProcessStartUtc = $attempt.Group.StartedUtc.ToString('o')
    } catch {
        $receipt.Error = $_.Exception.Message
    }
    $attemptId
}

function Stop-OwnedProcess {
    [CmdletBinding()]
    param([Parameter(Mandatory)] [string] $AttemptId)
    if (!$owned.ContainsKey($AttemptId)) { throw "Unknown process attempt '$AttemptId'." }
    $attempt = $owned[$AttemptId]
    $receipt = $attempt.Receipt
    $receipt.Cancelled = !$receipt.TimedOut
    if ($null -eq $attempt.Group) { return }
    try {
        $attempt.Group.Terminate()
        $receipt.Clean = $attempt.Group.WaitUntilEmpty(5000)
        $receipt.Exited = $attempt.Group.Exited
    } catch {
        $receipt.Error = $_.Exception.Message
    }
}

function Wait-ValidationProcess {
    [CmdletBinding()]
    param([Parameter(Mandatory)] [string] $AttemptId)
    if (!$owned.ContainsKey($AttemptId)) { throw "Unknown process attempt '$AttemptId'." }
    $attempt = $owned[$AttemptId]
    $receipt = $attempt.Receipt
    try {
        if ($null -ne $attempt.Group -and !$receipt.Cancelled) {
            $remainingMs = [int][Math]::Max(0, $attempt.TimeoutMs - $attempt.Clock.ElapsedMilliseconds)
            if ($attempt.Group.WaitUntilEmpty($remainingMs)) {
                $receipt.Exited = $attempt.Group.Exited
                $receipt.Clean = $receipt.Exited
            } else {
                $receipt.TimedOut = $true
                Stop-OwnedProcess $AttemptId
            }
        }
        if ($receipt.Exited) { $receipt.ExitCode = $attempt.Group.ExitCode }
    } catch {
        $receipt.Error = $_.Exception.Message
    } finally {
        if ($null -ne $attempt.Group) {
            if (!$receipt.Clean) { Stop-OwnedProcess $AttemptId }
            $attempt.Group.Dispose()
        }
        $receipt.CompletedUtc = [datetime]::UtcNow.ToString('o')
        $owned.Remove($AttemptId)
    }
    [pscustomobject]$receipt
}

# Only live attempts created by this runner have an observable worker.
function Get-ValidationProcessId([string]$AttemptId) {
    if (!$owned.ContainsKey($AttemptId)) { throw "Unknown process attempt '$AttemptId'." }
    $attempt=$owned[$AttemptId]
    if (!$attempt.Group -or $attempt.Group.Exited -or $attempt.Receipt.Cancelled -or !$attempt.Receipt.ProcessId) {
        throw 'Validation process was not started.'
    }
    $attempt.Receipt.ProcessId
}

Export-ModuleMember -Function Get-ValidationProcessId, Start-ValidationProcess, Wait-ValidationProcess, Stop-OwnedProcess

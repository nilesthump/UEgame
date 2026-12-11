#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')

function New-ValidationPlan {
    param([Parameter(Mandatory)] [string] $Root, [Parameter(Mandatory)] [string[]] $ExpectedCaseId)
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($id in $ExpectedCaseId) {
        if ($id -cnotmatch '^[a-zA-Z0-9_.-]+$' -or !$seen.Add($id)) { throw "Invalid planned case '$id'." }
    }
    $runId = [guid]::NewGuid().ToString('N')
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$runId")
    [void](New-Item -Path $dir -ItemType Directory -ErrorAction Stop)
    $request = [ordered]@{
        SchemaVersion=1; RunId=$runId; Target='LinuxCore'; ExpectedCaseId=$ExpectedCaseId
        Inputs=Get-LinuxCoreInputs $Root; TimeoutSeconds=1800; PerStepTimeoutSeconds=240
    }
    $request | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $dir 'request.json') -Encoding utf8NoBOM
    $runId
}

function Complete-Validation {
    param([Parameter(Mandatory)] [string] $Directory, [Parameter(Mandatory)] $LinuxStage)
    $summaryId = [guid]::NewGuid().ToString('N')
    $summary = [ordered]@{
        SchemaVersion=1; SummaryId=$summaryId; ValidationRunId=(Split-Path -Leaf $Directory)
        LinuxCore=$LinuxStage; UEWorld='NotRun'; PackageObservation='NotRun'; PlayerExperience='NotRun'
        DeliveryReadiness='NotEvaluated'
    }
    $json = Join-Path $Directory "summary-$summaryId.json"
    $summary | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $json -Encoding utf8NoBOM
    $record = Get-Content -LiteralPath $json -Raw | ConvertFrom-Json
    $markdown = @(
        "# Validation $($record.ValidationRunId)", '',
        "Linux core — $($record.LinuxCore.Status)", $record.LinuxCore.Reason, '',
        "UE world — $($record.UEWorld)", "Package observations — $($record.PackageObservation)",
        "Player experience — $($record.PlayerExperience)", "Delivery readiness — $($record.DeliveryReadiness)"
    )
    $markdown | Set-Content -LiteralPath (Join-Path $Directory "summary-$summaryId.md") -Encoding utf8NoBOM
    $record
}

function Invoke-ValidationStage {
    param(
        [Parameter(Mandatory)] [string] $Root,
        [Parameter(Mandatory)] [ValidatePattern('^[a-f0-9]{32}$')] [string] $RunId,
        [ValidateSet('RequestLinux','RunLinux','ImportLinux')] [string] $Mode,
        [string] $Bundle
    )
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$RunId")
    $requestPath = Get-ValidationPath (Join-Path $dir 'request.json')
    $request = Get-Content -LiteralPath $requestPath -Raw | ConvertFrom-Json -AsHashtable
    if ($request.RunId -cne $RunId -or $request.Target -cne 'LinuxCore' -or $request.SchemaVersion -ne 1) {
        throw 'Invalid Linux validation request.'
    }
    $stage = [ordered]@{ Status='NotRun'; Reason='Awaiting Linux execution and evidence.'; Receipt=$null; Result=$null }
    if ($Mode -eq 'RequestLinux') { return Complete-Validation $dir $stage }

    if ($Mode -eq 'RunLinux') {
        $wsl = Get-Command wsl.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if (!$wsl) {
            $stage.Status = 'Blocked'
            $stage.Reason = 'No local WSL host. Execute the request on Linux and import its bundle.'
            return Complete-Validation $dir $stage
        }
    }
    $claim = Get-ValidationPath (Join-Path $dir 'linux-stage.claim')
    [IO.File]::Open($claim, 'CreateNew', 'Write', 'None').Dispose()
    try {
        if ($Mode -eq 'RunLinux') {
            Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1')
            $argsList = @('--cd',$Root,'--exec','/usr/bin/timeout','--kill-after=5','1700',
                '/usr/bin/cmake',"-DREQUEST=.build/validation/$RunId/request.json",'-P','Scripts/Validation/Run-LinuxCore.cmake')
            $attempt = Start-ValidationProcess -Program $wsl.Source -ArgumentList $argsList -WorkingDirectory $Root `
                -OutputDirectory $dir -TimeoutSeconds $request.TimeoutSeconds
            $receipt = Wait-ValidationProcess $attempt
            $stage.Receipt = $receipt
            if ($receipt.Error -or $receipt.Cancelled -or $receipt.TimedOut -or !$receipt.Exited -or
                !$receipt.Clean -or $receipt.ExitCode -ne 0) { throw 'Local Linux stage failed. Inspect process receipt and logs.' }
            $Bundle = Join-Path $Root ".build/validation-linux/$RunId"
        }
        if ([string]::IsNullOrWhiteSpace($Bundle)) { throw 'Specify the returned Linux evidence bundle.' }
        $current = Get-LinuxCoreInputs $Root
        if ($current.Count -ne $request.Inputs.Count) { throw 'Local source inventory changed after planning.' }
        foreach ($name in $current.Keys) {
            if ($current[$name] -cne $request.Inputs[$name]) { throw "Local source changed: $name" }
        }
        $stage.Result = Read-LinuxCoreEvidence $requestPath $Bundle (Join-Path $dir 'linux-import')
        $stage.Status = 'Passed'
        $stage.Reason = "Verified Linux build, discovery and $($stage.Result.Cases.Count) executed core cases."
    } catch {
        $stage.Status = 'Failed'
        $stage.Reason = $_.Exception.Message
    }
    Complete-Validation $dir $stage
}

Export-ModuleMember -Function New-ValidationPlan, Invoke-ValidationStage, Complete-Validation

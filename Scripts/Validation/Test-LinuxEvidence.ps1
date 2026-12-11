#Requires -Version 7.2
<#
.SYNOPSIS
Check a completed Linux request and its returned bundle, preserving original evidence.
#>
[CmdletBinding()]
param([Parameter(Mandatory)] [string] $RequestPath, [Parameter(Mandatory)] [string] $Bundle)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')
Import-Module (Join-Path $PSScriptRoot 'ValidationOrchestrator.psm1')
$repo=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$fixture=Get-ValidationPath (Join-Path $repo ('.build/validation/import-check-' + [guid]::NewGuid().ToString('N')))
[void](New-Item -Path $fixture -ItemType Directory)
$request=Get-Content -LiteralPath $RequestPath -Raw | ConvertFrom-Json -AsHashtable
$result=Read-LinuxCoreEvidence $RequestPath $Bundle (Join-Path $fixture 'valid-import')
if ($result.Cases.Count -ne $request.ExpectedCaseId.Count) { throw 'Incomplete valid import.' }

function Assert-ImportRejected {
    param([string] $Name, [string] $RequestFile, [string] $ResponseDirectory, [string] $Reason)
    try { Read-LinuxCoreEvidence $RequestFile $ResponseDirectory (Join-Path $fixture "$Name-import") | Out-Null }
    catch {
        if (!$_.Exception.Message.Contains($Reason)) { throw }
        Write-Output "Rejected: $Name"
        return
    }
    throw "Accepted $Name evidence."
}
$wrongRequest=Join-Path $fixture 'wrong-request.json'
$request.RunId=[guid]::NewGuid().ToString('N')
$request | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $wrongRequest
Assert-ImportRejected 'wrong-request' $wrongRequest $Bundle 'different request'
$altered=Join-Path $fixture 'altered'
[void](New-Item -Path $altered -ItemType Directory)
Get-ChildItem -LiteralPath $Bundle -File | Copy-Item -Destination $altered
Add-Content -LiteralPath (Join-Path $altered 'execution.xml') -Value 'different bytes'
Assert-ImportRejected 'damaged-report' $RequestPath $altered 'bytes differ'

# Change a contract in a private checkout fixture. Production files remain read-only.
$source=Join-Path $fixture 'checkout'
foreach ($dir in 'Tests/ExperimentCore','Tests/Shared','Source/UEgame/Private/ExperimentCore',
    'Source/UEgame/Private/Contracts','Scripts/Validation') {
    [void][IO.Directory]::CreateDirectory((Join-Path $source $dir))
}
[IO.File]::WriteAllText((Join-Path $source 'CMakeLists.txt'),'fixture')
[IO.File]::WriteAllText((Join-Path $source 'Scripts/Validation/Run-LinuxCore.cmake'),'fixture')
$contract=Join-Path $source 'Source/UEgame/Private/Contracts/VoiceNotice.h'
[IO.File]::WriteAllText($contract,'original')
$run=New-ValidationPlan $source @('Fixture.Case')
$pending=Invoke-ValidationStage $source $run RequestLinux
if ($pending.LinuxCore.Status -cne 'NotRun') { throw 'Pending request counted as executed.' }
[IO.File]::AppendAllText($contract,'changed')
$stale=Invoke-ValidationStage $source $run ImportLinux $Bundle
if ($stale.LinuxCore.Status -cne 'Failed' -or $stale.LinuxCore.Reason -cnotlike '*Local source changed*VoiceNotice.h') {
    throw 'Contract input change was not detected before import.'
}
Write-Output "LinuxEvidenceCases=5; Evidence=$fixture"

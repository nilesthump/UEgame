#Requires -Version 7.2
<#
.SYNOPSIS
Run a Linux request, build and verify a Win64 candidate, or import user-authored observations.
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode UnrealSuite -EngineRoot '<UE root>' -Suite ColdStart,EraRecovery,late,witness,endsword,endmagic,endmixed
Select names from Validation/Cases/UnrealSuites.json or use All. Each restart pair shares
only its own execution data. Viewport suites need the local window to remain available.
This is a UE-only check. It does not record a packaged build, hardware input or listening.
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode RunFull -EngineRoot 'G:/Epic Games/UE_5.6'
This runs the selected Linux checks, the same UE core cases, real world scenarios and UAT.
Supply the resulting PackageBuild.Manifest BuildId and PackageDigest to the manual template.
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode PlayCandidate -RunId <run>
Opens the validated game for the player. Exit the game normally to save the process and export inventory.
Copy each relevant Results/<RunId>.jsonl next to your manual records. Use the returned PlaySessionId
and SHA256 for each reference. The game export includes RunId, CommitId, ResultId, Outcome and Ending.
For each rescued outcome report the delivered crowd and teacher SegmentIds. Record whether the child death was seen.
For measured input-to-present traces add { Path, Sha256 } references to PerformanceReports in the manual records.
Validation/Templates/InputToPresent.json describes the capture format. An empty list leaves latency unmeasured.
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode ImportManual -RunId <run> -RecordsPath ./records.json
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode RequestLinux
On the Linux checkout run cmake -DREQUEST=/path/to/request.json -P Scripts/Validation/Run-LinuxCore.cmake.
Transfer .build/validation-linux/<run> and use -Mode ImportLinux -RunId <run> -Bundle <directory>.
For a full plan with external Linux, start with -Mode RequestFull -EngineRoot <UE directory>.
After executing the same request on Linux, use -Mode ResumeFull -RunId <run> -Bundle <directory>.
#>
[CmdletBinding()]
param(
    [ValidateSet('RunLinux','RequestLinux','ImportLinux','RunFull','ImportManual','PlayCandidate','RequestFull','ResumeFull','CheckpointRestart','UnrealSuite')] [string] $Mode='RunLinux',
    [string] $CasePlan=(Join-Path $PSScriptRoot '../../Validation/Cases/Core.json'),
    [string] $EngineRoot,
    [string] $GameMap='/Game/UEgame/Maps/B01Bootstrap',
    [string[]] $WorldCases=@('B14.IsolatedFileFailure','B14.BootstrapViewportInput','B12.Checkpoint.ProcessRestart'),
    [string] $RecordsPath,
    [string] $RunId,
    [string] $Bundle,
    [string[]] $Suite
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationOrchestrator.psm1')
$repo=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
if ($Mode -eq 'UnrealSuite') {
    if (!$EngineRoot -or !$Suite -or $RunId -or $RecordsPath -or $Bundle -or $PSBoundParameters.ContainsKey('CasePlan') -or
        $PSBoundParameters.ContainsKey('WorldCases') -or $PSBoundParameters.ContainsKey('GameMap')) {
        throw 'UnrealSuite requires just an engine root and suite selection.'
    }
    Import-Module (Join-Path $PSScriptRoot 'ValidationUnrealEvidence.psm1')
    $result = Invoke-UnrealSuite -Root $repo -EngineRoot $EngineRoot -Suite ($Suite -split ',')
    $result | ConvertTo-Json -Depth 12
    if ($result.Status -cne 'Passed') { exit 1 }
    return
}
if ($Suite) { throw 'Use -Mode UnrealSuite to select UE suites.' }
if ($Mode -eq 'CheckpointRestart') {
    if (!$EngineRoot -or $RunId -or $RecordsPath -or $Bundle) { throw 'CheckpointRestart needs an engine root and a fresh validation directory.' }
    Import-Module (Join-Path $PSScriptRoot 'ValidationUnrealEvidence.psm1')
    $result=Invoke-CheckpointRestartStage $repo ([guid]::NewGuid().ToString('N')) $EngineRoot
    $result | ConvertTo-Json -Depth 14
    if ($result.Status -cne 'Passed') { exit 1 }
    return
}
if ($Mode -in 'RunFull','ImportManual','PlayCandidate','RequestFull','ResumeFull') {
    Import-Module (Join-Path $PSScriptRoot 'ValidationDelivery.psm1')
    if ($Mode -eq 'PlayCandidate') {
        if (!$RunId) { throw 'PlayCandidate requires RunId.' }
        $result=Invoke-CandidatePlay $repo $RunId
        $result | ConvertTo-Json -Depth 10
        if ($result.Status -ne 'Completed') { exit 1 }
        return
    }
    if ($Mode -eq 'ResumeFull') {
        if (!$RunId -or !$Bundle -or $RecordsPath) { throw 'ResumeFull requires the original RunId and returned Linux bundle.' }
        $result=Resume-DeliveryWithLinux $repo $RunId $Bundle
    } elseif ($Mode -in 'RunFull','RequestFull') {
        if (!$EngineRoot -or $RunId -or $RecordsPath -or $Bundle) { throw 'RunFull requires an engine root and a new validation run.' }
        $result=Invoke-FullValidation $repo $CasePlan $WorldCases $EngineRoot $GameMap -RequestOnly:($Mode -eq 'RequestFull')
    } else {
        if (!$RunId -or !$RecordsPath) { throw 'ImportManual requires RunId and RecordsPath.' }
        $result=Import-FullManualStage $repo $RunId $RecordsPath
    }
    $result | ConvertTo-Json -Depth 20
    if ($result.TechnicalGate -in 'Failed','Blocked' -or $result.PlayerExperience -eq 'Failed' -or $result.ManualImport -eq 'Failed') { exit 1 }
    return
}
if ($Mode -eq 'ImportLinux') {
    if (!$RunId -or !$Bundle) { throw 'ImportLinux requires RunId and Bundle.' }
} else {
    if ($RunId -or $Bundle) { throw 'Use ImportLinux for an existing validation request.' }
    $cases=Get-Content -LiteralPath $CasePlan -Raw | ConvertFrom-Json
    $RunId=New-ValidationPlan $repo $cases
}
$result=Invoke-ValidationStage -Root $repo -RunId $RunId -Mode $Mode -Bundle $Bundle
$result | ConvertTo-Json -Depth 12
if ($result.LinuxCore.Status -in 'Failed','Blocked') { exit 1 }

#Requires -Version 7.2
<#
.SYNOPSIS
Run an ordinary-map camera, movement, minimap, combat or checkpoint probe with the UE 5.6 PresentMon tool.
.EXAMPLE
./Scripts/Performance/Invoke-ViewPresentation.ps1 -EngineRoot 'G:/Epic Games/UE_5.6'
.DESCRIPTION
Captures only this invocation's execution PID. Does not request elevation,
stop another trace, change display settings or judge the performance target.
Pass -ProbePixels to record two 128x128 RGB regions per input in the isolated UE user directory.
Retains raw data in .build/view-probe even if matching fails.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$EngineRoot,
    [ValidateSet('Switch','Turn','Move','Zoom','Rotate','Slash','Aim','Launch','Save','Tree','Rain')][string]$Action='Switch',
    [switch]$ProbePixels
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if (!$IsWindows) {throw 'A Windows D3D12 host is required.'}
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$validation=Join-Path $root 'Scripts/Validation'
Import-Module "$validation/ValidationProcessRunner.psm1"
Import-Module "$PSScriptRoot/ViewCapture.psm1"
$engine=(Resolve-Path -LiteralPath $EngineRoot).Path
$monitor=(Resolve-Path "$engine/Engine/Binaries/ThirdParty/PresentMon/Win64/PresentMon-1.8.0-x64.exe").Path
$editor=(Resolve-Path "$engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe").Path
$id=[guid]::NewGuid().ToString('N')
$out=Join-Path $root ".build/view-probe/$id"
[void](New-Item -ItemType Directory -Path $out)
$csv=Join-Path $out 'frames.csv'
$plan=New-ViewCapturePlan $Action -ProbePixels:$ProbePixels -InspectHost
$plan.TraceId=$id
$plan.Monitor=$monitor
$case=$plan.NativeCase
$probe=$plan.Suite
$plan | ConvertTo-Json -Depth 6 | Set-Content "$out/plan.json"
Write-Host "Probe records: $out"
# This thread runs the same B14 entry in our process. Only its editor
# child with the exact test, project and execution-report arguments qualifies.
$job=Start-ThreadJob -ArgumentList $root,$validation,$engine,$probe,([bool]$ProbePixels) -ScriptBlock {
    param($root,$validation,$engine,$probe,$wantPixels)
    $ErrorActionPreference='Stop'
    Import-Module "$validation/ValidationUnrealEvidence.psm1"
    Invoke-UnrealSuite -Root $root -EngineRoot $engine -Suite $probe -ProbePixels:$wantPixels
}
$attempt=$null
try {
    while ($job.State -in 'NotStarted','Running') {
        Start-Sleep -Milliseconds 400
        $children=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$PID AND Name='UnrealEditor-Cmd.exe'" |
            Where-Object {
                $_.ExecutablePath -eq $editor -and $_.CommandLine.Contains("$root\UEgame.uproject") -and
                $_.CommandLine.Contains('^'+$case+'$') -and
                $_.CommandLine.Contains("-ReportExportPath=$root\.build\validation\") -and
                $_.CommandLine.Contains('\ue-Native-B14.'+$probe+'.1\report')
            })
        if (!$children.Count) {continue}
        if ($children.Count -ne 1) {throw 'Ambiguous execution process.'}
        $worker=$children[0].ProcessId
        if (($children[0].CommandLine -match '(?:^|[\s"])-ProbePixels(?:[\s"]|$)') -ne [bool]$ProbePixels) {
            throw 'Unexpected pixel probe on the running worker.'
        }
        $flags=@(Get-ViewMonitorArguments $worker $id $csv $plan.TraceSeconds)
        $attempt=Start-ValidationProcess $monitor $flags $root $out ($plan.TraceSeconds+40)
        break
    }
} finally {
    if ($attempt) {
        $receipt=Wait-ValidationProcess $attempt
        $receipt | ConvertTo-Json -Depth 6 | Set-Content "$out/monitor.json"
    }
    $suite=Receive-Job $job -Wait -AutoRemoveJob
    $suite | ConvertTo-Json -Depth 12 | Set-Content "$out/suite.json"
}
if ($suite.Status -ne 'Passed' -or $suite.Stages.Count -ne 1) {throw 'Incomplete native probe.'}
if (!$attempt) {throw 'No execution worker observed.'}
$dir=$suite.Stages[0].Result.Directory
$proc=Get-Content "$dir/processes.json" -Raw | ConvertFrom-Json
$runFolder=Join-Path $root ".build/validation/$($suite.ValidationRunId)"
$summary=Complete-ViewCapture $plan $suite.ValidationRunId $runFolder $dir $out $proc.Execution $receipt $worker
$summary.Estimates
if ($summary.Status -ne 'Matched') {throw 'Unmatched inputs remain in the summary.'}

#Requires -Version 7.2
<#
.SYNOPSIS
Run an ordinary-map view switch, turn or initial movement probe with the UE 5.6 PresentMon tool.
.EXAMPLE
./Scripts/Performance/Invoke-ViewPresentation.ps1 -EngineRoot 'G:/Epic Games/UE_5.6'
.DESCRIPTION
Captures only this invocation's execution PID. Does not request elevation,
stop another trace, change display settings or judge the performance target.
Retains raw data in .build/view-probe even if matching fails.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$EngineRoot,
    [ValidateSet('Switch','Turn','Move')][string]$Action='Switch'
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if (!$IsWindows) {throw 'A Windows D3D12 host is required.'}
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$validation=Join-Path $root 'Scripts/Validation'
Import-Module "$validation/ValidationProcessRunner.psm1"
Import-Module "$PSScriptRoot/PresentMon.psm1"
Import-Module "$PSScriptRoot/ViewTrace.psm1"
$engine=(Resolve-Path -LiteralPath $EngineRoot).Path
$monitor=(Resolve-Path "$engine/Engine/Binaries/ThirdParty/PresentMon/Win64/PresentMon-1.8.0-x64.exe").Path
$editor=(Resolve-Path "$engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe").Path
$id=[guid]::NewGuid().ToString('N')
$out=Join-Path $root ".build/view-probe/$id"
[void](New-Item -ItemType Directory -Path $out)
$csv=Join-Path $out 'frames.csv'
$kind = switch ($Action) { Switch {0} Turn {1} Move {2} }
$probe = @('viewpresent','turnpresent','movepresent')[$kind]
$case = 'UEgame.B05.World.' + @('View','Turn','Move')[$kind] + 'Presentation'
$description = @(
    'Six simulated V taps in the stationary rescue view'
    'Six first-person mouse turns, alternating +40 and -40 from rest'
    'Six first-person forward starts with W from rest'
)
$plan=[ordered]@{
    Scenario=$description[$kind]; Suite=$probe; NativeCase=$case
    DeltaUnit=@('view revision','microdegrees of yaw','micrometres forward')[$kind]
    Active='Slate application active with target top-level window at changed draw. Occlusion unknown.'
    Inputs=6; QpcFrequency=[Diagnostics.Stopwatch]::Frequency
    Host='Win64 Development D3D12 windowed 1280x720, project quality settings'
    Observer='Viewport event, accepted input, changed local camera draw, RHI brackets, PresentMon 1.8 QPC'
    Limitations='A changed camera does not establish a visible pixel change. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
    Cpu=(Get-CimInstance Win32_Processor).Name
    MemoryBytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    Gpu=@(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion,CurrentHorizontalResolution,CurrentVerticalResolution,CurrentRefreshRate)
    Os=(Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version)
    PlannedAtUtc=[datetime]::UtcNow.ToString('o')
}
$plan | ConvertTo-Json -Depth 6 | Set-Content "$out/plan.json"
Write-Host "Probe records: $out"
# This thread runs the same B14 entry in our process. Only its editor
# child with the exact test, project and execution-report arguments qualifies.
$job=Start-ThreadJob -ArgumentList $root,$validation,$engine,$probe -ScriptBlock {
    param($root,$validation,$engine,$probe)
    $ErrorActionPreference='Stop'
    Import-Module "$validation/ValidationUnrealEvidence.psm1"
    Invoke-UnrealSuite -Root $root -EngineRoot $engine -Suite $probe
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
        $flags=@('-process_id',"$worker",'-session_name',"View$id",'-output_file',$csv,
            '-qpc_time','-no_top','-terminate_on_proc_exit','-timed','100','-terminate_after_timed')
        $attempt=Start-ValidationProcess $monitor $flags $root $out 140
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
if (!$attempt -or !$receipt.Clean -or !$receipt.Exited -or $receipt.Cancelled -or $receipt.TimedOut -or
    $receipt.Error -or $receipt.ExitCode -ne 0 -or !(Test-Path -LiteralPath $csv -PathType Leaf) -or
    !(Get-Item -LiteralPath $csv).Length) {
    throw 'PresentMon capture unavailable. Check the process receipt and output.'
}
$dir=$suite.Stages[0].Result.Directory
$proc=Get-Content "$dir/processes.json" -Raw | ConvertFrom-Json
$report=Get-Content "$dir/report/index.json" -Raw | ConvertFrom-Json
if ($proc.Execution.ProcessId -ne $worker -or $report.tests.Count -ne 1 -or
    $report.tests[0].fullTestPath -cne $case) {throw 'Wrong probe worker or test.'}
$frames=@(Read-ViewInputs -Messages $report.tests[0].entries.event.message -Worker $worker -Kind $kind -Inputs $plan.Inputs)
$match=Read-PresentMonFrames -CsvPath $csv -ProcessId $worker -QpcFrequency $plan.QpcFrequency -Intervals $frames
$match | ConvertTo-Json -Depth 12 | Set-Content "$out/association.json"
if ($match.Status -eq 'Invalid') {throw 'Invalid trace format or intervals.'}
$rows=@(for ($i=0;$i -lt $frames.Count;++$i) {
    $frame=$frames[$i]
    $sample=$match.Frames[$i]
    [pscustomobject]@{Frame=$frame.Frame;Input=$frame.Input;Status=$sample.Status
        Active=$frame.Active
        Mode=if ($sample.Rows.Count -eq 1) { $sample.Rows[0].PresentMode } else { $null }
        ReceivedToDrawMs=([decimal]$frame.Drawn-$frame.Received)*1000/$plan.QpcFrequency
        DrawToPresentMs=if ($sample.Rows.Count -eq 1) {
            ([decimal]$sample.Rows[0].QPCTime-$frame.Drawn)*1000/$plan.QpcFrequency
        } else {$null}
        PresentToDisplayMs=$sample.MsUntilDisplayed
        EstimatedDisplayedMs=if ($sample.Status -ceq 'Matched') {
            ([decimal]$sample.DisplayedQpc-$frame.Received)*1000/$plan.QpcFrequency
        } else {$null}
    }
})
[ordered]@{Action=$Action; Status=$match.Status; Limitation=$plan.Limitations; ValidationRunId=$suite.ValidationRunId
    Samples=$frames; Estimates=$rows} | ConvertTo-Json -Depth 6 | Set-Content "$out/summary.json"
$rows
if ($match.Status -ne 'Matched') {throw 'Unmatched inputs remain in the summary.'}

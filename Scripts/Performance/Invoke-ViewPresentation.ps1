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
Import-Module "$PSScriptRoot/PresentMon.psm1"
Import-Module "$PSScriptRoot/ViewTrace.psm1"
if ($ProbePixels) {Import-Module "$PSScriptRoot/ViewPixels.psm1"}
$engine=(Resolve-Path -LiteralPath $EngineRoot).Path
$monitor=(Resolve-Path "$engine/Engine/Binaries/ThirdParty/PresentMon/Win64/PresentMon-1.8.0-x64.exe").Path
$editor=(Resolve-Path "$engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe").Path
$id=[guid]::NewGuid().ToString('N')
$out=Join-Path $root ".build/view-probe/$id"
[void](New-Item -ItemType Directory -Path $out)
$csv=Join-Path $out 'frames.csv'
$scenario=Get-ViewProbeScenario $Action
$kind=$scenario.Kind
$probe=$scenario.Suite
$case=$scenario.NativeCase
$plan=[ordered]@{
    Scenario=$scenario.Scenario; Suite=$probe; NativeCase=$case
    DeltaUnit=$scenario.DeltaUnit
    Active='Slate application active with target top-level window at changed draw. Occlusion unknown.'
    Inputs=$(if ($kind -eq 11) {1} elseif ($kind -eq 9) {2} else {6}); QpcFrequency=[Diagnostics.Stopwatch]::Frequency
    Host='Win64 Development D3D12 windowed 1280x720, project quality settings'
    Observer='Viewport event, accepted input, changed local camera draw, RHI brackets, PresentMon 1.8 QPC'
    Limitations='A changed camera does not establish a visible pixel change. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
    Cpu=(Get-CimInstance Win32_Processor).Name
    MemoryBytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    Gpu=@(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion,CurrentHorizontalResolution,CurrentVerticalResolution,CurrentRefreshRate)
    Os=(Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version)
    PlannedAtUtc=[datetime]::UtcNow.ToString('o')
}
$plan.TraceSeconds=100
if ($kind -eq 11) {
    # Allow real-time progression into the first rain interval plus native load.
    $plan.TraceSeconds=440
    $plan.Observer='Ignite a tree before natural rain, observe its geometry change and pending navigation, then measure one V tap and the subsequent navigation publication.'
    $plan.Limitations='Pre-input pending navigation does not imply that a Recast worker is busy at draw. Environment time and presentation QPC are separate. Uncalibrated ETW, panel timing and overhead. No pass decision.'
} elseif ($kind -eq 9) {
    $plan.Observer='Town after rescue. First horizontal swing, subsequent geometry and navigation change, then view switch while the separated trunk moves. RHI brackets and PresentMon 1.8 QPC.'
    $plan.Limitations='The first blade response precedes the cut. Pending navigation does not prove active Recast work. Dropped frames stay unmatched. Uncalibrated timing. No pass decision.'
} elseif ($kind -eq 8) {
    $plan.Observer='Checkpoint request, observed gameplay suspension, verified reopen, immediate simulated V, response draw, RHI brackets, PresentMon 1.8 QPC'
    $plan.Limitations='Observed suspension bounds include scheduling. Event latency starts with the legal post-save tap. No calibrated panel timing or overhead. Dropped frames stay unmatched. No pass decision.'
} elseif ($kind -ge 5) {
    $plan.Observer='Viewport button, accepted input, combat update, first drawn action or reticle paint, RHI brackets, PresentMon 1.8 QPC'
    $plan.Limitations='Projection alone cannot establish pixel visibility. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
} elseif ($kind -ge 3) {
    $plan.Observer='Viewport axis, map control update, scheduled minimap capture, map paint, RHI brackets, PresentMon 1.8 QPC'
    $plan.Limitations='Half-second inspection warm-up before sampling. Map updates can span frames. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
}
if ($kind -eq 7) {
    $plan.Observer+=' plus two timed encounter and projectile observations, before viewport dispatch and at response draw'
    $plan.Limitations+=' Loaded requires five living enemies, a new rock and at least one advancing prior rock. TwoPriorAdvanced requires two. No proof that each AI ticked or that prior rocks were visible.'
}
if ($ProbePixels) {
    $plan.ProbePixels=$true
    $plan.Observer+=' plus asynchronous reads of two 128x128 regions before presentation'
    $plan.Limitations+=' RGB changes can be unrelated to input. Readback may perturb timing.'
}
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
        $flags=@('-process_id',"$worker",'-session_name',"View$id",'-output_file',$csv,
            '-qpc_time','-no_top','-terminate_on_proc_exit','-timed',[string]$plan.TraceSeconds,'-terminate_after_timed')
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
$flags=@($proc.Execution.Arguments | Where-Object {$_ -eq '-ProbePixels'})
if ($flags.Count -ne [int]$ProbePixels.IsPresent) {throw 'Unexpected pixel probe execution receipt.'}
$frames=@(Read-ViewInputs -Messages $report.tests[0].entries.event.message -Worker $worker -Kind $kind -Inputs $plan.Inputs)
if ($kind -eq 7) {
    foreach ($frame in $frames) {
        $x=$frame.Load
        $x.ObservationMs=(($x.PreEnd-$x.PreBegin)+($x.DrawEnd-$x.DrawBegin))*1000.0/$plan.QpcFrequency
    }
    $frames.Load | ConvertTo-Json -Depth 4 | Set-Content "$out/load.json"
}
if ($kind -eq 8) {
    foreach ($frame in $frames) {
        $x=$frame.Save
        $x.SuspendedMinMs=($x.CommitLast-$x.Capture)*1000.0/$plan.QpcFrequency
        $x.SuspendedMaxMs=($x.Opened-$x.Request)*1000.0/$plan.QpcFrequency
        $x.ReopenedToInputMs=($frame.Received-$x.Opened)*1000.0/$plan.QpcFrequency
    }
    $frames.Save | ConvertTo-Json -Depth 4 | Set-Content "$out/checkpoints.json"
}
if ($kind -eq 9) {
    $tree=$frames[0].Tree
    $tree.FirstPressToObservedCutMs=($tree.CutAt-$frames[0].Received)*1000.0/$plan.QpcFrequency
    $tree.SplitToViewInputMs=($frames[1].Received-$tree.SplitAt)*1000.0/$plan.QpcFrequency
    $tree | ConvertTo-Json -Depth 4 | Set-Content "$out/tree.json"
}
if ($kind -eq 11) {
    $frames[0].Rain | ConvertTo-Json -Depth 4 | Set-Content "$out/rain.json"
}
$match=Read-PresentMonFrames -CsvPath $csv -ProcessId $worker -QpcFrequency $plan.QpcFrequency -Intervals $frames
$match | ConvertTo-Json -Depth 12 | Set-Content "$out/association.json"
if ($match.Status -eq 'Invalid') {throw 'Invalid trace format or intervals.'}
if ($ProbePixels) {
    $users=@($proc.Execution.Arguments | Where-Object {$_ -clike '-UserDir=*'})
    $runs=@($proc.Execution.Arguments | Where-Object {$_ -clike '-ExperimentTestRun=*'})
    if ($runs.Count -ne 1 -or $runs[0] -cnotmatch '^-ExperimentTestRun=([0-9a-f]{32})\z') {
        throw 'Missing isolated UE run identity.'
    }
    $user=Join-Path $root ".build/validation/$($suite.ValidationRunId)/data-$($Matches[1])/user"
    if ($users.Count -ne 1 -or $users[0] -ne "-UserDir=$user") {throw 'Wrong private UE user directory.'}
    $pairs=@(Read-ViewPixels -Messages $report.tests[0].entries.event.message -Samples $frames -Association $match -Saved (Join-Path $user 'Saved'))
    ConvertTo-Json -InputObject $pairs -Depth 6 | Set-Content "$out/pixels.json"
}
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
$summary=[ordered]@{Action=$Action; Status=$match.Status; Limitation=$plan.Limitations; ValidationRunId=$suite.ValidationRunId
    Samples=$frames; Estimates=$rows}
if ($ProbePixels) {$summary.ProbePixels=$true}
$summary | ConvertTo-Json -Depth 6 | Set-Content "$out/summary.json"
$rows
if ($match.Status -ne 'Matched') {throw 'Unmatched inputs remain in the summary.'}

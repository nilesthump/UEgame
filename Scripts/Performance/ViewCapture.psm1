#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Import-Module "$PSScriptRoot/PresentMon.psm1"
Import-Module "$PSScriptRoot/ViewTrace.psm1"
Import-Module "$PSScriptRoot/ViewPixels.psm1"

function New-ViewCapturePlan([string]$Action,[switch]$ProbePixels,[switch]$InspectHost) {
    $scenario=Get-ViewProbeScenario $Action
    $kind=$scenario.Kind
    $probe=$scenario.Suite
    $case=$scenario.NativeCase
    $plan=[ordered]@{
        Action=$Action; Kind=$kind; ProbePixels=[bool]$ProbePixels
        Scenario=$scenario.Scenario; Suite=$probe; NativeCase=$case
        DeltaUnit=$scenario.DeltaUnit
        Active='Slate application active with target top-level window at changed draw. Occlusion unknown.'
        Inputs=$(if ($kind -eq 11) {1} elseif ($kind -eq 9) {2} else {6}); QpcFrequency=[Diagnostics.Stopwatch]::Frequency
        Host='Win64 Development D3D12 windowed 1280x720, project quality settings'
        Observer='Viewport event, accepted input, changed local camera draw, RHI brackets, PresentMon 1.8 QPC'
        Limitations='A changed camera does not establish a visible pixel change. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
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
        $plan.Limitations='Half-second inspection warm-up before sampling. The native test requires control application and capture in the same frame. Dropped frames stay unmatched. Uncalibrated ETW, panel timing and overhead. No pass decision.'
    }
    if ($kind -eq 7) {
        $plan.Observer+=' plus two timed encounter and projectile observations, before viewport dispatch and at response draw'
        $plan.Limitations+=' Loaded requires five living enemies, a new rock and at least one advancing prior rock. TwoPriorAdvanced requires two. No proof that each AI ticked or that prior rocks were visible.'
    }
    if ($ProbePixels) {
        $plan.Observer+=' plus asynchronous reads of two 128x128 regions before presentation'
        $plan.Limitations+=' RGB changes can be unrelated to input. Readback may perturb timing.'
    }

    if ($InspectHost) {
        $hardware=[ordered]@{
            Cpu=(Get-CimInstance Win32_Processor).Name
            MemoryBytes=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
            Gpu=@(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion,CurrentHorizontalResolution,CurrentVerticalResolution,CurrentRefreshRate)
            Os=(Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version)
        }
        foreach ($name in $hardware.Keys) { $plan[$name]=$hardware[$name] }
    }
    $plan
}

# Scope the trace to the actual execution process, not discovery or the launcher.
function Get-ViewMonitorArguments([int]$Worker,[string]$Id,[string]$Csv,[int]$Seconds) {
    if ($Worker -le 0 -or $Id -cnotmatch '^[0-9a-f]{32}$' -or !$Csv -or $Seconds -le 0) {
        throw 'Missing target process or trace identity.'
    }
    '-process_id'; [string]$Worker; '-session_name'; "View$Id"; '-output_file'; $Csv
    '-qpc_time'; '-no_top'; '-terminate_on_proc_exit'; '-timed'; [string]$Seconds; '-terminate_after_timed'
}

function Complete-ViewCapture($Plan,[string]$ValidationRunId,[string]$RunFolder,
    [string]$Dir,[string]$Out,$Execution,$Receipt,[int]$Worker) {
    $case=$plan.NativeCase
    $kind=$plan.Kind
    $ProbePixels=$plan.ProbePixels
    $csv=Join-Path $Out 'frames.csv'
    if (!$Execution -or $Worker -le 0 -or !$Execution.Clean -or !$Execution.Exited -or $Execution.Cancelled -or
        $Execution.TimedOut -or $Execution.Error -or $Execution.ExitCode -ne 0 -or
        $ValidationRunId -cnotmatch '^[0-9a-f]{32}$' -or (Split-Path -Leaf $RunFolder) -cne $ValidationRunId -or
        (Split-Path -Parent $Dir) -ne $RunFolder) {throw 'Invalid capture worker or run.'}
    $expected=@(Get-ViewMonitorArguments $Worker $plan.TraceId $csv $plan.TraceSeconds)
    if (!$Receipt -or $Receipt.Program -ne $plan.Monitor -or $Receipt.Arguments.Count -ne $expected.Count) {
        throw 'Different capture command.'
    }
    for ($i=0;$i -lt $expected.Count;$i++) {
        if ($Receipt.Arguments[$i] -cne $expected[$i]) {throw 'Different capture arguments.'}
    }
    $users=@($Execution.Arguments | Where-Object {$_ -like '-UserDir=*'})
    $runs=@($Execution.Arguments | Where-Object {$_ -like '-ExperimentTestRun=*'})
    if ($runs.Count -ne 1 -or $runs[0] -cnotmatch '^-ExperimentTestRun=([0-9a-f]{32})\z') {
        throw 'Missing isolated UE run identity.'
    }
    $testId=$Matches[1]
    $user=Join-Path $RunFolder "data-$testId/user"
    if ($users.Count -ne 1 -or $users[0] -ne "-UserDir=$user") {throw 'Wrong private UE user directory.'}
    if ($plan.Contains('BuildId')) {
        $lag=@($Execution.Arguments | Where-Object {$_ -like '*r.OneFrameThreadLag*'})
        if ($lag.Count -ne [int]$plan.NoFrameLagRequested -or
            ($lag.Count -and $lag[0] -cne '-ini:Engine:[SystemSettings]:r.OneFrameThreadLag=0')) {
            throw 'Unexpected worker frame lag option.'
        }
        $sync=@($Execution.Arguments | Where-Object {$_ -in '-vsync','-novsync'})
        if ($sync.Count -ne [int]$plan.VSyncRequested -or $sync -contains '-novsync') {
            throw 'Unexpected worker synchronization option.'
        }
        if ($Execution.Program -ne $plan.Program -or $Execution.Arguments -cnotcontains "-ExperimentTestRun=$($plan.TestRunId)" -or
            $Execution.Arguments -cnotcontains "-ExecCmds=Automation RunTests ^$case$;Quit" -or
            $Execution.Arguments -cnotcontains "-ReportExportPath=$(Join-Path $Dir 'report')") {
            throw 'Unexpected packaged worker identity or test.'
        }
    }
    if (!$receipt -or !$receipt.Clean -or !$receipt.Exited -or $receipt.Cancelled -or $receipt.TimedOut -or
        $receipt.Error -or $receipt.ExitCode -ne 0 -or !(Test-Path -LiteralPath $csv -PathType Leaf) -or
        !(Get-Item -LiteralPath $csv).Length) {
        throw 'PresentMon capture unavailable. Check the process receipt and output.'
    }
    $report=Get-Content -LiteralPath (Join-Path $Dir 'report/index.json') -Raw | ConvertFrom-Json
    if ($Execution.ProcessId -ne $worker -or $report.tests.Count -ne 1 -or
        $report.tests[0].fullTestPath -cne $case) {throw 'Wrong probe worker or test.'}
    $flags=@($Execution.Arguments | Where-Object {$_ -eq '-ProbePixels'})
    if ($flags.Count -ne [int]$ProbePixels) {throw 'Unexpected pixel probe execution receipt.'}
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
    $rows=@(for ($i=0;$i -lt $frames.Count;++$i) {
        $frame=$frames[$i]
        $sample=$match.Frames[$i]
        [pscustomobject]@{Frame=$frame.Frame;Input=$frame.Input;Status=$sample.Status
            Active=$frame.Active
            Mode=if ($sample.Rows.Count -eq 1) { $sample.Rows[0]['PresentMode'] } else { $null }
            SyncInterval=if ($sample.Rows.Count -eq 1) { $sample.Rows[0]['SyncInterval'] } else { $null }
            AllowsTearing=if ($sample.Rows.Count -eq 1) { $sample.Rows[0]['AllowsTearing'] } else { $null }
            NextDisplayGapMs=$sample.NextDisplayGapMs
            OrderConflictLine=$sample.OrderConflictLine
            ConflictingEstimateMs=if ($sample.Status -ceq 'DisplayOrderConflict') {
                ([decimal]$sample.DisplayedQpc-$frame.Received)*1000/$plan.QpcFrequency
            } else {$null}
            ReceivedToDrawMs=([decimal]$frame.Drawn-$frame.Received)*1000/$plan.QpcFrequency
            DrawToPresentMs=if ($sample.Rows.Count -eq 1) {
                ([decimal]$sample.Rows[0].QPCTime-$frame.Drawn)*1000/$plan.QpcFrequency
            } else {$null}
            PresentToDisplayMs=if ($sample.Status -ceq 'Matched') { $sample.MsUntilDisplayed } else { $null }
            EstimatedDisplayedMs=if ($sample.Status -ceq 'Matched') {
                ([decimal]$sample.DisplayedQpc-$frame.Received)*1000/$plan.QpcFrequency
            } else {$null}
        }
    })
    $matched=@($rows | Where-Object Status -ceq 'Matched')
    $maximum=if ($matched.Count) { ($matched | Sort-Object EstimatedDisplayedMs -Descending)[0].EstimatedDisplayedMs }
    $summary=[ordered]@{Action=$plan.Action; Status=$match.Status; Limitation=$plan.Limitations; ValidationRunId=$ValidationRunId
        Matched=$matched.Count; Unmatched=$rows.Count-$matched.Count; MaximumEstimateMs=$maximum
        AtOrAbove50Ms=@($matched | Where-Object EstimatedDisplayedMs -ge 50 | ForEach-Object Input)
        ConflictAtOrAbove50Ms=@($rows | Where-Object ConflictingEstimateMs -ge 50 | ForEach-Object Input)
        Samples=$frames; Estimates=$rows; VisibleFeedback='Unverified'; PixelStatus='NotRequested'}
    if ($ProbePixels) { $summary.ProbePixels=$true; $summary.PixelStatus='Pending' }
    if ($plan.Contains('BuildId')) {
        $summary.VSyncRequested=$plan.VSyncRequested
        $summary.NoFrameLagRequested=$plan.NoFrameLagRequested
        $summary.BuildId=$plan.BuildId
        $summary.SourceIdentity=$plan.SourceIdentity
        $summary.PackageDigest=$plan.PackageDigest
        $summary.TestRunId=$plan.TestRunId
    }
    # Keep slow or missing presents available even if the independent pixel check fails.
    $summary | ConvertTo-Json -Depth 10 | Set-Content "$out/summary.json"
    if ($ProbePixels) {
        try {
            $pairs=@(Read-ViewPixels -Messages $report.tests[0].entries.event.message -Samples $frames -Association $match -Saved (Join-Path $user 'Saved'))
            ConvertTo-Json -InputObject $pairs -Depth 6 | Set-Content "$out/pixels.json"
            $summary.PixelStatus='Recorded'
        } catch {
            $summary.PixelStatus='Failed'
            $summary.PixelError=$_.Exception.Message
            throw
        } finally {
            $summary | ConvertTo-Json -Depth 10 | Set-Content "$out/summary.json"
        }
    }
    $summary
}

Export-ModuleMember -Function New-ViewCapturePlan, Get-ViewMonitorArguments, Complete-ViewCapture

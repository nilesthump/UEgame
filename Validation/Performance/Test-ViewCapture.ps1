#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
Import-Module "$root/Scripts/Performance/ViewCapture.psm1"

# All records here are synthetic. No game or display observer is launched.
$id=[guid]::NewGuid().ToString('N')
$run=Join-Path $root ".build/capture-fixtures/$id"
$dir=Join-Path $run 'B14.viewpresent.1'
$out=Join-Path $dir 'capture'
$report=Join-Path $dir 'report'
[void](New-Item -ItemType Directory -Path $out)
[void](New-Item -ItemType Directory -Path $report)
$csv=Join-Path $out 'frames.csv'
$plan=New-ViewCapturePlan Switch
$plan.TraceId=[guid]::NewGuid().ToString('N')
$plan.TestRunId=[guid]::NewGuid().ToString('N')
$plan.Monitor='PresentMon.exe'
$plan.Program='UEgame.exe'
$plan.QpcFrequency=1000000
$plan.BuildId='b'*32
$plan.PackageDigest='c'*64
$plan.SourceIdentity='a'*64
$plan.VSyncRequested=$false
$plan.NoFrameLagRequested=$false
$worker=@{Exited=$true;Clean=$true;Cancelled=$false;TimedOut=$false;ExitCode=0;Error=$null;ProcessId=17
    Program=$plan.Program;Arguments=@("-ExperimentTestRun=$($plan.TestRunId)","-UserDir=$(Join-Path $run "data-$($plan.TestRunId)/user")",
        "-ExecCmds=Automation RunTests ^$($plan.NativeCase)$;Quit","-ReportExportPath=$report")}
$monitor=$worker.Clone()
$monitor.Program=$plan.Monitor
$monitor.ProcessId=42
$monitor.Arguments=@(Get-ViewMonitorArguments 17 $plan.TraceId $csv $plan.TraceSeconds)

$lines=@('ProcessID,QPCTime,SwapChainAddress,Dropped,msUntilDisplayed,SyncInterval,AllowsTearing,PresentMode')
$events=@(foreach ($i in 1..6) {
    $q=100000*$i
    $message="ViewProbe Sample=$i PID=17 Run=2147483657 Generation=0 Control=4 Input=$i " +
        "Sent=$q Expected=$($q+1) Received=$($q+1) Entered=$($q+2) Applied=$($q+3) " +
        "Revision=$($i+1) Frame=$($i+100) Drawn=$($q+4) BeginQpc=$($q+5) EndQpc=$($q+6) " +
        "Starts=1 Ends=1 Notifications=1 Active=$($i%2)"
    $delay=if ($i -eq 4) {'60.0'} else {'2.0'}
    $lines+="17,$($q+5),0x1234,0,$delay,0,1,Flip"
    @{event=@{message=$message}}
})
@{tests=@(@{fullTestPath=$plan.NativeCase;entries=$events})}|ConvertTo-Json -Depth 8|Set-Content "$report/index.json"
$lines|Set-Content $csv
function Read-Fixture {
    Complete-ViewCapture $plan $id $run $dir $out $worker $monitor 17
}
function Assert-Rejected([string]$Expected) {
    try { $null=Read-Fixture } catch {
        if ($_.Exception.Message -notlike "*$Expected*") { throw }
        return
    }
    throw "Accepted invalid capture: $Expected"
}
$s=Read-Fixture
if ($s.Status -ne 'Matched' -or $s.Matched -ne 6 -or $s.Unmatched -ne 0 -or
    $s.MaximumEstimateMs -ne 60.004D -or $s.AtOrAbove50Ms.Count -ne 1 -or $s.AtOrAbove50Ms[0] -ne 4 -or
    $s.Estimates[1].Active -or $s.Estimates[0].NextDisplayGapMs -ne 100 -or $s.Estimates[5].NextDisplayGapMs -ne $null -or
    $s.Estimates[0].SyncInterval -ne '0' -or $s.Estimates[0].AllowsTearing -ne '1' -or
    $s.VisibleFeedback -ne 'Unverified' -or $s.PixelStatus -ne 'NotRequested') {
    throw 'Lost slow estimate, display metadata, inactive sample or final unknown gap.'
}
# A non-probe present arrives after the slow input but is estimated to
# display first. Keep the suspect raw timing separate from valid estimates.
@($lines[0..4]) + @('17,410005,0x1234,0,1.0,0,1,Flip') + @($lines[5..6]) | Set-Content $csv
$s=Read-Fixture
if ($s.Status -ne 'Incomplete' -or $s.Matched -ne 5 -or $s.Unmatched -ne 1 -or
    $s.Estimates[3].Status -ne 'DisplayOrderConflict' -or $s.Estimates[3].OrderConflictLine -ne 6 -or
    $null -ne $s.Estimates[3].PresentToDisplayMs -or
    $null -ne $s.Estimates[3].EstimatedDisplayedMs -or $s.Estimates[3].ConflictingEstimateMs -ne 60.004D -or
    $s.MaximumEstimateMs -ne 2.004D -or $s.AtOrAbove50Ms.Count -or
    $s.ConflictAtOrAbove50Ms.Count -ne 1 -or $s.ConflictAtOrAbove50Ms[0] -ne 4 -or
    $s.VisibleFeedback -ne 'Unverified') {
    throw 'A conflicting display was accepted, discarded, or mixed with ordered estimates.'
}
$lines[3]=$lines[3].Replace(',0,2.0,',',1,0.0,')
$lines[0,1,3,4,5,6]|Set-Content $csv
$s=Read-Fixture
if ($s.Status -ne 'Incomplete' -or $s.Matched -ne 4 -or $s.Unmatched -ne 2 -or
    $s.Estimates[1].Status -ne 'Missing' -or $s.Estimates[2].Status -ne 'Dropped' -or
    $null -ne $s.Estimates[2].EstimatedDisplayedMs -or $s.MaximumEstimateMs -ne 60.004D) {
    throw 'Did not preserve missing, dropped and slow samples together.'
}
$monitor.Arguments[1]='99'
Assert-Rejected 'Different capture arguments'
$monitor.Arguments[1]='17'
$monitor.TimedOut=$true
Assert-Rejected 'PresentMon capture unavailable'
$monitor.TimedOut=$false
$worker.ProcessId=99
Assert-Rejected 'Wrong probe worker'
$worker.ProcessId=17
$worker.Arguments+="-UserDir=$root"
Assert-Rejected 'Wrong private'
$worker.Arguments=$worker.Arguments[0..3]
$worker.Arguments+='-vsync'
Assert-Rejected 'synchronization option'
$plan.VSyncRequested=$true
$plan.NoFrameLagRequested=$true
Assert-Rejected 'frame lag option'
$worker.Arguments+='-ini:Engine:[SystemSettings]:r.OneFrameThreadLag=1'
Assert-Rejected 'frame lag option'
$worker.Arguments[-1]='-ini:Engine:[SystemSettings]:r.OneFrameThreadLag=0'
if (!(Read-Fixture).NoFrameLagRequested) { throw 'Lost thread lag request.' }
$worker.Arguments+='-ProbePixels'
Assert-Rejected 'Unexpected pixel'
$plan.ProbePixels=$true
try { $null=Read-Fixture; throw 'Accepted missing pixels.' } catch {
    $failed=Get-Content "$out/summary.json" -Raw | ConvertFrom-Json
    if ($failed.PixelStatus -ne 'Failed' -or !$failed.PixelError -or
        [Math]::Abs($failed.MaximumEstimateMs - 60.004) -gt 0.000001 -or $failed.Unmatched -ne 2) { throw }
}
'View capture identity, incomplete input census and pixel failure fixtures passed.'

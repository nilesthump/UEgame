#Requires -Version 7.2
# All inputs here are synthetic importer fixtures, independent of game delivery records.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationPerformance.psm1') -Force
$root = Join-Path (Resolve-Path "$PSScriptRoot/../..") ('.build/performance-fixture-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $root
$template = Join-Path $PSScriptRoot '../../Validation/Templates/InputToPresent.json'
$doc = Get-Content -LiteralPath $template -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$doc.ValidationRunId = 'synthetic-importer-regression'
$doc.PackageDigest = 'a' * 64
$doc.CaptureKind = 'Measured'
$doc.DisplayEvidenceKind = 'DisplayedEvent'
foreach ($field in @($doc.Environment.Keys)) { $doc.Environment[$field] = "synthetic $field" }
$doc.PlannedAtUtc = '2000-01-01T00:00:00Z'
$doc.CaptureStartedAtUtc = '2000-01-01T00:01:00Z'
$doc.CaptureEndedAtUtc = '2000-01-01T00:02:00Z'
$doc.Clock = @{ Mapping=1; Calibration='synthetic'; MaximumTimingErrorNs=0 }
$plan = $doc.Plan[0]
$plan.Id = 'mixed'
$plan.Description = 'synthetic stress and operations'
$plan.Startup = 'Warm'
$plan.ExpectedInputs = $plan.Actions.Count
$doc.Inputs = @()
$doc.Samples = @()
$doc.Frames = @()
for ($i = 0; $i -lt $plan.Actions.Count; $i++) {
    $action = $plan.Actions[$i]
    $key = @{ Run=42; RecoveryGeneration=0; ControlEpoch=3; InputId=$i+1 }
    $frame = @{ ViewportBinding=2; SwapChainGeneration=1; PresentId=$i+10 }
    $t = 100000000 * $i
    $actionKey = if ($action -cin 'Swing','CastRelease') { @{ Run=42; SourceEntity=5; SourceGeneration=0; ActionSerial=$i+1 } }
    $doc.Inputs += @{ Key=$key; Scenario='mixed'; Phase='Normal'; Action=$action; Conditions=@($plan.Conditions[$i]);
        ClockMapping=1; ReceivedNs=$t }
    $doc.Samples += @{
        Core=@{ Key=$key; ClockMapping=1; EnteredNs=$t+100; ExitedNs=$t+200 }
        Change=@{ Key=$key; ClockMapping=1; ChangedNs=$t+180; ChangeId=$i+34; ActionKey=$actionKey }
        Feedback=@{ Key=$key; ChangeId=$i+34; FeedbackId=$i+10; Frame=$frame }
    }
    $doc.Frames += @{ Frame=$frame; Event='Displayed'; ClockMapping=1; ObservedNs=$t+($i+1)*1000000; MaximumTimingErrorNs=0 }
}
$doc.Interruptions = @(@{ Scenario='mixed'; Phase='Recovery'; StartedNs=300; EndedNs=800; ClockMapping=1; Reason='synthetic fixture' })
$seed = $doc | ConvertTo-Json -Depth 16
$results = [Collections.Generic.List[object]]::new()

function Check([string]$Name, [scriptblock]$Edit, [string]$Expected, [scriptblock]$Verify = { param($r) $true }) {
    $data = $seed | ConvertFrom-Json -AsHashtable
    & $Edit $data
    $path = Join-Path $root "$Name.json"
    $data | ConvertTo-Json -Depth 16 | Set-Content -LiteralPath $path -Encoding utf8
    $r = Import-InputToPresentEvidence -Path $path -ExpectedRunId $doc.ValidationRunId -ExpectedPackageDigest $doc.PackageDigest
    if ($r.Status -cne $Expected -or !(& $Verify $r)) {
        throw "$Name expected $Expected, got $($r | ConvertTo-Json -Depth 5 -Compress)"
    }
    $results.Add(@{ Check=$Name; Status=$r.Status; Slow=$r.SlowSamples; Uncertain=$r.UncertainSamples; Missing=$r.MissingSamples })
}

Check complete {} Passed { param($r) $r.MatchedSamples -eq 8 -and $r.P50Milliseconds -eq 4 -and $r.P99Milliseconds -eq 8 -and
    $r.MaxMilliseconds -eq 8 -and $r.Interruptions[0].Milliseconds -eq 0.0005d }
Check zero { param($d) $d.Inputs=@(); $d.Samples=@(); $d.Frames=@() } Unverified
Check wrongCandidate { param($d) $d.ValidationRunId='other' } Unverified
Check wrongPackage { param($d) $d.PackageDigest='b'*64 } Unverified
Check noMeasurement { param($d) $d.CaptureKind='NotMeasured' } Unverified
Check cpuOnly { param($d) $d.DisplayEvidenceKind='CpuSubmission' } Unverified
Check noHardware { param($d) $d.Environment.Cpu='' } Unverified
Check latePlan { param($d) $d.PlannedAtUtc='2000-01-01T05:00:00Z' } Unverified
Check emptyPlan { param($d) $d.Plan=@() } Unverified
Check badStartup { param($d) $d.Plan[0].Startup='Unspecified' } Unverified
Check missingReceived { param($d) $d.Inputs=$d.Inputs[1..7] } Unverified
Check missingSample { param($d) $d.Samples=$d.Samples[1..7] } Unverified { param($r) $r.TotalSamples -eq 8 -and $r.MissingSamples -eq 1 }
Check duplicateInput { param($d) $d.Inputs+=@($d.Inputs[0]) } Unverified
Check duplicateSample { param($d) $d.Samples+=@($d.Samples[0]) } Unverified
Check orphanSample { param($d) $d.Samples[3].Core.Key.ControlEpoch=4 } Unverified
Check missingStress { param($d) $d.Inputs[2].Conditions=@() } Unverified
Check nonOrdinaryCoverage { param($d) $d.Inputs[0].Phase='Recovery' } Unverified
Check omittedAction { param($d) $d.Plan[0].Actions=$d.Plan[0].Actions[1..7]; $d.Inputs[0].Action='Turn' } Unverified
Check unplannedInput { param($d) $d.Inputs[0].Scenario='other' } Unverified
Check wrongGeneration { param($d) $d.Samples[0].Change.Key.RecoveryGeneration=1 } Unverified
Check wrongChange { param($d) $d.Samples[0].Feedback.ChangeId=2 } Unverified
Check wrongActionSource { param($d) $d.Samples[5].Change.ActionKey.Run=7 } Unverified
Check missingCreatedAction { param($d) $d.Samples[7].Change.ActionKey=$null } Unverified
Check clockMismatch { param($d) $d.Frames[0].ClockMapping=2 } Unverified
Check outOfOrder { param($d) $d.Samples[0].Core.ExitedNs=99 } Unverified
Check earlyState { param($d) $d.Samples[0].Change.ChangedNs=99 } Unverified
Check timeOverflow { param($d) $d.Frames[0].ObservedNs='18446744073709551616' } Unverified
Check negativeError { param($d) $d.Frames[0].MaximumTimingErrorNs=-1 } Unverified
Check noDisplayed { param($d) $d.Frames[0].Event='PresentCalled' } Unverified
Check submitted { param($d) $d.Frames[0].Event='RenderSubmitted' } Unverified
Check wrongSwapChain { param($d) $d.Frames[0].Frame.SwapChainGeneration=7 } Unverified
Check dropped { param($d) $d.Frames[0].Event='Dropped' } Unverified { param($r) $r.DroppedFrames -eq 1 -and $r.MissingSamples -eq 1 }
Check duplicateFrame { param($d) $d.Frames+=@($d.Frames[0]) } Unverified
Check exactLimit { param($d) $d.Frames[0].ObservedNs=50000000 } Failed { param($r) $r.FailedSamples -eq 1 -and $r.SlowSamples -eq 1 }
Check justUnder { param($d) $d.Frames[0].ObservedNs=49999999 } Passed
Check uncertaintyFromBelow { param($d) $d.Frames[0].ObservedNs=49999999; $d.Clock.MaximumTimingErrorNs=1 } Unverified {
    param($r) $r.UncertainSamples -eq 1 -and $r.SlowSamples -eq 0 }
Check uncertaintyFromAbove { param($d) $d.Frames[0].ObservedNs=50000001; $d.Frames[0].MaximumTimingErrorNs=2 } Unverified {
    param($r) $r.UncertainSamples -eq 1 -and $r.SlowSamples -eq 1 }
Check definiteSlow { param($d) $d.Frames[0].ObservedNs=55000000; $d.Frames[0].MaximumTimingErrorNs=5000000 } Failed
Check slowAndMissing { param($d) $d.Frames[0].ObservedNs=51000000; $d.Samples=$d.Samples[0..6] } Failed {
    param($r) $r.SlowSamples -eq 1 -and $r.MissingSamples -eq 1 }
Check invalidPause { param($d) $d.Interruptions[0].EndedNs=1 } Unverified
$blank = Import-InputToPresentEvidence -Path $template
$missing = Import-InputToPresentEvidence -Path (Join-Path $root 'missing.json')
if ($blank.Status -cne 'Unverified' -or $missing.Status -cne 'Unverified') { throw 'Missing or empty records passed.' }
$results | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $root 'regression.json') -Encoding utf8
"Passed $($results.Count) synthetic performance cases plus template and missing-file checks. Reports: $root"

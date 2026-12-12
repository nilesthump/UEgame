#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Read-Unsigned($Value, [string] $Name, [switch] $Positive) {
    [uint64] $number = 0
    if ($null -eq $Value -or ![uint64]::TryParse([string]$Value,
            [Globalization.NumberStyles]::None, [Globalization.CultureInfo]::InvariantCulture, [ref]$number) -or
        ($Positive -and $number -eq 0)) { throw "Invalid unsigned integer $Name." }
    # Decimal keeps comparison and subtraction exact over the full uint64 range.
    [decimal]$number
}

function Read-Text($Record, [string] $Name) {
    $value = $Record[$Name]
    if ($value -isnot [string] -or [string]::IsNullOrWhiteSpace($value)) { throw "Missing text $Name." }
    $value
}

function Get-TraceKey($Key, [switch] $Frame) {
    if ($Frame) {
        $fields = 'ViewportBinding','SwapChainGeneration','PresentId'
        $positive = $fields
    } else {
        $fields = 'Run','RecoveryGeneration','ControlEpoch','InputId'
        $positive = 'Run','InputId'
    }
    ($fields | ForEach-Object { Read-Unsigned $Key[$_] $_ -Positive:($positive -contains $_) }) -join '/'
}

function Get-TraceTime($Record, [string] $Name, [decimal] $Mapping) {
    if ((Read-Unsigned $Record.ClockMapping 'ClockMapping' -Positive) -ne $Mapping) { throw 'Clock mapping mismatch.' }
    Read-Unsigned $Record[$Name] $Name
}

function Read-TraceUtc($Record, [string] $Name) {
    $value = $Record[$Name]
    # ConvertFrom-Json can materialize ISO timestamps as DateTime depending on the host version.
    if ($value -is [datetime] -and $value.Kind -eq [DateTimeKind]::Utc) { return $value }
    if ($value -isnot [string] -or $value -cnotmatch 'Z$') { throw "Expected UTC timestamp $Name." }
    [DateTimeOffset]::Parse($value, [Globalization.CultureInfo]::InvariantCulture).UtcDateTime
}

function Register-ScenarioPlan($Document, $Issues) {
    $plan = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
    foreach ($scenario in $Document.Plan) {
        $id = Read-Text $scenario Id
        $null = Read-Text $scenario Description
        if ($scenario.Startup -cnotin 'Cold','Warm') { throw "Missing cold/warm startup for $id." }
        $minimum = Read-Unsigned $scenario.ExpectedInputs ExpectedInputs -Positive
        foreach ($field in 'Actions','Conditions') {
            if ($scenario[$field] -isnot [array] -or ($field -ceq 'Actions' -and !$scenario[$field].Count)) {
                throw "Invalid plan $field for $id."
            }
            foreach ($tag in $scenario[$field]) {
                if ($tag -isnot [string] -or [string]::IsNullOrWhiteSpace($tag)) { throw "Invalid plan tag for $id." }
            }
        }
        $plan.Add($id, @{ Definition=$scenario; Minimum=$minimum; Observed=0
            Actions=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
            Conditions=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal) })
    }
    if (!$plan.Count) { $Issues.Add('Empty sampling plan.') }
    return ,$plan
}

function Read-FrameEvents($Document, $Result, [decimal] $Mapping) {
    $ends = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
    foreach ($frame in $Document.Frames) {
        try {
            $key = Get-TraceKey $frame.Frame -Frame
            $time = Get-TraceTime $frame ObservedNs $Mapping
            if ($frame.Event -cnotin 'Displayed','Dropped','RenderSubmitted','PresentCalled') {
                throw "Unknown frame event for $key."
            }
            if ($frame.Event -cin 'Displayed','Dropped') {
                $errorNs = Read-Unsigned $frame.MaximumTimingErrorNs MaximumTimingErrorNs
                $ends.Add($key, @{ Event=$frame.Event; Time=$time; ErrorNs=$errorNs })
                if ($frame.Event -ceq 'Dropped') { $Result.DroppedFrames++ }
            }
        } catch { $Result.Issues.Add("Frame: $($_.Exception.Message)") }
    }
    return ,$ends
}

function Measure-Feedback($InputRow, $Sample, $Ends, [decimal] $Mapping, [decimal] $CalibrationError) {
    $inputKey = Get-TraceKey $InputRow.Key
    foreach ($part in $Sample.Core,$Sample.Change,$Sample.Feedback) {
        if ((Get-TraceKey $part.Key) -cne $inputKey) { throw 'Input identity mismatch.' }
    }
    $start = Get-TraceTime $InputRow ReceivedNs $Mapping
    $entered = Get-TraceTime $Sample.Core EnteredNs $Mapping
    $exited = Get-TraceTime $Sample.Core ExitedNs $Mapping
    $change = Get-TraceTime $Sample.Change ChangedNs $Mapping
    $changeId = Read-Unsigned $Sample.Change.ChangeId ChangeId -Positive
    if ((Read-Unsigned $Sample.Feedback.ChangeId ChangeId -Positive) -ne $changeId) { throw 'Change identity mismatch.' }
    $null = Read-Unsigned $Sample.Feedback.FeedbackId FeedbackId -Positive
    $action = $Sample.Change['ActionKey']
    if ($null -ne $action -or $InputRow.Action -cin 'Swing','CastRelease') {
        if ((Read-Unsigned $action.Run Run -Positive) -ne (Read-Unsigned $InputRow.Key.Run Run)) {
            throw 'Action belongs to another game run.'
        }
        $null = Read-Unsigned $action.SourceEntity SourceEntity -Positive
        $null = Read-Unsigned $action.SourceGeneration SourceGeneration
        $null = Read-Unsigned $action.ActionSerial ActionSerial -Positive
    }
    $frame = Get-TraceKey $Sample.Feedback.Frame -Frame
    if (!$Ends.ContainsKey($frame) -or $Ends[$frame].Event -cne 'Displayed') { throw 'Missing actual display of the feedback frame.' }
    $end = $Ends[$frame]
    if ($entered -lt $start -or $exited -lt $entered -or $change -lt $entered -or
        $end.Time -lt $change -or $end.Time -lt $exited) { throw 'Invalid input/core/change/display ordering.' }
    $errorNs = [Math]::Max($end.ErrorNs, $CalibrationError)
    $duration = $end.Time - $start
    $status = if ($duration - $errorNs -ge 50000000) { 'Failed' }
        elseif ($duration + $errorNs -ge 50000000) { 'Uncertain' }
        else { 'Passed' }
    @{ DurationNs=$duration; MaximumTimingErrorNs=$errorNs; Status=$status; Frame=$frame }
}

function Import-InputToPresentEvidence {
    [CmdletBinding()]
    param([Parameter(Mandatory)] [string] $Path, [string] $ExpectedRunId, [string] $ExpectedPackageDigest)
    $result = [ordered]@{ Status='Unverified'; RunId=$null; PackageDigest=$null
        TotalSamples=0; MatchedSamples=0; MissingSamples=0; SlowSamples=0; UncertainSamples=0; FailedSamples=0; DroppedFrames=0
        MaxMilliseconds=$null; P50Milliseconds=$null; P95Milliseconds=$null; P99Milliseconds=$null
        Issues=[Collections.Generic.List[string]]::new(); Samples=[Collections.Generic.List[object]]::new()
        Interruptions=[Collections.Generic.List[object]]::new() }
    try {
        $doc = Get-Content -LiteralPath $Path -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
        $result.RunId = Read-Text $doc ValidationRunId
        $result.PackageDigest = Read-Text $doc PackageDigest
        if (($ExpectedRunId -and $ExpectedRunId -cne $result.RunId) -or
            $result.PackageDigest -cnotmatch '^[a-f0-9]{64}$' -or
            ($ExpectedPackageDigest -and $ExpectedPackageDigest -cne $result.PackageDigest)) { throw 'Candidate build or package mismatch.' }
        if ($doc.CaptureKind -cne 'Measured') { throw 'No measured trace.' }
        if ($doc.DisplayEvidenceKind -cnotin 'DisplayedEvent','ExternalDisplayObservation') { throw 'No actual display observer.' }
        foreach ($name in 'Cpu','Gpu','Memory','OperatingSystem','Driver','Engine','Compiler','BuildConfiguration',
                'ContentIdentity','Resolution','Quality','WindowMode','Sync','FrameLimit','InputDevice','InputMethod',
                'SamplingMethod','PresentationSource','DiagnosticOverhead','DeviceToClientDelay') {
            $null = Read-Text $doc.Environment $name
        }
        $plannedAt = Read-TraceUtc $doc PlannedAtUtc
        $startedAt = Read-TraceUtc $doc CaptureStartedAtUtc
        $endedAt = Read-TraceUtc $doc CaptureEndedAtUtc
        if ($plannedAt -gt $startedAt -or $endedAt -lt $startedAt) { throw 'Invalid planning or capture interval.' }
        $mapping = Read-Unsigned $doc.Clock.Mapping Mapping -Positive
        $null = Read-Text $doc.Clock Calibration
        $calibrationError = Read-Unsigned $doc.Clock.MaximumTimingErrorNs MaximumTimingErrorNs
        foreach ($name in 'Plan','Inputs','Samples','Frames','Interruptions') {
            if ($doc[$name] -isnot [array]) { throw "Missing trace array $name." }
        }
        $plan = Register-ScenarioPlan $doc $result.Issues
        $ends = Read-FrameEvents $doc $result $mapping
        foreach ($pause in $doc.Interruptions) {
            $reason = Read-Text $pause Reason
            $phase = Read-Text $pause Phase
            $begin = Get-TraceTime $pause StartedNs $mapping
            $end = Get-TraceTime $pause EndedNs $mapping
            if ($end -lt $begin -or !$plan.ContainsKey($pause.Scenario)) { throw 'Invalid interruption interval or scenario.' }
            $result.Interruptions.Add(@{ Scenario=$pause.Scenario; Phase=$phase; Reason=$reason
                StartedNs=$begin; EndedNs=$end; Milliseconds=($end-$begin)/1000000 })
        }
        $samples = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
        foreach ($sample in $doc.Samples) {
            try { $samples.Add((Get-TraceKey $sample.Core.Key), $sample) }
            catch { $result.Issues.Add("Sample: $($_.Exception.Message)") }
        }
        $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $durations = [Collections.Generic.List[decimal]]::new()
        $result.TotalSamples = $doc.Inputs.Count
        foreach ($row in $doc.Inputs) {
            $entry = [ordered]@{ Key=$row['Key']; Scenario=$row['Scenario']; Action=$row['Action']; Phase=$row['Phase']
                Status='Unmatched'; DurationNs=$null; MaximumTimingErrorNs=$null; Frame=$null; Reason=$null }
            try {
                $key = Get-TraceKey $row.Key
                if (!$seen.Add($key)) { throw "Duplicate received input $key." }
                $null = Read-Text $row Phase
                $scenario = $plan[$row.Scenario]
                if ($row.Action -cnotin $scenario.Definition.Actions -or $row.Conditions -isnot [array]) {
                    throw 'Unexpected action or invalid observed conditions.'
                }
                foreach ($tag in $row.Conditions) {
                    if ($tag -cnotin $scenario.Definition.Conditions) { throw 'Unexpected observed condition.' }
                }
                if (!$samples.ContainsKey($key)) { throw 'Received input has no feedback sample.' }
                $match = Measure-Feedback $row $samples[$key] $ends $mapping $calibrationError
                foreach ($name in $match.Keys) { $entry[$name] = $match[$name] }
                $result.MatchedSamples++
                if ($match.DurationNs -ge 50000000) { $result.SlowSamples++ }
                if ($match.Status -ceq 'Failed') { $result.FailedSamples++ }
                if ($match.Status -ceq 'Uncertain') { $result.UncertainSamples++ }
                $durations.Add($match.DurationNs / 1000000)
                if ($row.Phase -ceq 'Normal') {
                    $scenario.Observed++
                    $null = $scenario.Actions.Add($row.Action)
                    foreach ($tag in $row.Conditions) { $null = $scenario.Conditions.Add($tag) }
                }
            } catch {
                $entry.Reason = $_.Exception.Message
                $result.Issues.Add("Input $($result.Samples.Count + 1): $($entry.Reason)")
            }
            $result.Samples.Add($entry)
        }
        $result.MissingSamples = $result.TotalSamples - $result.MatchedSamples
        foreach ($key in $samples.Keys) {
            if (!$seen.Contains($key)) { $result.Issues.Add("Orphan feedback sample $key.") }
        }
        $actions = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $conditions = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($item in $plan.Values) {
            if ($item.Observed -lt $item.Minimum -or !$item.Actions.IsSupersetOf([string[]]$item.Definition.Actions) -or
                !$item.Conditions.IsSupersetOf([string[]]$item.Definition.Conditions)) {
                $result.Issues.Add("Incomplete scenario $($item.Definition.Id).")
            }
            $actions.UnionWith($item.Actions)
            $conditions.UnionWith($item.Conditions)
        }
        if (!$actions.IsSupersetOf([string[]]('Move','Turn','Camera','View','Map','Swing','AimHold','CastRelease')) -or
            !$conditions.IsSupersetOf([string[]]('FiveEnemies','MultipleProjectiles','TreeCut','FallingTree','FireRain','DynamicNavigation','VoiceSubtitles','SnapshotSave'))) {
            $result.Issues.Add('Incomplete required ordinary operations or stress coverage.')
        }
        if ($durations.Count) {
            $durations.Sort()
            $result.MaxMilliseconds = $durations[$durations.Count-1]
            foreach ($percent in 50,95,99) {
                $rank = [int][Math]::Ceiling($durations.Count * $percent / 100.0)
                $result["P${percent}Milliseconds"] = $durations[$rank-1]
            }
        }
        if ($result.FailedSamples) { $result.Status = 'Failed' }
        elseif ($result.MatchedSamples -gt 0 -and !$result.Issues.Count -and !$result.UncertainSamples) { $result.Status = 'Passed' }
    } catch { $result.Issues.Add($_.Exception.Message) }
    [pscustomobject]$result
}

Export-ModuleMember -Function Import-InputToPresentEvidence

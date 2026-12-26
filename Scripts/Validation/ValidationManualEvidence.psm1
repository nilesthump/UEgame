#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')

function Get-PackageManifest {
    param([Parameter(Mandatory)] [string] $PackageRoot)
    $root = Get-ValidationPath $PackageRoot
    $identity = Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $root 'BUILD-IDENTITY.json')) |
        ConvertFrom-Json -AsHashtable
    foreach ($key in 'buildId','sourceCommit','configuration','engine') {
        if ([string]::IsNullOrWhiteSpace($identity[$key])) { throw "Missing package identity field: $key" }
    }
    $files = [Collections.Generic.SortedDictionary[string,string]]::new([StringComparer]::Ordinal)
    $windows = Get-ValidationPath (Join-Path $root 'Windows')
    foreach ($file in Get-ChildItem -LiteralPath $windows -Recurse -File -Force) {
        $name = [IO.Path]::GetRelativePath($root,$file.FullName).Replace('\','/')
        if ($name.StartsWith('Windows/UEgame/Saved/', [StringComparison]::OrdinalIgnoreCase)) { continue }
        $path = Get-ValidationPath $file.FullName
        $files.Add($name,(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant())
    }
    if (!$files.ContainsKey('Windows/UEgame/Binaries/Win64/UEgame.exe') -or
        !@($files.Keys -clike 'Windows/UEgame/Content/Paks/*').Count) { throw 'Missing Win64 game or cooked content.' }
    $content = [Text.Encoding]::UTF8.GetBytes(($files | ConvertTo-Json -Compress))
    $sha = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($content)).ToLowerInvariant()
    [ordered]@{ BuildId=$identity.buildId; SourceIdentity=$identity.sourceCommit; Configuration=$identity.configuration
        Engine=$identity.engine; PackageDigest=$sha; Files=$files }
}

function Read-ObservationAttachment {
    param($Ref, [string] $Root, [string] $Dest)
    $name = $Ref.Path
    if ([string]::IsNullOrWhiteSpace($name) -or [IO.Path]::IsPathRooted($name) -or
        $name.Contains(':') -or ($name -split '[/\\]') -contains '..' -or $Ref.Sha256 -cnotmatch '^[a-f0-9]{64}$') {
        throw 'Invalid observation evidence reference.'
    }
    $source = Get-ValidationPath (Join-Path $Root $name)
    $target = Join-Path $Dest $Ref.Sha256
    if (!(Test-Path -LiteralPath $target)) { [IO.File]::Copy($source,$target,$false) }
    if ((Get-FileHash -LiteralPath $source).Hash.ToLowerInvariant() -cne $Ref.Sha256 -or
        (Get-FileHash -LiteralPath $target).Hash.ToLowerInvariant() -cne $Ref.Sha256) {
        throw "Observation evidence bytes changed: $name"
    }
    $target
}

function Compare-RecordValue($Left, $Right) {
    if ($null -eq $Left -or $null -eq $Right) { return $null -eq $Left -and $null -eq $Right }
    if ($Left.GetType() -ne $Right.GetType()) { return $false }
    if ($Left -is [Collections.IDictionary]) {
        if ($Left.Count -ne $Right.Count) { return $false }
        foreach ($name in $Left.Keys) {
            if (!$Right.Contains($name) -or !(Compare-RecordValue $Left[$name] $Right[$name])) { return $false }
        }
        return $true
    }
    if ($Left -is [array]) {
        if ($Left.Count -ne $Right.Count) { return $false }
        for ($index=0; $index -lt $Left.Count; $index++) {
            if (!(Compare-RecordValue $Left[$index] $Right[$index])) { return $false }
        }
        return $true
    }
    return $Left -ceq $Right
}

# Version four stores policy and generation counters as exact unsigned strings.
# Older playable saves may already have delivered one speaker without metadata.
function Assert-DeliveryFields($Result) {
    $schema=$Result['SchemaVersion']
    if ($Result.Contains('SchemaVersion') -and
        (($schema -isnot [long] -and $schema -isnot [int]) -or $schema -notin 1,2,3,4)) {
        throw 'Invalid committed result schema.'
    }
    if ($schema -ne 4) {
        if ($Result.Contains('CrowdDelivery') -or $Result.Contains('TeacherDelivery')) {
            throw 'Delivery metadata requires schema four.'
        }
        return
    }
    $health=@{VoiceAndText='VoiceCompleted';TextOnlyChosen='NotRequested';TextFallback='Fault'}
    $bindings=@{CrowdDelivery='CrowdContentDelivered';TeacherDelivery='TeacherRecallDelivered'}
    if ($Result['RecoveryUsed'] -isnot [bool]) { throw 'Missing recovery state for delivery records.' }
    $branch=$Result['LockedTeacherBranch']
    $outcome=$Result['Outcome']
    if (($outcome -cin 'Sword','Magic','Mixed' -and $branch -cne $outcome) -or
        (($Result['CrowdContentDelivered'] -or $Result['TeacherRecallDelivered']) -and
         ($branch -isnot [string] -or $branch -cnotin 'Sword','Magic','Mixed'))) {
        throw 'Missing or foreign delivery branch.'
    }
    foreach ($name in $bindings.Keys) {
        $delivered=$Result[$bindings[$name]]
        if (!$Result.Contains($name) -or $delivered -isnot [bool] -or
            ($outcome -cin 'Sword','Magic','Mixed' -and !$delivered) -or
            ($outcome -cin 'ChildDied','PlayerDied' -and $delivered)) { throw "Invalid delivery field $name." }
        $item=$Result[$name]
        if ($null -eq $item) { continue }
        if (!$delivered -or $item -isnot [Collections.IDictionary] -or
            $item['DeliveryMode'] -isnot [string] -or $item.DeliveryMode -cnotin $health.Keys -or
            $item['AudioHealth'] -isnot [string] -or $item.AudioHealth -cne $health[$item.DeliveryMode]) {
            throw "Inconsistent delivery mode or audio health for $name."
        }
        foreach ($key in 'PlaybackGeneration','RecoveryGeneration','MediaPolicyVersion') {
            $text=$item[$key]
            [uint64]$value=0
            if ($text -isnot [string] -or $text -cnotmatch '^(0|[1-9][0-9]*)\z' -or
                ![uint64]::TryParse($text,[ref]$value) -or
                ($key -ne 'RecoveryGeneration' -and !$value) -or
                ($key -eq 'RecoveryGeneration' -and !$Result.RecoveryUsed -and $value)) {
                throw "Invalid $name $key."
            }
        }
    }
    $a=$Result.CrowdDelivery
    $b=$Result.TeacherDelivery
    if ($null -ne $a -and $null -ne $b) {
        if ([uint64]$a.PlaybackGeneration -gt [uint64]$b.PlaybackGeneration) { $a,$b=$b,$a }
        if ($a.PlaybackGeneration -ceq $b.PlaybackGeneration -or
            [uint64]$a.RecoveryGeneration -gt [uint64]$b.RecoveryGeneration) {
            throw 'Contradictory delivery generations.'
        }
    }
}

function Read-CommittedResult($Path) {
    $line = [Text.UTF8Encoding]::new($false,$true).GetString([IO.File]::ReadAllBytes($Path))
    if ($line -cnotmatch '\A[^\r\n]+\r?\n\z') { throw 'Committed export requires one complete UTF-8 JSONL record.' }
    $row = $line | ConvertFrom-Json -AsHashtable
    if ($row -isnot [Collections.IDictionary]) { throw 'Committed export must be a JSON object.' }
    Assert-DeliveryFields $row
    $row
}

function Read-PlayResult($Run, $Actual, $PackageRoot, $PlayRoot) {
    if (!$PlayRoot -or $Run.PlaySessionId -cnotmatch '^[a-f0-9]{32}$') { throw 'Missing attributed play session.' }
    $folder = Get-ValidationPath (Join-Path $PlayRoot ("play-" + $Run.PlaySessionId))
    $session = Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $folder 'session.json')) | ConvertFrom-Json -AsHashtable
    $userDir = Join-Path $folder 'user'
    $receipt = $session.Receipt
    $program = Get-ValidationPath (Join-Path $PackageRoot 'Windows/UEgame/Binaries/Win64/UEgame.exe')
    if ($session.PlaySessionId -cne $Run.PlaySessionId -or $session.BuildId -cne $Actual.BuildId -or
        $session.PackageDigest -cne $Actual.PackageDigest -or $session.Status -cne 'Completed' -or
        !$receipt.ProcessId -or !$receipt.Exited -or !$receipt.Clean -or $receipt.Cancelled -or
        $receipt.TimedOut -or $receipt.Error -or $null -eq $receipt.ExitCode -or $receipt.ExitCode -ne 0 -or
        $receipt.Program -ine $program -or $receipt.Arguments -cnotcontains "-UserDir=$userDir") {
        throw 'Play session does not attest this candidate, process and isolated result directory.'
    }
    $rows = @($session.Exports | Where-Object { $_.RunId -ceq $Run.RunId -and $_.Sha256 -ceq $Run.CommittedResult.Sha256 })
    if ($rows.Count -ne 1) { throw 'Committed result was not exported by this play session.' }
    $relative = [string]$rows[0].Path
    if ([IO.Path]::IsPathRooted($relative) -or $relative.Contains(':') -or ($relative -split '[/\\]') -contains '..') {
        throw 'Invalid game export path.'
    }
    $file = Get-Item -LiteralPath (Get-ValidationPath (Join-Path $userDir $relative))
    if ($file.Directory.Name -cne 'Results' -or $file.Name -cne "$($Run.RunId).jsonl" -or
        (Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant() -cne $Run.CommittedResult.Sha256) {
        throw 'Captured game export differs from the supplied feedback reference.'
    }
}

function Import-ManualEvidence {
    param(
        [Parameter(Mandatory)] [string] $PackageRoot,
        [Parameter(Mandatory)] $PlannedPackage,
        [Parameter(Mandatory)] [string] $RecordsPath,
        [Parameter(Mandatory)] [string] $ImportDirectory,
        [string] $PreviousRecordsPath,
        [string] $PlayRoot
    )
    $actual = Get-PackageManifest $PackageRoot
    foreach ($field in 'BuildId','SourceIdentity','Configuration','Engine','PackageDigest') {
        if ($actual[$field] -cne $PlannedPackage[$field]) { throw "Package changed since planning: $field" }
    }
    $origin = Get-ValidationPath $RecordsPath
    $dest = Get-ValidationPath $ImportDirectory
    [void](New-Item -ItemType Directory -Path $dest -ErrorAction Stop)
    $copy = Join-Path $dest 'records.json'
    [IO.File]::Copy($origin,$copy,$false)
    $data = Get-Content -LiteralPath $copy -Raw | ConvertFrom-Json -AsHashtable
    if ($data.Observations -isnot [array] -or $data.Feedback -isnot [array]) {
        throw 'Manual records require arrays for observations and feedback.'
    }
    $traces = $data['PerformanceReports']
    if ($null -eq $traces) { $traces=@() }
    if ($traces -isnot [array]) { throw 'Performance reports must be an array.' }
    if ($PreviousRecordsPath) {
        $prior = Get-Content -Raw -LiteralPath (Get-ValidationPath $PreviousRecordsPath) | ConvertFrom-Json -AsHashtable
        foreach ($old in $prior['PerformanceReports']) {
            if (!@($traces | Where-Object { $_.Sha256 -ceq $old.Sha256 }).Count) {
                throw 'A previous performance trace was removed.'
            }
        }
        foreach ($section in 'Observations','Feedback') {
            $key = if ($section -ceq 'Observations') { 'ObservationId' } else { 'FeedbackId' }
            foreach ($old in $prior[$section]) {
                $same = @($data[$section] | Where-Object { $_[$key] -ceq $old[$key] })
                if ($same.Count -ne 1 -or !(Compare-RecordValue $old $same[0])) {
                    throw "A previous $section record was changed or removed. Append a distinct revision."
                }
            }
        }
    }
    if ($data.BuildId -cne $actual.BuildId -or $data.PackageDigest -cne $actual.PackageDigest) {
        throw 'Manual records refer to a different package.'
    }
    $root = Split-Path -Parent $origin
    $performance = [ordered]@{Status='NotRun';Reports=@()}
    if ($traces.Count) {
        Import-Module (Join-Path $PSScriptRoot 'ValidationPerformance.psm1')
        $seenTraces = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($trace in $traces) {
            if (!$seenTraces.Add($trace.Sha256)) { throw 'Duplicate performance trace.' }
            $tracePath = Read-ObservationAttachment $trace $root $dest
            $measure = Import-InputToPresentEvidence -Path $tracePath -ExpectedRunId $actual.BuildId -ExpectedPackageDigest $actual.PackageDigest
            $performance.Reports += [ordered]@{Path=$tracePath;Result=$measure}
        }
        $states = @($performance.Reports | ForEach-Object { $_.Result.Status })
        $performance.Status = if ($states -contains 'Failed') { 'Failed' } elseif ($states -contains 'Unverified') { 'Unverified' } else { 'Passed' }
    }
    $required = @('StandaloneStartup','OrdinaryControls','CookedContent','NormalVoice','FullSubtitles')
    $observations = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $results = [ordered]@{}
    foreach ($check in $required + 'PhysicalController') { $results[$check] = 'NotRun' }
    foreach ($row in $data.Observations) {
        if (!$observations.Add($row.ObservationId) -or $results.Keys -cnotcontains $row.Check -or
            $row.Status -cnotin 'Observed','Failed','NotObserved') { throw 'Duplicate or unknown observation.' }
        foreach ($field in 'ObservationId','Observer','ObservedAt','Method','Description') {
            if ([string]::IsNullOrWhiteSpace($row[$field])) { throw "Missing observation field: $field" }
        }
        if ($row.Status -ne 'NotObserved') {
            [void](Read-ObservationAttachment $row.Evidence $root $dest)
            if ($row.Check -ceq 'PhysicalController' -and $row.InputMode -cne 'PhysicalController') {
                throw 'Physical controller observation requires physical input.'
            }
            if ($row.Check -ceq 'NormalVoice' -and $row.Status -ceq 'Observed' -and
                ($row.DeliveryMode -cne 'VoiceAndText' -or $row.SoundHealth -cne 'Healthy')) {
                throw 'Normal voice observation requires healthy audible voice and text.'
            }
        }
        if ($row.Status -ceq 'Failed') { $results[$row.Check]='Failed' }
        if ($row.Status -ceq 'Observed' -and $results[$row.Check] -cne 'Failed') { $results[$row.Check]='Passed' }
    }
    $requiredSegments = @{
        Sword=@('NAR-0001','NAR-0005'); Magic=@('NAR-0002','NAR-0006')
        Mixed=@('NAR-0007','NAR-0003'); ChildDied=@()
    }
    $feedback = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
    $superseded = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($row in $data.Feedback) {
        foreach ($field in 'FeedbackId','Evaluator','Quote') {
            if ([string]::IsNullOrWhiteSpace($row[$field])) { throw "Missing feedback field: $field" }
        }
        if (!$feedback.TryAdd($row.FeedbackId,$row) -or !$row.Runs.Count -or $row.Source -cne 'PlayerFirstPerson' -or
            $row.CausalChain -cnotin 'Met','NotMet','Unknown' -or $row.ChoiceImpact -cnotin 'Met','NotMet','Unknown') {
            throw 'Invalid or duplicate feedback.'
        }
        if ($row.Supersedes) {
            if ($row.Supersedes -ceq $row.FeedbackId -or !$feedback.ContainsKey($row.Supersedes) -or
                $feedback[$row.Supersedes].Evaluator -cne $row.Evaluator -or
                !$superseded.Add($row.Supersedes)) { throw 'Ambiguous feedback revision.' }
        }
        foreach ($run in $row.Runs) {
            $exportPath = Read-ObservationAttachment $run.CommittedResult $root $dest
            $terminal = Read-CommittedResult $exportPath
            Read-PlayResult $run $actual $PackageRoot $PlayRoot
            foreach ($field in 'RunId','ResultId','CommitId') {
                if ([string]::IsNullOrWhiteSpace($run[$field]) -or $run[$field] -cne $terminal[$field]) {
                    throw "Committed result differs from the feedback $field."
                }
            }
            if ($run.ObservedOutcome -cnotin 'Sword','Magic','Mixed','ChildDied','Other','Unknown' -or
                $run.RecoveryUsed -cnotin 'Yes','No','Unknown' -or $run.TimingCompleteness -cnotin 'Complete','Incomplete','Unknown' -or
                $run.SeenRolledBackContent -cnotin 'Yes','No','Unknown' -or
                [string]::IsNullOrWhiteSpace($run.InputMode) -or $run.Segments -isnot [array] -or
                ($run.RecoveryUsed -ceq 'Yes' -and !$run.RecoverySource)) {
                throw 'Incomplete run context.'
            }
            if ($run.ObservedOutcome -cin 'Sword','Magic','Mixed','ChildDied' -and
                ($terminal.Outcome -cne $run.ObservedOutcome -or $terminal.Ending -cne $run.Ending)) {
                throw 'Observed category differs from the committed result.'
            }
            if ($run.ObservedOutcome -ceq 'ChildDied' -and
                ($run.SawChildDeath -isnot [bool] -or !$run.SawChildDeath -or $run.Ending -cne 'Normal')) {
                throw 'Fourth outcome requires the observed child death and corresponding ending.'
            }
            if ($run.ObservedOutcome -cin 'Sword','Magic','Mixed' -and $run.Ending -cne 'Normal') {
                throw 'Rescue comparison requires an observed normal ending.'
            }
            $segmentIds = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
            foreach ($segment in $run.Segments) {
                if ([string]::IsNullOrWhiteSpace($segment.SegmentId) -or !$segmentIds.Add($segment.SegmentId) -or
                    $segment.DeliveryMode -cnotin 'VoiceAndText','TextOnlyChosen','TextFallback','Unknown' -or
                    $segment.SoundHealth -cnotin 'Healthy','Failed','Unknown') { throw 'Invalid segment observation.' }
                # Bind by the actual ending and speaker, even if the player's
                # interpretation is unknown or the teacher was approached first.
                if ($terminal['SchemaVersion'] -eq 4) {
                    $branch=$terminal['LockedTeacherBranch']
                    $ids=$requiredSegments[$branch ?? '']
                    if (!$ids -or $segment.SegmentId -cnotin $ids) { continue }
                    $delivery=if ($segment.SegmentId -ceq $ids[0]) { $terminal.CrowdDelivery } else { $terminal.TeacherDelivery }
                    if ($null -eq $delivery) { continue }
                    # Playback completion cannot certify audibility. A listener
                    # may report a failed or unknown sound even for a completed voice.
                    if (($segment.DeliveryMode -cne 'Unknown' -and $segment.DeliveryMode -cne $delivery.DeliveryMode) -or
                        ($segment.SoundHealth -ceq 'Healthy' -and $delivery.DeliveryMode -cne 'VoiceAndText')) {
                        throw "Segment observation conflicts with the committed delivery for $($segment.SegmentId)."
                    }
                }
            }
        }
    }
    $active = @($feedback.Values | Where-Object { !$superseded.Contains($_.FeedbackId) })
    if (@($active | ForEach-Object { $_.Evaluator } | Sort-Object -CaseSensitive -Unique).Count -gt 1) {
        throw 'The four comparisons and both ratings must refer to one player.'
    }
    $outcomes = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
    $covered = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($entry in $active) {
        foreach ($run in $entry.Runs) {
            if ($outcomes.ContainsKey($run.RunId) -and $outcomes[$run.RunId] -cne $run.ObservedOutcome) {
                throw "Conflicting active outcomes for $($run.RunId)."
            }
            $outcomes[$run.RunId] = $run.ObservedOutcome
            $seen = @($run.Segments | Where-Object { $_.DeliveryMode -cne 'Unknown' } | ForEach-Object { $_.SegmentId })
            if ($requiredSegments.ContainsKey($run.ObservedOutcome) -and
                !@($requiredSegments[$run.ObservedOutcome] | Where-Object { $seen -cnotcontains $_ }).Count) {
                [void]$covered.Add($run.ObservedOutcome)
            }
        }
    }
    $ratings = @{}
    foreach ($criterion in 'CausalChain','ChoiceImpact') {
        $values = @($active | ForEach-Object { $_[$criterion] } | Sort-Object -Unique)
        $ratings[$criterion] = if ($values -contains 'NotMet') { 'NotMet' } elseif ($values.Count -eq 1) { $values[0] } else { 'Unknown' }
    }
    $missing = @('Sword','Magic','Mixed','ChildDied' | Where-Object { !$covered.Contains($_) })
    $experience = if (!$active.Count) { 'NotRun' } elseif ($ratings.Values -contains 'NotMet') { 'Failed' }
        elseif (!$missing.Count -and $ratings.Values -notcontains 'Unknown') { 'Passed' } else { 'Incomplete' }
    $package = if ($results.Values -contains 'Failed') { 'Failed' }
        elseif (!@($required | Where-Object { $results[$_] -cne 'Passed' }).Count) { 'Passed' }
        elseif (!$data.Observations.Count) { 'NotRun' } else { 'Incomplete' }
    [ordered]@{ BuildId=$actual.BuildId; PackageDigest=$actual.PackageDigest; PackageStatus=$package; Checks=$results
        InputToPresent=$performance; ExperienceStatus=$experience; MissingOutcomes=$missing; Ratings=$ratings; Records=$copy; FeedbackCount=$active.Count }
}

Export-ModuleMember -Function Get-PackageManifest, Import-ManualEvidence

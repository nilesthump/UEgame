#Requires -Version 7.2
# Synthetic fixtures exercise the importer only. They never enter a delivery plan.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationManualEvidence.psm1')
$root=Join-Path (Resolve-Path "$PSScriptRoot/../..") ('.build/manual-fixture-'+[guid]::NewGuid().ToString('N'))
$exe=Join-Path $root 'archive/Windows/UEgame/Binaries/Win64'
$pak=Join-Path $root 'archive/Windows/UEgame/Content/Paks'
[void](New-Item $exe,$pak -ItemType Directory)
[IO.File]::WriteAllText((Join-Path $exe 'UEgame.exe'),'fixture')
[IO.File]::WriteAllText((Join-Path $pak 'fixture.pak'),'fixture')
$archive=Join-Path $root archive
@{buildId='fixture';sourceCommit='fixture';configuration='Win64 Development';engine='5.6.1'} |
    ConvertTo-Json | Set-Content (Join-Path $archive 'BUILD-IDENTITY.json')
$build=Get-PackageManifest $archive
$checks=@('StandaloneStartup','OrdinaryControls','CookedContent','NormalVoice','FullSubtitles')
$attachment=Join-Path $root 'observation.txt'
[IO.File]::WriteAllText($attachment,'synthetic observation')
$observations=@(foreach ($item in $checks) {
    @{ObservationId=$item;Check=$item;Status='Observed';Observer='fixture';ObservedAt='2000-01-01T00:00:00Z';
        Method='fixture';Description='synthetic';DeliveryMode='VoiceAndText';SoundHealth='Healthy';InputMode='Keyboard';
        Evidence=@{Path='observation.txt';Sha256=(Get-FileHash $attachment).Hash.ToLowerInvariant()} }
})
$playId=[guid]::NewGuid().ToString('N')
$sessionDir=Join-Path $root "play-$playId"
$userDir=Join-Path $sessionDir 'user'
$resultDir=Join-Path $userDir 'Saved/Experiment/Results'
[void](New-Item -ItemType Directory -Path $resultDir -Force)
$segmentMap=@{Sword=@('NAR-0001','NAR-0005');Magic=@('NAR-0002','NAR-0006');Mixed=@('NAR-0007','NAR-0003');ChildDied=@('NAR-0004')}
$runs=@(foreach ($category in 'Sword','Magic','Mixed','ChildDied') {
    $terminal=@{RunId=$category;ResultId='result-'+$category;CommitId='commit-'+$category;Outcome=$category;Ending='Normal'}
    $name="$category.jsonl"
    $terminal | ConvertTo-Json -Compress | Set-Content (Join-Path $root $name)
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination (Join-Path $resultDir $name)
    @{RunId=$category;PlaySessionId=$playId;ResultId=$terminal.ResultId;CommitId=$terminal.CommitId;ObservedOutcome=$category;Ending='Normal';
        SawChildDeath=($category -eq 'ChildDied');InputMode='Keyboard';RecoveryUsed='No';RecoverySource=$null;
        SeenRolledBackContent='No';TimingCompleteness='Unknown';Segments=@(foreach ($id in $segmentMap[$category]) {
            @{SegmentId=$id;DeliveryMode='VoiceAndText';SoundHealth='Healthy'}
        });
        CommittedResult=@{Path=$name;Sha256=(Get-FileHash (Join-Path $root $name)).Hash.ToLowerInvariant()}}
})
$session=@{PlaySessionId=$playId;BuildId=$build.BuildId;PackageDigest=$build.PackageDigest;Status='Completed'
    Receipt=@{Program=Join-Path $exe 'UEgame.exe';Arguments=@("-UserDir=$userDir");Error=$null;Clean=$true
        ProcessId=123;Exited=$true;Cancelled=$false;TimedOut=$false;ExitCode=0}
    Exports=@(foreach ($run in $runs) {
        @{RunId=$run.RunId;Path="Saved/Experiment/Results/$($run.RunId).jsonl";Sha256=$run.CommittedResult.Sha256}
    })}
$session | ConvertTo-Json -Depth 8 | Set-Content (Join-Path $sessionDir 'session.json')
$seed=@{BuildId=$build.BuildId;PackageDigest=$build.PackageDigest;Observations=$observations;Feedback=@(
    @{FeedbackId='f1';Supersedes=$null;Source='PlayerFirstPerson';Evaluator='fixture';Quote='synthetic fixture';
        CausalChain='Met';ChoiceImpact='Met';Runs=$runs})} | ConvertTo-Json -Depth 10
$count=0
function Check($Name,$Edit,$Expected,$Prior=$null) {
    $doc=$seed | ConvertFrom-Json -AsHashtable
    & $Edit $doc
    $path=Join-Path $root "$Name.json"
    $doc | ConvertTo-Json -Depth 10 | Set-Content $path
    try {
        $result=Import-ManualEvidence $archive $build $path (Join-Path $root "out-$Name") $Prior -PlayRoot $root
    } catch { if ($Expected -ne 'Reject') { throw }; $script:count++; return }
    if ($Expected -eq 'Reject' -or "$($result.PackageStatus)/$($result.ExperienceStatus)" -cne $Expected) {
        throw "Unexpected status for $Name"
    }
    $script:count++
    return $result
}
$positive=Check complete {} 'Passed/Passed'
if ($positive.InputToPresent.Status -cne 'NotRun') { throw 'Missing latency trace was counted.' }
$trace=Check emptyTrace {param($d)
    $empty=Join-Path $root 'empty-trace.json'
    '{}' | Set-Content $empty
    $d['PerformanceReports']=@(@{Path='empty-trace.json';Sha256=(Get-FileHash $empty).Hash.ToLowerInvariant()})
} 'Passed/Passed'
if ($trace.InputToPresent.Status -cne 'Unverified') { throw 'Empty performance trace was counted.' }
Check wrongbuild {param($d) $d.BuildId='other'} Reject
$null=Check missing {param($d) $d.Observations=@();$d.Feedback=@()} 'NotRun/NotRun'
Check fallback {param($d) $d.Observations[3].DeliveryMode='TextFallback'} Reject
Check changedEvidence {param($d) $d.Feedback[0].Runs[1].CommittedResult.Sha256='0'*64} Reject
Check mismatchedOutcome {param($d) $d.Feedback[0].Runs[1].ObservedOutcome='Sword'} Reject
$null=Check missingCategory {param($d) $d.Feedback[0].Runs=@($d.Feedback[0].Runs[0])} 'Passed/Incomplete'
$null=Check missingSegments {param($d) $d.Feedback[0].Runs[0].Segments=@()} 'Passed/Incomplete'
$null=Check childDeathSeen {param($d) $d.Feedback[0].Runs[3].Segments=@()} 'Passed/Passed'
Check childDeathNotSeen {param($d) $d.Feedback[0].Runs[3].SawChildDeath=$false} Reject
$null=Check otherCategorySegments {param($d) $d.Feedback[0].Runs[0].Segments=$d.Feedback[0].Runs[1].Segments} 'Passed/Incomplete'
Check wrongExportPackage {param($d)
    $foreign=(Get-Content -Raw (Join-Path $root 'Magic.jsonl') | ConvertFrom-Json -AsHashtable)
    $foreign['FixtureSource']='another session'
    $path=Join-Path $root 'foreign.jsonl'
    $foreign | ConvertTo-Json -Compress | Set-Content $path
    $d.Feedback[0].Runs[1].CommittedResult=@{Path='foreign.jsonl';Sha256=(Get-FileHash $path).Hash.ToLowerInvariant()}
} Reject
Check wrongPlay {param($d) $d.Feedback[0].Runs[0].PlaySessionId='a'*32} Reject
$null=Check adverseRating {param($d) $d.Feedback[0].CausalChain='NotMet'} 'Passed/Failed'
Check conflictingEvaluator {param($d) $other=$d.Feedback[0] | ConvertTo-Json -Depth 12 | ConvertFrom-Json -AsHashtable;$other.FeedbackId='other';$other.Evaluator='different';$d.Feedback+=@($other)} Reject
$null=Check adverseWithPositive {param($d)
    $other=$d.Feedback[0] | ConvertTo-Json -Depth 12 | ConvertFrom-Json -AsHashtable
    $other.FeedbackId='also-notmet';$other.ChoiceImpact='NotMet';$d.Feedback+=@($other)
} 'Passed/Failed'
Check changedPrior {param($d) $d.Feedback[0].Quote='rewritten'} Reject (Join-Path $root 'out-complete/records.json')
$module=Get-Module ValidationManualEvidence
foreach ($bytes in @(
    ,([Text.Encoding]::UTF8.GetBytes("{`n`"RunId`":1`n}`n"))
    ,([Text.Encoding]::UTF8.GetBytes('{"RunId":1}'))
    ,([byte[]](123,34,120,34,58,34,255,34,125,10))
)) {
    $bad=Join-Path $root 'malformed.jsonl'
    [IO.File]::WriteAllBytes($bad,[byte[]]$bytes)
    $rejected=$false
    try { $null=& $module {param($p) Read-CommittedResult $p} $bad } catch { $rejected=$true }
    if (!$rejected) { throw 'Accepted malformed committed export' }
    $count++
}
"ManualEvidenceFixtures=$count Passed. FixtureRoot=$root"

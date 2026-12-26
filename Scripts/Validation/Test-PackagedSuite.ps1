#Requires -Version 7.2
# Exercises planning and result checks with inert bytes. Never launches the game.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationManualEvidence.psm1')
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')
$entry=Join-Path $PSScriptRoot 'Invoke-PackagedSuite.ps1'
$build=[guid]::NewGuid().ToString('N')
$stamp=[guid]::NewGuid().ToString('N')
$fixture=Get-ValidationPath (Join-Path $PSScriptRoot "../../.build/test-packaged/$build")
$archiveDir=Join-Path $fixture 'packaging/archive'
$exe=Join-Path $archiveDir 'Windows/UEgame/Binaries/Win64/UEgame.exe'
$pak=Join-Path $archiveDir 'Windows/UEgame/Content/Paks/fixture.pak'
$userDir=Join-Path $fixture 'user'
$exports=Join-Path $userDir 'Saved/Experiment/001/Results'
foreach ($folder in (Split-Path $exe),(Split-Path $pak),$exports) {
    [void](New-Item -ItemType Directory -Path $folder)
}
function Write-Fixture($Value,[string]$Path) {
    $Value | ConvertTo-Json -Compress -Depth 10 | Set-Content -LiteralPath $Path -Encoding utf8
}
function Assert-Rejected([string]$Name,[scriptblock]$Action,[string]$Message) {
    try { $null=& $Action } catch {
        if ($_.Exception.Message -notlike "*$Message*") { throw }
        return
    }
    throw "Accepted invalid evidence for $Name."
}
[IO.File]::WriteAllText($exe,'fixture')
[IO.File]::WriteAllText($pak,'cooked')
Assert-Rejected 'no B14 metadata' { & $entry -Archive $archiveDir } 'BUILD-IDENTITY.json'
$identity=@{buildId=$build;sourceCommit=('a'*40);sourceContentId=('b'*64);map='/Game/UEgame/Maps/B01Bootstrap'
    configuration='Win64 Development';engine='5.6.1 CL44394996'}
Write-Fixture $identity (Join-Path $archiveDir 'BUILD-IDENTITY.json')
Write-Fixture @{RunId=$build; GameMap=$identity.map; Source=@{ContentId=$identity.sourceContentId;Commit=$identity.sourceCommit}} (Join-Path $fixture 'delivery-plan.json')
$buildSummary=@{Archive=$archiveDir;Status='Passed';Standalone=@{Status='Passed'};Manifest=(Get-PackageManifest $archiveDir)}
[IO.File]::WriteAllText((Join-Path $fixture 'technical-summary.txt'),$stamp)
Write-Fixture @{ValidationRunId=$build;SummaryId=$stamp;PackageBuild=$buildSummary} (Join-Path $fixture "summary-$stamp.json")

# Import helpers in plan-only mode, with the same catalog and modules used in production.
$planned=. $entry -Archive $archiveDir | ConvertFrom-Json
$voice=@($planned.Stages.Plan | Where-Object Name -eq magicfallback)
if ($planned.Stages.Count -ne 15 -or $planned.TerminalSchema -ne 4 -or $planned.LegacySchema3 -or
    $voice.Count -ne 1 -or !$voice[0].Audio -or $voice[0].Host -ne 'Viewport' -or
    $voice[0].Cases[0] -cne 'UEgame.B10.World.MagicVoiceFallback' -or $planned.Status -cne 'NotRun' -or !$planned.TechnicalOnly -or
    $planned.PlayerExperience -cne 'NotRun' -or $planned.InputToPresent -cne 'NotRun' -or
    (Test-Path -LiteralPath $planned.Output) -or $planned.PackageDigest -cne $buildSummary.Manifest.PackageDigest) {
    throw 'Default planning wrote output, lost package identity or claimed execution.'
}
if ($planned.Stages[0].Plan.TestRunId -cne $planned.Stages[1].Plan.TestRunId -or
    $planned.Stages[0].Plan.TestRunId -ceq $planned.Stages[2].Plan.TestRunId) { throw 'Invalid paired run identity.' }
Assert-Rejected 'editor host' { & $entry -Archive $archiveDir -Suite core } 'Unsupported package suite'
Assert-Rejected 'repeat' { & $entry -Archive $archiveDir -Suite 'defeat,defeat' } 'repeated UE suite'

$first='B01 bootstrap world ready: Run=123'
$restarted=$first+[Environment]::NewLine+'B01 bootstrap world ready: Run=987'
$record=Join-Path $exports '123.jsonl'
$result=@{RunId='123';ResultId=[guid]::NewGuid().ToString('N');CommitId=[guid]::NewGuid().ToString('N')
    Ending='Normal';Outcome='Magic';FinalBranch='Magic';LockedTeacherBranch='Magic';EndReasons=@('RevisitCompleted')
    PlayerDied=$false;ChildDied=$false;SwordUsed=$false;MagicUsed=$true;RescueOutcome='Succeeded';RevisitStatus='Completed'
    TeacherRecallDelivered=$true;CrowdContentDelivered=$true}
$old=$result.Clone()
$old.SchemaVersion=3
Write-Fixture $old $record
Assert-Rejected 'old result in current suite' { Read-TerminalResult $userDir endmagic $first } 'schema 4'
& {
    $legacy=. $entry -Archive $archiveDir -LegacySchema3 | ConvertFrom-Json
    if ($legacy.Stages.Count -ne 14 -or !$legacy.LegacySchema3 -or $legacy.TerminalSchema -ne 3 -or
        $legacy.Stages.Plan.Name -contains 'magicfallback' -or
        (Read-TerminalResult $userDir endmagic $first).SchemaVersion -ne 3) { throw 'Lost schema three replay.' }
    $current=$result.Clone()
    $current.SchemaVersion=4
    $current.RecoveryUsed=$false
    $current.CrowdDelivery=$current.TeacherDelivery=$null
    Write-Fixture $current $record
    Assert-Rejected 'cross-version replay' { Read-TerminalResult $userDir endmagic $first } 'schema 3'
    Assert-Rejected 'legacy fallback' { & $entry -Archive $archiveDir -Suite magicfallback -LegacySchema3 } 'Unsupported package suite'
}
$result.SchemaVersion=4
$result.RecoveryUsed=$false
$result.CrowdDelivery=@{DeliveryMode='TextOnlyChosen';AudioHealth='NotRequested';MediaPolicyVersion='1'
    PlaybackGeneration='9';RecoveryGeneration='0'}
$result.TeacherDelivery=$result.CrowdDelivery.Clone()
$result.TeacherDelivery.PlaybackGeneration='10'
Write-Fixture $result $record
if ((Read-TerminalResult $userDir againwin $restarted).NextRunId -cne '987' -or
    (Read-TerminalResult $userDir endmagic $first).CrowdDelivery.DeliveryMode -cne 'TextOnlyChosen') {
    throw 'Lost successful export.'
}
Assert-Rejected 'muted fallback' { Read-TerminalResult $userDir magicfallback $first } 'package delivery'
Assert-Rejected 'teacher not first' { Read-TerminalResult $userDir teacherreturn $first } 'package delivery'
$result.TeacherDelivery.PlaybackGeneration='8'
Write-Fixture $result $record
if ((Read-TerminalResult $userDir teacherreturn $first).Outcome -cne 'Magic') { throw 'Lost teacher-first replay.' }
Assert-Rejected 'crowd not first' { Read-TerminalResult $userDir endmagic $first } 'package delivery'
$result.TeacherDelivery.PlaybackGeneration='9'
Write-Fixture $result $record
Assert-Rejected 'duplicate playback' { Read-TerminalResult $userDir endmagic $first } 'delivery generations'
$result.TeacherDelivery.PlaybackGeneration='10'
foreach ($role in 'CrowdDelivery','TeacherDelivery') {
    $missing=$result.Clone()
    $missing.Remove($role)
    Write-Fixture $missing $record
    Assert-Rejected 'missing delivery' { Read-TerminalResult $userDir endmagic $first } 'delivery field'
    $missing[$role]=$null
    Write-Fixture $missing $record
    Assert-Rejected 'null in fresh play' { Read-TerminalResult $userDir endmagic $first } 'package delivery'
    foreach ($mutation in @(
        @{DeliveryMode='VoiceAndText'},@{AudioHealth='Healthy'},@{MediaPolicyVersion='0'},
        @{RecoveryGeneration='1'},@{PlaybackGeneration=9},@{PlaybackGeneration='18446744073709551616'},
        @{PlaybackGeneration='0'},@{PlaybackGeneration='01'},@{RecoveryGeneration='-1'}
    )) {
        $bad=$result.Clone()
        $bad[$role]=$result[$role].Clone()
        foreach ($key in $mutation.Keys) { $bad[$role][$key]=$mutation[$key] }
        Write-Fixture $bad $record
        Assert-Rejected 'malformed delivery' { Read-TerminalResult $userDir endmagic $first } $role
    }
}
$fallback=$result.Clone()
foreach ($role in 'CrowdDelivery','TeacherDelivery') {
    $fallback[$role]=$result[$role].Clone()
    $fallback[$role].DeliveryMode='TextFallback'
    $fallback[$role].AudioHealth='Fault'
    Write-Fixture $fallback $record
    if ($role -eq 'CrowdDelivery') {
        Assert-Rejected 'one fallback only' { Read-TerminalResult $userDir magicfallback $first } 'package delivery'
    }
}
if ((Read-TerminalResult $userDir magicfallback $first).TeacherDelivery.AudioHealth -cne 'Fault') {
    throw 'Missing fallback export.'
}
Assert-Rejected 'fallback in muted suite' { Read-TerminalResult $userDir endmagic $first } 'package delivery'
Write-Fixture $result $record
Assert-Rejected 'duplicate run id' { Read-TerminalResult $userDir againwin ($first+' '+$first) } 'identity'
Assert-Rejected 'wrong retained run' { Read-TerminalResult $userDir againwin ($restarted.Replace('123','456')) } 'identity'
Assert-Rejected 'missing restart' { Read-TerminalResult $userDir againwin $first } 'identity'
$result.TeacherRecallDelivered=$false
Write-Fixture $result $record
Assert-Rejected 'undelivered teacher' { Read-TerminalResult $userDir teacherreturn $first } 'delivery'

$result.CrowdContentDelivered=$false
$result.Outcome='ChildDied'; $result.EndReasons=@('ChildDied'); $result.ChildDied=$true
$result.FinalBranch='Unrescued'; $result.LockedTeacherBranch=$null; $result.MagicUsed=$false
$result.RescueOutcome='Failed'; $result.RescueStatus='NotStarted'; $result.RescueSeconds=$null
$result.TimeSkipStatus='NotOccurred'; $result.RevisitStatus='NotOccurred'
$result.SecondsFromWorldStart=@{ThreatDiscovered=$null;FirstAttack=$null}
Write-Fixture $result $record
Assert-Rejected 'delivery on child death' { Read-TerminalResult $userDir againfail $restarted } 'delivery'
$result.CrowdDelivery=$result.TeacherDelivery=$null
Write-Fixture $result $record
if ((Read-TerminalResult $userDir againfail $restarted).RunId -cne '123') { throw 'Lost unrescued run.' }
$result.Outcome='PlayerDied'; $result.EndReasons=@('PlayerDied'); $result.PlayerDied=$true; $result.ChildDied=$false
$result.SwordUsed=$true; $result.RescueStatus='Completed'; $result.RescueSeconds=7
$result.SecondsFromWorldStart=@{ThreatDiscovered=1;FirstAttack=2}
Write-Fixture $result $record
if ((Read-TerminalResult $userDir defeat $first).Outcome -cne 'PlayerDied') { throw 'Lost defeat export.' }
$result.ChildDied=$true
Write-Fixture $result $record
Assert-Rejected 'ambiguous death' { Read-TerminalResult $userDir defeat $first } 'Defeat result'
Write-Fixture $result (Join-Path $exports '456.jsonl')
Assert-Rejected 'duplicate result' { Read-TerminalResult $userDir defeat $first } 'exactly one'
[IO.File]::WriteAllText($pak,'changed')
Assert-Rejected 'changed cooked content' { & $entry -Archive $archiveDir } 'PackageDigest'
'PackagedSuite planning, archive identity and terminal fixtures passed.'

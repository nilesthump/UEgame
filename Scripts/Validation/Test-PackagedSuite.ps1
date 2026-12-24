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
if ($planned.Stages.Count -ne 14 -or $planned.Status -cne 'NotRun' -or !$planned.TechnicalOnly -or
    $planned.PlayerExperience -cne 'NotRun' -or $planned.InputToPresent -cne 'NotRun' -or
    (Test-Path -LiteralPath $planned.Output) -or $planned.PackageDigest -cne $buildSummary.Manifest.PackageDigest) {
    throw 'Default planning wrote output, lost package identity or claimed execution.'
}
if ($planned.Stages[0].Plan.TestRunId -cne $planned.Stages[1].Plan.TestRunId -or
    $planned.Stages[0].Plan.TestRunId -ceq $planned.Stages[2].Plan.TestRunId) { throw 'Invalid paired run identity.' }
Assert-Rejected 'editor host' { & $entry -Archive $archiveDir -Suite core } 'Unsupported package suite'
Assert-Rejected 'repeat' { & $entry -Archive $archiveDir -Suite 'defeat,defeat' } 'repeated UE suite'
[IO.File]::WriteAllText($pak,'changed')
Assert-Rejected 'changed cooked content' { & $entry -Archive $archiveDir } 'PackageDigest'

$first='B01 bootstrap world ready: Run=123'
$restarted=$first+[Environment]::NewLine+'B01 bootstrap world ready: Run=987'
$record=Join-Path $exports '123.jsonl'
$result=@{RunId='123';ResultId=[guid]::NewGuid().ToString('N');CommitId=[guid]::NewGuid().ToString('N')
    Ending='Normal';Outcome='Magic';FinalBranch='Magic';LockedTeacherBranch='Magic';EndReasons=@('RevisitCompleted')
    PlayerDied=$false;ChildDied=$false;SwordUsed=$false;MagicUsed=$true;RescueOutcome='Succeeded';RevisitStatus='Completed'
    TeacherRecallDelivered=$true;CrowdContentDelivered=$true}
Write-Fixture $result $record
if ((Read-TerminalResult $userDir againwin $restarted).NextRunId -cne '987' -or
    (Read-TerminalResult $userDir teacherreturn $first).Outcome -cne 'Magic') { throw 'Lost successful export.' }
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
'PackagedSuite planning, archive identity and terminal fixtures passed.'

#Requires -Version 7.2
<#
.SYNOPSIS
Inspect a B14 RunFull archive, or run selected product cases on a private Win64 copy.
.EXAMPLE
./Scripts/Validation/Invoke-PackagedSuite.ps1 -Archive '<RunFull directory>/packaging/archive'
.EXAMPLE
./Scripts/Validation/Invoke-PackagedSuite.ps1 -Archive '<RunFull directory>/packaging/archive' -Suite againfail,againwin -Execute
.EXAMPLE
./Scripts/Validation/Invoke-PackagedSuite.ps1 -Archive '<archive>' -PresentationActions 'Switch,Move,Zoom' -ProbePixels -EngineRoot '<UE root>' -Execute
.NOTES
Presentation diagnostics run separately from the functional plan. Select one or more
actions with -PresentationActions. Each uses its own game, user directory and
process-scoped trace in a single verified package copy. A trace match is not a
latency verdict. -ProbePixels enables asynchronous 128x128 region readback.
-ProbeVSync requests vertical synchronization only in each test process. Inspect
the observed SyncInterval and AllowsTearing per input, not the request alone.
-ProbeNoFrameLag requests r.OneFrameThreadLag=0 in the isolated game only.
Check the game log for application of the override. Neither switch edits project settings.
The default prints a plan without launching processes or writing files.
The default includes magicfallback and requires schema 4 terminal exports.
Use -LegacySchema3 only to recheck a previous schema 3 package. This excludes
magicfallback and cannot attest delivery modes or current acceptance.
-Execute records technical evidence under .build/packaged. No manual results are imported.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [string[]]$Suite=@('ColdStart','EraRecovery','standby','soundmap','occluded','endmagic','endsword','endmixed',
        'againfail','againwin','defeat','teacherreturn'),
    [switch]$Execute,
    [switch]$LegacySchema3,
    [ValidateRange(30,3600)][int]$TimeoutSeconds=420,
    [string[]]$PresentationActions,
    [string]$EngineRoot,
    [switch]$ProbePixels,
    [switch]$ProbeVSync,
    [switch]$ProbeNoFrameLag
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if ($Execute -and !$IsWindows) { throw 'Running the Win64 game requires Windows.' }
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$modules=Join-Path $root 'Scripts/Validation'
Import-Module (Join-Path $modules 'ValidationEvidence.psm1')
$manual=Import-Module (Join-Path $modules 'ValidationManualEvidence.psm1') -PassThru
$native=Import-Module (Join-Path $modules 'ValidationUnrealEvidence.psm1') -PassThru
$delivery=Import-Module (Join-Path $modules 'ValidationDelivery.psm1') -PassThru
$map='/Game/UEgame/Maps/B01Bootstrap'
$binary='Windows/UEgame/Binaries/Win64/UEgame.exe'
$resultSchema=if ($LegacySchema3) { 3 } else { 4 }
$outcomes=@{occluded='ChildDied'; againfail='ChildDied'; defeat='PlayerDied'; againwin='Magic'
    teacherreturn='Magic'; endmagic='Magic'; endsword='Sword'; endmixed='Mixed'}
if (!$LegacySchema3) { $outcomes.magicfallback='Magic' }
$captures=@{}
if ($PSBoundParameters.ContainsKey('PresentationActions')) {
    if ($PSBoundParameters.ContainsKey('Suite') -or $LegacySchema3 -or !$PresentationActions) {
        throw 'Select presentation actions separately on a current package.'
    }
    Import-Module "$PSScriptRoot/../Performance/ViewCapture.psm1"
    if ($Execute) {
        if (!$EngineRoot) { throw 'EngineRoot is required for packaged presentation capture.' }
        $monitor=(Resolve-Path -LiteralPath (Join-Path $EngineRoot 'Engine/Binaries/ThirdParty/PresentMon/Win64/PresentMon-1.8.0-x64.exe')).Path
    }
    $plans=@(foreach ($value in ($PresentationActions -split ',')) {
        $name=$value.Trim()
        $capture=New-ViewCapturePlan $name -ProbePixels:$ProbePixels -InspectHost:$Execute
        $suiteName=$capture.Suite
        if ($captures.ContainsKey($suiteName)) {throw "Repeated presentation action $name."}
        $one=@(& $native { New-UnrealSuitePlan $args[0] @($args[1]) -ProbePixels:$args[2] } $root $suiteName ([bool]$ProbePixels))
        if ($one.Count -ne 1 -or $one[0].Host -ne 'Viewport' -or $one[0].Cases.Count -ne 1 -or
            $one[0].Cases[0] -cne $capture.NativeCase) {throw "Invalid native case for $name."}
        $captures[$suiteName]=$capture
        $one[0]
    })
} else {
    if ($ProbePixels -or $ProbeVSync -or $ProbeNoFrameLag -or $EngineRoot) {throw 'Capture options require explicit presentation actions.'}
    if (!$LegacySchema3 -and !$PSBoundParameters.ContainsKey('Suite')) { $Suite+='magicfallback' }
    $selected=@($Suite -split ',' | ForEach-Object { $_.Trim() })
    $allowed=@('ColdStart','EraRecovery','standby','soundmap') + $outcomes.Keys
    if ($selected | Where-Object { $_ -notin $allowed }) { throw 'Unsupported package suite.' }
    $plans=@(& $native { New-UnrealSuitePlan $args[0] $args[1] } $root $selected)
}
if (!$plans.Count) { throw 'No planned tests.' }

function Assert-SamePackage($Expected,$Actual) {
    foreach ($field in 'BuildId','SourceIdentity','Configuration','Engine','PackageDigest') {
        if ($Expected[$field] -cne $Actual[$field]) { throw "Package identity mismatch for $field." }
    }
}

function Read-ArchiveIdentity([string]$Path) {
    $pathToIdentity=Get-ValidationPath (Join-Path $Path 'BUILD-IDENTITY.json')
    $identity=Get-Content -Raw -LiteralPath $pathToIdentity | ConvertFrom-Json -AsHashtable
    $workspace=Get-ValidationPath (Join-Path $Path '../..')
    $buildId=Split-Path -Leaf $workspace
    if ($buildId -cnotmatch '^[0-9a-f]{32}$' -or $identity.buildId -cne $buildId -or
        $identity.configuration -cne 'Win64 Development' -or $identity.engine -cnotmatch '^5\.6\.1 CL[0-9]+$' -or
        $identity.map -cne $map -or $identity.sourceContentId -cnotmatch '^[0-9a-f]{64}$') {
        throw 'Expected a B14 Win64 Development 5.6.1 archive.'
    }
    $candidate=& $delivery { Read-DeliveryCandidate $args[0] $args[1] } $workspace $buildId
    $build=$candidate.PackageBuild
    $inputPlan=Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $workspace 'delivery-plan.json')) |
        ConvertFrom-Json -AsHashtable
    if ($build.Archive -ine $Path -or $build.Standalone.Status -cne 'Passed' -or $inputPlan.RunId -cne $buildId -or
        $inputPlan.GameMap -cne $map -or $inputPlan.Source.ContentId -cne $identity.sourceContentId -or
        $identity.sourceCommit -cne ($inputPlan.Source.Commit ?? $inputPlan.Source.ContentId)) {
        throw 'Archive does not match the successful B14 run and source plan.'
    }
    $actual=Get-PackageManifest $Path
    Assert-SamePackage $build.Manifest $actual
    $actual
}

function New-OwnedFolder([string]$Path) {
    $destination=Get-ValidationPath $Path
    [void](New-Item -ItemType Directory -Path $destination -ErrorAction Stop)
    $destination
}

function Save-Record($Object,[string]$Path) {
    $Object | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $Path -Encoding utf8
}

function Invoke-PackageProcess([string]$Folder,[string[]]$Launch,$Capture=$null) {
    # Discovery and execution can exit immediately after the final log line.
    # Keep synchronous logging for discovery and functional checks only.
    if ($Capture) {
        $trace=New-OwnedFolder (Join-Path $Folder 'capture')
        Save-Record $Capture (Join-Path $trace 'plan.json')
    }
    else { $Launch += '-FORCELOGFLUSH' }
    $attempt=Start-ValidationProcess -Program $program -ArgumentList $Launch -WorkingDirectory (Split-Path $program) -OutputDirectory $Folder -TimeoutSeconds $TimeoutSeconds
    $monitorAttempt=$null
    try {
        if ($Capture) {
            $worker=Get-ValidationProcessId $attempt
            $flags=@(Get-ViewMonitorArguments $worker $Capture.TraceId (Join-Path $trace 'frames.csv') $Capture.TraceSeconds)
            $monitorAttempt=Start-ValidationProcess $Capture.Monitor $flags $root $trace ($Capture.TraceSeconds+40)
        }
    } finally {
        try {
            $receipt=Wait-ValidationProcess $attempt
            Save-Record $receipt (Join-Path $Folder 'process.json')
        } finally {
            if ($monitorAttempt) {
                $record=Wait-ValidationProcess $monitorAttempt
                Save-Record $record (Join-Path $trace 'monitor.json')
            }
        }
    }
    & $native { Assert-UnrealProcess $args[0] } $receipt
    $receipt
}

function Assert-HostLog([string]$Log,[string]$Token) {
    if ($Log -cnotmatch 'LogRHI: Loading RHI module D3D12RHI' -or
        $Log -cnotmatch ('LogGlobalStatus: UEngine::LoadMap Load map complete ' + [regex]::Escape($map) + '\s') -or
        $Log -cnotmatch 'LogInit: Build Configuration: Development' -or $Log -cnotmatch 'LogInit: Engine Version: 5\.6\.1-' -or
        $Log -cnotmatch ('LogInit: Command Line:[^\r\n]*-ExperimentTestRun=' + [regex]::Escape($Token) + '\b')) {
        throw 'Missing default cooked map, D3D12, engine, configuration or run identity.'
    }
}

function Read-TerminalResult([string]$User,[string]$Name,[string]$Log) {
    if (!$outcomes.ContainsKey($Name)) { return $null }
    $results=Get-ValidationPath (Join-Path $User 'Saved/Experiment/001/Results')
    $files=@(Get-ChildItem -LiteralPath $results -File -Filter '*.jsonl' -Force)
    if ($files.Count -ne 1) { throw 'Expected exactly one committed JSONL export.' }
    $path=Get-ValidationPath $files[0].FullName
    $row=& $manual { Read-CommittedResult $args[0] } $path
    # A restart retains the OLD run's one export and establishes a different live run.
    $runs=@([regex]::Matches($Log,'B01 bootstrap world ready: Run=([1-9][0-9]*)\b') |
        ForEach-Object { $_.Groups[1].Value })
    $restart=$Name -in 'againfail','againwin'
    if ($runs.Count -ne (1+[int]$restart) -or ($restart -and $runs[0] -ceq $runs[1]) -or
        $row.RunId -isnot [string] -or $row.RunId -cne $runs[0] -or $row.RunId -cne $files[0].BaseName -or
        $row.Ending -cne 'Normal' -or $row.Outcome -cne $outcomes[$Name] -or
        $row.EndReasons -isnot [array] -or $row.EndReasons.Count -ne 1 -or
        [guid]::ParseExact($row.ResultId,'N') -eq [guid]::Empty -or [guid]::ParseExact($row.CommitId,'N') -eq [guid]::Empty) {
        throw 'Result identity or terminal outcome mismatch.'
    }
    foreach ($flag in 'PlayerDied','ChildDied','SwordUsed','MagicUsed','TeacherRecallDelivered','CrowdContentDelivered') {
        if ($row[$flag] -isnot [bool]) { throw "Missing or invalid result field $flag." }
    }
    if ($row.Outcome -in 'ChildDied','PlayerDied') {
        $defeat=$row.Outcome -ceq 'PlayerDied'
        $times=$row.SecondsFromWorldStart
        if ($row.PlayerDied -ne $defeat -or $row.ChildDied -eq $defeat -or $row.EndReasons[0] -cne $row.Outcome -or
            $row.FinalBranch -cne 'Unrescued' -or $row.RescueOutcome -cne 'Failed' -or $row.SwordUsed -ne $defeat -or
            $row.MagicUsed -or $row.TeacherRecallDelivered -or $row.CrowdContentDelivered -or
            $row.TimeSkipStatus -cne 'NotOccurred' -or $row.RevisitStatus -cne 'NotOccurred' -or
            $defeat -ne ($null -ne $times.ThreatDiscovered) -or $defeat -ne ($null -ne $times.FirstAttack) -or
            ($defeat -and ($row.RescueStatus -cne 'Completed' -or $row.RescueSeconds -le 0)) -or
            (!$defeat -and ($row.RescueStatus -cne 'NotStarted' -or $null -ne $row.RescueSeconds))) {
            throw 'Defeat result, combat timing or revisit mismatch.'
        }
    } elseif ($row.FinalBranch -cne $row.Outcome -or $row.LockedTeacherBranch -cne $row.Outcome -or
        $row.PlayerDied -or $row.ChildDied -or $row.RescueOutcome -cne 'Succeeded' -or $row.RevisitStatus -cne 'Completed' -or
        !$row.TeacherRecallDelivered -or !$row.CrowdContentDelivered -or $row.EndReasons[0] -cne 'RevisitCompleted' -or
        $row.SwordUsed -ne ($row.Outcome -ne 'Magic') -or $row.MagicUsed -ne ($row.Outcome -ne 'Sword')) {
        throw 'Unexpected revisit result or delivery.'
    }
    if ($row['SchemaVersion'] -ne $resultSchema) { throw "Expected committed result schema $resultSchema." }
    if (!$LegacySchema3 -and $row.Outcome -notin 'ChildDied','PlayerDied') {
        # Each technical run starts in a fresh directory. Both completed jobs
        # must be traceable, including replay after the optional teacher nudge.
        $mode=if ($Name -eq 'magicfallback') { 'TextFallback' } else { 'TextOnlyChosen' }
        $crowd=$row.CrowdDelivery
        $teacher=$row.TeacherDelivery
        if (!$crowd -or !$teacher -or $row.RecoveryUsed -or
            $teacher.DeliveryMode -cne $mode -or $crowd.DeliveryMode -cne $mode -or
            ([uint64]$teacher.PlaybackGeneration -lt [uint64]$crowd.PlaybackGeneration) -ne ($Name -eq 'teacherreturn')) {
            throw 'Unexpected package delivery mode, order or recovery.'
        }
    }
    [ordered]@{Path=$path; SchemaVersion=$row.SchemaVersion
        CrowdDelivery=$row['CrowdDelivery']; TeacherDelivery=$row['TeacherDelivery']
        RunId=$row.RunId; ResultId=$row.ResultId; CommitId=$row.CommitId; Outcome=$row.Outcome
        Branch=$row.FinalBranch; NextRunId=$(if ($restart) { $runs[1] })}
}

$source=Get-ValidationPath (Get-Item -LiteralPath $Archive -ErrorAction Stop).FullName
$id=[guid]::NewGuid().ToString('N')
$dir=Get-ValidationPath (Join-Path $root ".build/packaged/$id")
if ($dir.StartsWith($source.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $source -ieq $dir) {
    throw 'Evidence must be outside the input archive.'
}
$manifest=Read-ArchiveIdentity $source
$summary=[ordered]@{SchemaVersion=1; ValidationRunId=$id; Status='NotRun'; Reason='Plan only'; TechnicalOnly=$true; Archive=$source
    TerminalSchema=$resultSchema; LegacySchema3=[bool]$LegacySchema3
    BuildId=$manifest.BuildId; SourceIdentity=$manifest.SourceIdentity; PackageDigest=$manifest.PackageDigest
    Output=$dir; Discovery=$null; Stages=@(); OriginalVerified=$false; CopyVerified=$false
    PackageObservation='NotRun'; InputToPresent='NotRun'; PhysicalGamepad='NotRun'; Listening='NotRun'; PlayerExperience='NotRun'}
foreach ($run in $plans) {
    if ($run.Cases.Count -ne 1 -or $run.Host -eq 'Editor' -or $run.IsolatedPlayer -or $run.RescueGraybox) {
        throw "Unexpected suite host or filter for $($run.Name)."
    }
    $stage=[ordered]@{Plan=$run; Status='NotRun'; Reason='Pending discovery'; Directory=$null
        ProcessId=$null; WriterProcessId=$null; Marker=$null; Device=$null; Duration=$null; Export=$null}
    if ($captures.Count) {
        $tracePlan=$captures[$run.Name]
        $tracePlan.VSyncRequested=[bool]$ProbeVSync
        $tracePlan.NoFrameLagRequested=[bool]$ProbeNoFrameLag
        $tracePlan.TraceId=[guid]::NewGuid().ToString('N')
        $tracePlan.TestRunId=$run.TestRunId
        $tracePlan.BuildId=$manifest.BuildId
        $tracePlan.PackageDigest=$manifest.PackageDigest
        $tracePlan.SourceIdentity=$manifest.SourceIdentity
        $tracePlan.Startup='Fresh process and user directory after package inventory. OS and driver caches uncontrolled.'
        $tracePlan.Input='Simulated viewport events. Physical device-to-client delay unknown.'
        if ($Execute) {
            $tracePlan.Monitor=$monitor
            $tracePlan.Program=Get-ValidationPath (Join-Path $dir "copy/$binary")
        }
        $stage.Capture=$tracePlan
        $stage.Association='NotRun'
    }
    $summary.Stages+=$stage
}
if (!$Execute) {
    $summary | ConvertTo-Json -Depth 10
    return
}

Import-Module (Join-Path $modules 'ValidationProcessRunner.psm1')
$dir=New-OwnedFolder $dir
$copy=Join-Path $dir 'copy'
$summary.Reason=''
Save-Record $summary (Join-Path $dir 'plan.json')
try {
    # Execute the inner process in a private byte-for-byte copy. The launcher
    # would report its own PID, not the automation worker's PID.
    foreach ($name in $manifest.Files.Keys) {
        $from=Get-ValidationPath (Join-Path $source $name)
        $to=Get-ValidationPath (Join-Path $copy $name)
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
        [IO.File]::Copy($from,$to,$false)
    }
    [IO.File]::Copy((Join-Path $source 'BUILD-IDENTITY.json'),(Join-Path $copy 'BUILD-IDENTITY.json'),$false)
    Assert-SamePackage $manifest (Get-PackageManifest $copy)
    $program=Get-ValidationPath (Join-Path $copy $binary)
    $list=New-OwnedFolder (Join-Path $dir 'inventory')
    $user=New-OwnedFolder (Join-Path $list 'user')
    $inventory=Join-Path $list 'discovery.log'
    $process=Invoke-PackageProcess $list @('-dx12','-windowed','-ResX=1280','-ResY=720','-unattended','-nosplash','-NoSaveConfig',
        '-Multiprocess','-nop4',"-UserDir=$user","-ExperimentTestRun=$id","-abslog=$inventory",'-ExecCmds=Automation List;Quit','-TestExit=Automation Test Queue Empty')
    $log=Get-Content -Raw -LiteralPath $inventory
    Assert-HostLog $log $id
    $found=@([regex]::Matches($log,"(?m)LogAutomationCommandLine: Display:\s+'(UEgame\.[^'\r\n]+)'\s*$") | ForEach-Object { $_.Groups[1].Value })
    $summary.Discovery=[ordered]@{ProcessId=$process.ProcessId; Log=$inventory; Count=$found.Count; ProductCases=$found}
    if ($found.Count -and ($log -cnotmatch 'LogAutomationCommandLine: Display: Found [1-9][0-9]* Automation Tests' -or
        $log -cnotmatch 'LogAutomationCommandLine: Display: \*+ TEST COMPLETE\. EXIT CODE: 0 \*+')) {
        throw 'Incomplete automation discovery.'
    }
    $writers=@{}
    foreach ($item in $summary.Stages) {
        $run=$item.Plan
        $expected=@($plans | Where-Object TestRunId -eq $run.TestRunId | ForEach-Object { $_.Cases[0] })
        if (!$found.Count) { $item.Reason='No UEgame product inventory in the package'; continue }
        $absent=@($expected | Where-Object { $found -cnotcontains $_ })
        if ($absent.Count) { $item.Reason="Not discovered: $($absent -join ', ')"; continue }
        if ($run.Resume -and !$writers.ContainsKey($run.TestRunId)) { $item.Reason='No verified writer'; continue }
        try {
            foreach ($case in $expected) {
                if (@($found -ceq $case).Count -ne 1) { throw "Ambiguous discovery for $case." }
            }
            $folder=New-OwnedFolder (Join-Path $dir $run.CaseId)
            $item.Directory=$folder
            [IO.File]::Copy($inventory,(Join-Path $folder 'discovery.log'),$false)
            $plan=@{Kind='Native'; Project='unused.uproject'; NativeCase=('^'+$run.Cases[0]+'$')
                NativeRun=$run; TestRunId=$run.TestRunId; Directory=$folder}
            # Reuse the catalog's viewport/audio flags, shared pair user root,
            # exact test filter and report locations. Omit editor and map args.
            $options=@(& $native { Get-SuiteArguments $args[0] $false } $plan)
            if ($options[0] -cne $plan.Project -or $options[1] -cne $map -or $options[2] -cne '-game') {
                throw 'Unexpected catalog argument layout.'
            }
            $launch=@($options | Select-Object -Skip 3)
            if ($ProbeVSync) { $launch+='-vsync' }
            if ($ProbeNoFrameLag) { $launch+='-ini:Engine:[SystemSettings]:r.OneFrameThreadLag=0' }
            $user=Get-ValidationPath (Join-Path $dir "data-$($run.TestRunId)/user")
            if ($launch -cnotcontains "-UserDir=$user") { throw 'Unexpected worker user root.' }
            if (!$run.Resume) { [void](New-OwnedFolder $user) }
            else {
                $writer=$writers[$run.TestRunId]
                $item.WriterProcessId=$writer.ProcessId
                if ($writer.Marker -cne (& $native { Read-SuiteMarker $args[0] $args[1] $args[2] } $dir $run $writer.ProcessId)) {
                    throw 'Writer marker changed before resume.'
                }
            }
            $process=Invoke-PackageProcess $folder $launch $item['Capture']
            $item.ProcessId=$process.ProcessId
            $executionLog=Get-Content -Raw -LiteralPath (Join-Path $folder 'execution.log')
            Assert-HostLog $executionLog $run.TestRunId
            $device=& $native { Read-UnrealNativeReport $args[0] $args[1] } $plan $process.ProcessId
            $item.Device=$device
            $test=(Get-Content -Raw -LiteralPath (Join-Path $folder 'report/index.json') | ConvertFrom-Json).tests[0]
            if ($device.platform -cne 'Windows' -or $test.duration -le 0) { throw 'Invalid platform or test duration.' }
            $item.Duration=$test.duration
            if ($run.Restart) {
                $pidOfWriter=if ($run.Resume) { $writer.ProcessId } else { $process.ProcessId }
                $item.Marker=& $native { Read-SuiteMarker $args[0] $args[1] $args[2] } $dir $run $pidOfWriter
                if ($run.Resume) {
                    if ($process.ProcessId -eq $writer.ProcessId -or $writer.Marker -cne $item.Marker) {
                        throw 'Cold continuation must retain the original marker in another process.'
                    }
                } else { $writers[$run.TestRunId]=$item }
            }
            $item.Export=Read-TerminalResult $user $run.Name $executionLog
            if ($captures.Count) {
                $trace=Join-Path $folder 'capture'
                $record=Get-Content -Raw -LiteralPath (Join-Path $trace 'monitor.json') | ConvertFrom-Json
                $result=Complete-ViewCapture $item.Capture $id $dir $folder $trace $process $record $process.ProcessId
                $item.Association=$result.Status
                if ($item.Association -ne 'Matched') {throw 'Unmatched inputs remain in the trace summary.'}
            }
            $item.Status='Passed'
            $item.Reason=''
        } catch { $item.Status='Failed'; $item.Reason=$_.Exception.Message }
        Save-Record $summary (Join-Path $dir 'progress.json')
    }
    Assert-SamePackage $manifest (Get-PackageManifest $copy)
    $summary.CopyVerified=$true
    $states=@($summary.Stages | ForEach-Object { $_.Status })
    $summary.Status=if ($states -contains 'Failed') { 'Failed' } elseif ($states -contains 'NotRun') { 'NotRun' } else { 'Passed' }
    if ($summary.Status -eq 'NotRun') { $summary.Reason='At least one requested product test was not executed. See discovery and stage reasons.' }
} catch {
    $summary.Status='Failed'
    $summary.Reason=$_.Exception.Message
} finally {
    try {
        Assert-SamePackage $manifest (Get-PackageManifest $source)
        $summary.OriginalVerified=$true
    } catch {
        $summary.Status='Failed'
        $summary.Reason+=" $($_.Exception.Message)"
    }
    $result=Join-Path $dir 'summary.json'
    Save-Record $summary $result
    $bound=Get-Content -Raw -LiteralPath $result | ConvertFrom-Json
    @("# Win64 packaged suites · $($bound.Status)", '', "Build $($bound.BuildId)", $bound.Reason,
        "Expected terminal schema $($bound.TerminalSchema)."
        if ($bound.LegacySchema3) { 'Legacy archive replay only. No delivery metadata verified.' }
        'Technical checks only. No manual, latency, physical gamepad or listening verdict.', ''
        if ($captures.Count) { 'Presentation estimates and unmatched inputs are stored under each stage in capture/.', '' }
        foreach ($stage in $bound.Stages) {
            "- $($stage.Plan.Cases[0]) — $($stage.Status) $($stage.Reason)"
        }
    ) | Set-Content -LiteralPath (Join-Path $dir 'summary.md') -Encoding utf8
    $summary.Stages | ForEach-Object {
        [pscustomobject]@{Case=$_.Plan.Cases[0]; Status=$_.Status; ProcessId=$_.ProcessId; Writer=$_.WriterProcessId; Reason=$_.Reason}
    } | Format-Table -AutoSize -Wrap
    if ($LegacySchema3) { 'Legacy schema 3 replay only. No delivery metadata verified.' }
    if ($captures.Count) { 'Diagnostic association only. Inspect every estimate and gap. No latency verdict.' }
    "Status=$($summary.Status) $($summary.Reason)"
    "Report=$result"
}
if ($summary.Status -ne 'Passed') { exit 1 }

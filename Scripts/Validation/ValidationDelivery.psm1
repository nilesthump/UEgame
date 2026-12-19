#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')
Import-Module (Join-Path $PSScriptRoot 'ValidationUnrealEvidence.psm1')
Import-Module (Join-Path $PSScriptRoot 'ValidationManualEvidence.psm1')

# Build the selected source with the installed UAT directly. The package and its
# evidence live under the plan directory until a release owner chooses to publish.
function Invoke-PackageStage($Root, $EngineRoot, $Plan, $Directory) {
    $stage = [ordered]@{ Status='Failed'; Reason=''; Receipt=$null; Standalone=$null; Manifest=$null; Archive=$null }
    try {
        $uat = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/DotNET/AutomationTool/AutomationTool.exe')
        if (!(Test-Path -LiteralPath $uat -PathType Leaf)) { $stage.Status='Blocked'; throw 'UAT executable unavailable.' }
        $out = Get-ValidationPath (Join-Path $Directory 'packaging')
        [void](New-Item -ItemType Directory -Path $out)
        $archive = Join-Path $out 'archive'
        $project = Join-Path $Root 'UEgame.uproject'
        $mapName = $Plan.GameMap
        $before = Get-UnrealSourceIdentity $Root
        if (!(Compare-SourceInputs $before $Plan.Source)) { throw 'Package source differs from the selected source inputs.' }
        Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1')
        $parameters = @('BuildCookRun','-nop4','-utf8output','-unattended',"-project=$project",
            '-platform=Win64','-clientconfig=Development','-ubtargs=-MaxParallelActions=1','-build','-cook',"-map=$mapName",
            '-stage','-pak','-iostore','-archive',"-archivedirectory=$archive")
        $attempt = Start-ValidationProcess $uat $parameters $Root $out 7200
        $receipt = Wait-ValidationProcess $attempt
        $stage.Receipt = $receipt
        if ($receipt.Error -or $receipt.Cancelled -or $receipt.TimedOut -or !$receipt.Exited -or
            !$receipt.Clean -or $receipt.ExitCode -ne 0) { throw 'UAT did not complete successfully.' }
        $log = Get-Content -Raw -LiteralPath $receipt.StdOut
        if ($log -notmatch 'BUILD SUCCESSFUL' -or $log -notmatch 'AutomationTool exiting with ExitCode=0') {
            throw 'Missing successful UAT build and archive evidence.'
        }
        if (!(Compare-SourceInputs (Get-UnrealSourceIdentity $Root) $Plan.Source)) { throw 'Source changed during UAT.' }
        $build = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine/Build/Build.version') -Raw | ConvertFrom-Json
        $engine = "$($build.MajorVersion).$($build.MinorVersion).$($build.PatchVersion)"
        if ($engine -cne '5.6.1') { throw "Unexpected engine $engine" }
        $sourceIdentity = if ($Plan.Source.Commit) { $Plan.Source.Commit } else { $Plan.Source.ContentId }
        [ordered]@{buildId=$Plan.RunId;sourceCommit=$sourceIdentity;sourceContentId=$Plan.Source.ContentId;configuration='Win64 Development';
            engine="$engine CL$($build.Changelist)";map=$mapName;buildLog=$receipt.StdOut} |
            ConvertTo-Json | Set-Content -LiteralPath (Join-Path $archive 'BUILD-IDENTITY.json')
        $stage.Manifest = Get-PackageManifest $archive
        $stage.Archive = $archive
        $stage.Standalone = Test-CookedPackageStartup $archive $mapName $out
        if ($stage.Standalone.Status -cne 'Passed') { throw $stage.Standalone.Reason }
        if ((Get-PackageManifest $archive).PackageDigest -cne $stage.Manifest.PackageDigest) { throw 'Standalone startup changed package content.' }
        $stage.Status = 'Passed'
        $stage.Reason = 'Verified UAT build, cook, archive identity and standalone map startup.'
    } catch { $stage.Reason=$_.Exception.Message }
    $stage
}

function Test-CookedPackageStartup($Archive, $Map, $Output) {
    $result = [ordered]@{Status='Failed'; Reason=''; Receipt=$null; Log=$null}
    try {
        $dir = Get-ValidationPath (Join-Path $Output 'startup')
        [void](New-Item -ItemType Directory -Path $dir)
        $userDir = Join-Path $dir 'user'
        [void](New-Item -ItemType Directory -Path $userDir)
        $program = Get-ValidationPath (Join-Path $Archive 'Windows/UEgame/Binaries/Win64/UEgame.exe')
        $result.Log = Join-Path $dir 'startup.log'
        $argsList = @('-windowed','-dx12','-unattended','-nosplash','-ExecCmds=quit',"-abslog=$($result.Log)","-UserDir=$userDir")
        Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1')
        $receipt = Wait-ValidationProcess (Start-ValidationProcess $program $argsList (Split-Path $program) $dir 300)
        $result.Receipt = $receipt
        if ($receipt.Error -or $receipt.Cancelled -or $receipt.TimedOut -or !$receipt.Exited -or !$receipt.Clean -or
            $null -eq $receipt.ExitCode -or $receipt.ExitCode -ne 0) { throw 'Standalone package did not exit cleanly.' }
        $log = Get-Content -Raw -LiteralPath $result.Log
        if ($log -cnotmatch 'LogRHI: Loading RHI module D3D12RHI' -or
            $log -cnotmatch ('LogGlobalStatus: UEngine::LoadMap Load map complete ' + [regex]::Escape($Map) + '\s')) {
            throw 'Standalone executable did not complete loading the expected default map with D3D12.'
        }
        $result.Status='Passed'
        $result.Reason='The archived game started and loaded the cooked default map.'
    } catch { $result.Reason=$_.Exception.Message }
    $result
}

function Compare-SourceInputs($A,$B) {
    if ($A.Inputs.Count -ne $B.Inputs.Count) { return $false }
    foreach ($name in $A.Inputs.Keys) {
        if ($A.Inputs[$name] -cne $B.Inputs[$name]) { return $false }
    }
    return $true
}

function Write-FullSummary($Directory, $RunId, $Linux, $Unreal, $Package, $Manual) {
    $packageStatus = if ($Manual) { $Manual.PackageStatus } else { 'NotRun' }
    $experience = if ($Manual) { $Manual.ExperienceStatus } else { 'NotRun' }
    $performance = if ($Manual -and $Manual.Contains('InputToPresent')) { $Manual.InputToPresent.Status } else { 'NotRun' }
    $importStatus = if ($Manual -and $Manual.Contains('ImportStatus')) { $Manual.ImportStatus } elseif ($Manual) { 'Accepted' } else { 'NotRun' }
    $stages = @($Linux.Status, $Unreal.Status, $Package.Status, $packageStatus, $performance)
    $technical = if ($stages -contains 'Failed') { 'Failed' }
        elseif ($stages -contains 'Blocked') { 'Blocked' }
        elseif (@($stages | Where-Object { $_ -cne 'Passed' }).Count) { 'Incomplete' } else { 'Passed' }
    $record = [ordered]@{ SchemaVersion=1; SummaryId=[guid]::NewGuid().ToString('N'); ValidationRunId=$RunId
        LinuxCore=$Linux; UEWorld=$Unreal; PackageBuild=$Package; ManualResults=$Manual
        ManualImport=$importStatus; PackageObservation=$packageStatus; InputToPresent=$performance; PlayerExperience=$experience; TechnicalGate=$technical
        DeliveryReadiness=if ($technical -eq 'Passed' -and $experience -eq 'Passed') { 'SelectedPlanPassed' }
            elseif ($technical -eq 'Passed') { 'AwaitingPlayerExperience' } else { 'Incomplete' } }
    $base = Join-Path $Directory ("summary-" + $record.SummaryId)
    $record | ConvertTo-Json -Depth 20 | Set-Content -LiteralPath "$base.json"
    $bound = Get-Content -Raw -LiteralPath "$base.json" | ConvertFrom-Json
    @("# Validation $RunId",'',"Linux core — $($bound.LinuxCore.Status): $($bound.LinuxCore.Reason)",
        "UE host — $($bound.UEWorld.Status): $($bound.UEWorld.Reason)",
        "Package build — $($bound.PackageBuild.Status): $($bound.PackageBuild.Reason)",
        "Manual import — $($bound.ManualImport)","Package observations — $($bound.PackageObservation)","Input to displayed feedback — $($bound.InputToPresent)","Player experience — $($bound.PlayerExperience)",
        "Technical gate — $($bound.TechnicalGate)","Selected plan — $($bound.DeliveryReadiness)") |
        Set-Content -LiteralPath "$base.md"
    $bound
}

function Assert-DeliveryWorldCases([string[]] $Cases) {
    $ids = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($id in $Cases) {
        if ($id -cnotmatch '^B\d\d\.[A-Za-z0-9.]+$' -or !$ids.Add($id)) { throw "Invalid or duplicate UE case: $id" }
    }
    if (!@($ids | Where-Object { $_ -cne 'B12.Checkpoint.ProcessRestart' }).Count) {
        throw 'At least one D3D12 world case is required.'
    }
}

function Invoke-FullValidation {
    [CmdletBinding()]
    param([string] $Root, [string] $CasePlan, [string[]] $WorldCases, [string] $EngineRoot,
        [ValidateSet('/Game/UEgame/Maps/B01Bootstrap')][string] $GameMap, [switch] $RequestOnly)
    Import-Module (Join-Path $PSScriptRoot 'ValidationOrchestrator.psm1')
    $coreCases = @(Get-Content -Raw -LiteralPath $CasePlan | ConvertFrom-Json)
    Assert-DeliveryWorldCases $WorldCases
    $runId = New-ValidationPlan $Root $coreCases
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$runId")
    $plan = [ordered]@{RunId=$runId;CoreCases=$coreCases;WorldCases=$WorldCases;GameMap=$GameMap
        EngineRoot=$EngineRoot;Source=Get-UnrealSourceIdentity $Root}
    $plan | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $dir 'delivery-plan.json')
    $mode = if ($RequestOnly) { 'RequestLinux' } else { 'RunLinux' }
    $linux = (Invoke-ValidationStage $Root $runId $mode).LinuxCore
    Complete-DeliveryStages $Root $dir $plan $linux
}

function Resume-DeliveryWithLinux([string] $Root, [ValidatePattern('^[a-f0-9]{32}$')][string] $RunId, [string] $Bundle) {
    Import-Module (Join-Path $PSScriptRoot 'ValidationOrchestrator.psm1')
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$RunId")
    $plan = Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $dir 'delivery-plan.json')) | ConvertFrom-Json -AsHashtable
    $request = Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $dir 'request.json')) | ConvertFrom-Json -AsHashtable
    if ($plan.RunId -cne $RunId -or $request.RunId -cne $RunId -or $plan.CoreCases.Count -ne $request.ExpectedCaseId.Count -or
        (Compare-Object $plan.CoreCases $request.ExpectedCaseId -CaseSensitive) -or $plan.GameMap -cne '/Game/UEgame/Maps/B01Bootstrap') {
        throw 'Imported Linux bundle requires the original full validation plan.'
    }
    $linux = (Invoke-ValidationStage $Root $RunId ImportLinux $Bundle).LinuxCore
    Complete-DeliveryStages $Root $dir $plan $linux
}

function Complete-DeliveryStages($Root, $dir, $plan, $linux) {
    $runId = $plan.RunId
    $EngineRoot = $plan.EngineRoot
    $coreCases = $plan.CoreCases
    $WorldCases = $plan.WorldCases
    Assert-DeliveryWorldCases $WorldCases
    $ue = [ordered]@{ Status='NotRun'; Reason='Requires a passed Linux stage.'; Cases=@() }
    $package = [ordered]@{ Status='NotRun'; Reason='Requires passed UE stages.'; Archive=$null; Manifest=$null }
    if ($linux.Status -ceq 'Passed') {
        try {
            if (!(Compare-SourceInputs (Get-UnrealSourceIdentity $Root) $plan.Source)) { throw 'Source changed after planning.' }
            $stage = Invoke-UnrealValidationStage $Root $runId $dir $EngineRoot 'B14.SharedCore' Core -CoreCases $coreCases
            $ue.Cases += $stage
            if ($stage.Status -cne 'Passed') { $ue.Status=$stage.Status; throw $stage.Reason }
            foreach ($case in $WorldCases) {
                $stage = if ($case -ceq 'B12.Checkpoint.ProcessRestart') {
                    Invoke-CheckpointRestartStage $Root $runId $EngineRoot
                } else {
                    Invoke-UnrealValidationStage $Root $runId $dir $EngineRoot $case World
                }
                $ue.Cases += $stage
                if ($stage.Status -cne 'Passed') { $ue.Status=$stage.Status; throw $stage.Reason }
            }
            if (!(Compare-SourceInputs (Get-UnrealSourceIdentity $Root) $plan.Source)) { throw 'Source changed during UE validation.' }
            $ue.Status='Passed'
            $restartCount = @($WorldCases | Where-Object { $_ -ceq 'B12.Checkpoint.ProcessRestart' }).Count
            $ue.Reason="Verified $($coreCases.Count) core, $($WorldCases.Count - $restartCount) D3D12 world and $restartCount cross-process checkpoint cases on the UE host."
        } catch {
            if ($ue.Status -ne 'Blocked') { $ue.Status='Failed' }
            $ue.Reason=$_.Exception.Message
        }
    }
    if ($ue.Status -ceq 'Passed') { $package=Invoke-PackageStage $Root $EngineRoot $plan $dir }
    $summary = Write-FullSummary $dir $runId $linux $ue $package $null
    [IO.File]::WriteAllText((Join-Path $dir 'technical-summary.txt'), $summary.SummaryId)
    $summary
}

function Read-DeliveryCandidate($dir, $RunId) {
    $id = Get-Content -LiteralPath (Join-Path $dir 'technical-summary.txt') -Raw
    if ($id -cnotmatch '^[0-9a-f]{32}$') { throw 'Invalid technical summary ID.' }
    $base = Get-Content -LiteralPath (Join-Path $dir "summary-$id.json") -Raw | ConvertFrom-Json -AsHashtable
    if ($base.ValidationRunId -cne $RunId -or $base.SummaryId -cne $id -or $base.PackageBuild.Status -cne 'Passed') {
        throw 'An attributed package from this run is required.'
    }
    $base
}

function Invoke-CandidatePlay([string] $Root, [ValidatePattern('^[a-f0-9]{32}$')][string] $RunId) {
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$RunId")
    $base = Read-DeliveryCandidate $dir $RunId
    $package = $base.PackageBuild
    $actual = Get-PackageManifest $package.Archive
    if ($actual.BuildId -cne $package.Manifest.BuildId -or $actual.PackageDigest -cne $package.Manifest.PackageDigest) {
        throw 'Candidate package differs from the validated archive.'
    }
    $playId = [guid]::NewGuid().ToString('N')
    $folder = Join-Path $dir "play-$playId"
    [void](New-Item -ItemType Directory -Path $folder)
    $userDir = Join-Path $folder 'user'
    [void](New-Item -ItemType Directory -Path $userDir)
    $program = Get-ValidationPath (Join-Path $package.Archive 'Windows/UEgame/Binaries/Win64/UEgame.exe')
    $session = [ordered]@{PlaySessionId=$playId;ValidationRunId=$RunId;BuildId=$actual.BuildId
        PackageDigest=$actual.PackageDigest;Status='Failed';Reason='';Receipt=$null;Exports=@()}
    try {
        Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1')
        $session.Receipt = Wait-ValidationProcess (Start-ValidationProcess $program @("-UserDir=$userDir") (Split-Path $program) $folder 86400)
        $receipt = $session.Receipt
        if ($receipt.Error -or $receipt.Cancelled -or $receipt.TimedOut -or !$receipt.Exited -or
            !$receipt.Clean -or $null -eq $receipt.ExitCode -or $receipt.ExitCode -ne 0) { throw 'Game process did not exit cleanly.' }
        $after = Get-PackageManifest $package.Archive
        if ($after.BuildId -cne $actual.BuildId -or $after.PackageDigest -cne $actual.PackageDigest) { throw 'Package changed during play.' }
        foreach ($file in Get-ChildItem -LiteralPath $userDir -Recurse -File -Filter '*.jsonl') {
            if ($file.Directory.Name -cne 'Results') { continue }
            $path = Get-ValidationPath $file.FullName
            $session.Exports += [ordered]@{RunId=$file.BaseName;Path=[IO.Path]::GetRelativePath($userDir,$path)
                Sha256=(Get-FileHash -LiteralPath $path).Hash.ToLowerInvariant()}
        }
        $session.Status='Completed'
    } catch { $session.Reason=$_.Exception.Message }
    $session | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $folder 'session.json')
    $session
}

function Import-FullManualStage([string] $Root,[ValidatePattern('^[a-f0-9]{32}$')][string] $RunId,[string] $RecordsPath) {
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$RunId")
    $base = Read-DeliveryCandidate $dir $RunId
    $lock = [IO.File]::Open((Join-Path $dir 'manual-import.lock'),'OpenOrCreate','ReadWrite','None')
    try {
        $cursor = Join-Path $dir 'manual-records.txt'
        $prior = if (Test-Path -LiteralPath $cursor) { Get-Content -LiteralPath $cursor -Raw }
        $attempt = Join-Path $dir ('manual-' + [guid]::NewGuid().ToString('N'))
        try {
            $manual = Import-ManualEvidence $base.PackageBuild.Archive $base.PackageBuild.Manifest $RecordsPath $attempt $prior -PlayRoot $dir
        } catch {
            $manual = [ordered]@{ImportStatus='Failed';PackageStatus='Unverified';ExperienceStatus='Unverified';
                Reason=$_.Exception.Message;PriorAcceptedRecords=$prior;Attempt=$attempt}
        }
        $record = Write-FullSummary $dir $RunId $base.LinuxCore $base.UEWorld $base.PackageBuild $manual
        if ($manual.Contains('Records')) {
            $tmp = Join-Path $attempt 'cursor.tmp'
            [IO.File]::WriteAllText($tmp,$manual.Records)
            [IO.File]::Move($tmp,$cursor,$true)
        }
        $record
    } finally { $lock.Dispose() }
}

Export-ModuleMember -Function Invoke-FullValidation, Resume-DeliveryWithLinux, Import-FullManualStage, Invoke-CandidatePlay

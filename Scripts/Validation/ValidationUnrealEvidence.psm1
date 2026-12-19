#Requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1')

function Get-UnrealSourceIdentity($Root) {
    $Root = Get-ValidationPath $Root
    $paths = @('UEgame.uproject','spec/contracts/narrative/TEXT.csv')
    foreach ($folder in 'Source','Config','Content','Tests/Shared','Assets','Plugins') {
        $source = Get-ValidationPath (Join-Path $Root $folder)
        if (!(Test-Path -LiteralPath $source -PathType Container)) { continue }
        $files = if ($folder -eq 'Assets') {
            foreach ($item in Get-ChildItem -LiteralPath $source -Force) {
                if (!$item.PSIsContainer) { $item; continue }
                if ($item.Name -notin 'Incoming','Generated') {
                    Get-ChildItem -LiteralPath $item.FullName -Recurse -File -Force
                }
            }
        } else { Get-ChildItem -LiteralPath $source -Recurse -File -Force }
        foreach ($file in $files) {
            $paths += [IO.Path]::GetRelativePath($Root,$file.FullName).Replace('\','/')
        }
    }
    $inputs = [ordered]@{}
    foreach ($path in ($paths | Sort-Object -CaseSensitive -Unique)) {
        $inputs[$path] = (Get-FileHash -LiteralPath (Get-ValidationPath (Join-Path $Root $path))).Hash
    }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($inputs | ConvertTo-Json -Compress))
    $contentId = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
    $commit = $null
    if ((Test-Path -LiteralPath (Join-Path $Root '.git')) -and (Get-Command git -ErrorAction SilentlyContinue)) {
        $commit = & git -C $Root rev-parse HEAD
        if ($LASTEXITCODE -ne 0 -or $commit -cnotmatch '^[0-9a-f]{40,64}$') { throw 'Invalid Git build identity.' }
    }
    $origin = Join-Path $Root '.build/source-origin.json'
    if (!$commit -and (Test-Path -LiteralPath $origin)) {
        $record = Get-Content -Raw -LiteralPath (Get-ValidationPath $origin) | ConvertFrom-Json -AsHashtable
        if ($record.ContentId -cne $contentId -or $record.Commit -cnotmatch '^[0-9a-f]{40,64}$') { throw 'Source snapshot differs from its recorded origin.' }
        $commit = $record.Commit
    }
    [ordered]@{ Commit=$commit; ContentId=$contentId; Inputs=$inputs }
}

function Test-UnrealCompileInputs($Root) {
    $response = Join-Path $Root 'Intermediate/Build/Win64/x64/UnrealEditor/Development/UEgame/ExperimentWorldScenarioTest.cpp.obj.rsp'
    if (!(Test-Path -LiteralPath $response -PathType Leaf)) { return $false }
    $options = Get-Content -Raw -LiteralPath $response
    $shared = Join-Path (Split-Path -Parent $response) 'UEgame.Shared.rsp'
    if (@($options -split '\r?\n') -contains ('@"' + $shared.Replace('\','/') + '"') -and (Test-Path -LiteralPath $shared -PathType Leaf)) {
        $options += Get-Content -Raw -LiteralPath $shared
    }
    return $options -match '[\\/]MSVC[\\/]14\.38\.\d+[\\/]' -and
        $options -match '[\\/]10\.0\.22621\.0[\\/]'
}

function Assert-UnrealProcess($Receipt) {
    if (!$Receipt.ProcessId -or !$Receipt.AttemptId -or $null -eq $Receipt.ExitCode -or
        $Receipt.Cancelled -or $Receipt.TimedOut -or !$Receipt.Exited -or !$Receipt.Clean -or
        $Receipt.ExitCode -ne 0 -or $Receipt.Error) { throw 'Unsuccessful or incomplete process receipt.' }
}

function Read-UnrealStageEvidence {
    [CmdletBinding()]
    param([Parameter(Mandatory)] $Plan, [Parameter(Mandatory)] $Receipts)
    foreach ($name in 'Build','Discovery','Execution') { Assert-UnrealProcess $Receipts[$name] }
    $build = $Receipts.Build
    $discovery = $Receipts.Discovery
    $execution = $Receipts.Execution
    $dir = Get-ValidationPath $Plan.Directory
    $nativeName = $Plan.NativeCase
    $discoveryPath = Join-Path $dir 'discovery.log'
    $executionPath = Join-Path $dir 'execution.log'
    $reportDir = Join-Path $dir 'report'
    if ($build.AttemptId -eq $discovery.AttemptId -or $build.AttemptId -eq $execution.AttemptId -or
        $execution.AttemptId -eq $discovery.AttemptId -or $execution.Program -ine $Plan.HostPath -or
        $discovery.Program -ine $Plan.HostPath -or $build.Program -ine $Plan.BuildProgram -or
        $build.Arguments -cnotcontains "-Project=$($Plan.Project)" -or
        $build.Arguments -cnotcontains "-Log=$(Join-Path $dir 'build.log')" -or
        $execution.Arguments -cnotcontains "-abslog=$executionPath" -or
        $execution.Arguments -cnotcontains "-ReportExportPath=$reportDir" -or
        $discovery.Arguments -cnotcontains "-abslog=$discoveryPath" -or
        $discovery.Arguments -cnotcontains "-ExperimentTestRun=$($Plan.TestRunId)" -or
        $discovery.Arguments -cnotcontains $Plan.Project -or $execution.Arguments -cnotcontains $Plan.Project -or
        $discovery.Arguments -cnotcontains '-ExecCmds=Automation List;Quit' -or
        $execution.Arguments -cnotcontains "-ExecCmds=Automation RunTests $nativeName;Quit" -or
        $execution.Arguments -cnotcontains "-ExperimentTestRun=$($Plan.TestRunId)") { throw 'UE process identity mismatch.' }
    if ($Plan.Kind -eq 'World' -and
        $execution.Arguments -cnotcontains "-ExperimentTestRequest=$(Join-Path $dir 'scenario.ini')") {
        throw 'World process did not use the planned scenario request.'
    }
    $root = Split-Path -Parent $Plan.Project
    $required = @($Plan.HostPath,(Join-Path $root 'Binaries/Win64/UEgameEditor.target'),
        (Join-Path $root 'Binaries/Win64/UnrealEditor-UEgame.dll'))
    if ($Plan.Artifacts.Count -ne $required.Count) { throw 'Incomplete bound build inventory.' }
    foreach ($asset in $required) {
        if ((Get-FileHash -LiteralPath $asset).Hash -cne $Plan.Artifacts[$asset]) { throw "Changed build artifact: $asset" }
    }
    $inputs = Get-UnrealSourceIdentity $root
    if (($inputs.Inputs | ConvertTo-Json -Compress) -cne ($Plan.Source.Inputs | ConvertTo-Json -Compress)) {
        throw 'UE build inputs differ from the plan.'
    }
    $buildLog = Get-Content -LiteralPath (Join-Path $dir 'build.log') -Raw
    if ($buildLog -cnotmatch 'Result: Succeeded' -or
        ($buildLog -cnotmatch 'Using Visual Studio 2022 14\.38\.\d+ toolchain [^\r\n]+Windows 10\.0\.22621\.0 SDK' -and
         !($buildLog -cmatch 'Target is up to date' -and (Test-UnrealCompileInputs $root)))) {
        throw 'Missing successful UBT evidence for the required compiler and SDK.'
    }
    $device = Read-UnrealNativeReport $Plan $execution.ProcessId
    [pscustomobject]@{ CaseId=$Plan.CaseId; NativeCase=$nativeName; Kind=$Plan.Kind; Device=$device
        SourceCommit=$Plan.Source.Commit; VerifiedAtCommit=$inputs.Commit; Artifacts=$Plan.Artifacts; TestRunId=$Plan.TestRunId; Directory=$dir }
}

function Read-UnrealNativeReport($Plan, $WorkerProcessId) {
    $dir = $Plan.Directory
    $nativeName = $Plan.NativeCase
    $expected = @($nativeName)
    if ($Plan.Contains('CoreCases') -and $Plan.CoreCases.Count) {
        $expected = @($Plan.CoreCases | ForEach-Object { "UEgame.CoreContract.$_" })
    }
    $discoveryPath = Get-ValidationPath (Join-Path $dir 'discovery.log')
    $executionPath = Get-ValidationPath (Join-Path $dir 'execution.log')
    $reportDir = Get-ValidationPath (Join-Path $dir 'report')
    $inventory = Get-Content -LiteralPath $discoveryPath -Raw
    $log = Get-Content -LiteralPath $executionPath -Raw
    if ($inventory -cnotmatch 'LogAutomationCommandLine: Display: Found [1-9][0-9]* Automation Tests') {
        throw 'Missing UE discovery inventory.'
    }
    foreach ($name in $expected) {
        $escaped = [regex]::Escape($name)
        if (([regex]::Matches($inventory, "(?m)LogAutomationCommandLine: Display:\s+'$escaped'\s*$")).Count -ne 1 -or
            ([regex]::Matches($log,('Test Started\. Name=\{[^}]+\} Path=\{' + $escaped + '\}'))).Count -ne 1 -or
            ([regex]::Matches($log,('Test Completed\. Result=\{[^}]+\} Name=\{[^}]+\} Path=\{' + $escaped + '\}'))).Count -ne 1 -or
            $log -cnotmatch ('Test Completed\. Result=\{(?:Success|成功)\} Name=\{[^}]+\} Path=\{' + $escaped + '\}')) {
            throw "Missing or conflicting evidence for planned case: $name"
        }
    }
    if ($log -cnotmatch 'LogAutomationCommandLine: Display: \*+ TEST COMPLETE\. EXIT CODE: 0 \*+' -or
        $log -cnotmatch 'LogInit: Engine Version: 5\.6\.1-' -or
        $log -cnotmatch 'LogInit: Build Configuration: Development' -or
        $log -cnotmatch ('LogInit: Command Line:[^\r\n]*-ExperimentTestRun=' + [regex]::Escape($Plan.TestRunId))) {
        throw 'Execution log lacks this run, build or native case completion.'
    }
    $report = Get-Content -LiteralPath (Join-Path $reportDir 'index.json') -Raw | ConvertFrom-Json -AsHashtable
    foreach ($counter in 'succeededWithWarnings','failed','notRun','inProcess') {
        if ($report[$counter] -isnot [long] -or $report[$counter] -ne 0) { throw "Unsuccessful native counter: $counter" }
    }
    if ($report.succeeded -ne $expected.Count -or $report.tests.Count -ne $expected.Count -or $report.devices.Count -ne 1) {
        throw 'Native execution count differs from the plan.'
    }
    $device = $report.devices[0]
    if (!$device.instance -or $device.platform -notin 'Windows','WindowsEditor' -or
        !$device.instanceName.EndsWith("-$WorkerProcessId")) { throw 'Native worker identity mismatch.' }
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($case in $report.tests) {
        if ($expected -cnotcontains $case.fullTestPath -or !$seen.Add($case.fullTestPath) -or
            $case.state -cne 'Success' -or $case.errors -ne 0 -or $case.warnings -ne 0 -or
            $case.deviceInstance.Count -ne 1 -or $case.deviceInstance[0] -cne $device.instance) {
            throw 'Native case or result mismatch.'
        }
    }
    if ($Plan.Kind -eq 'World') {
        $expectedRoot = Join-Path $dir ('data-' + ([guid]$Plan.TestRunId).ToString('N'))
        $entries = @($case.entries | ForEach-Object { $_.event.message })
        $proof = @($entries | Where-Object { $_ -cmatch ('^TestRunId=' + $Plan.TestRunId +
            ' CaseId=' + [regex]::Escape($Plan.CaseId) + ' ExperimentRun=[1-9]\d* RecoveryGeneration=\d+ DataRoot=(.+) Cleanup=Passed$') })
        if ($log -cnotmatch 'LogRHI: Loading RHI module D3D12RHI' -or $proof.Count -ne 1) {
            throw 'Missing D3D12 world, scenario binding or cleanup proof.'
        }
        $actualRoot = $proof[0].Substring($proof[0].IndexOf(' DataRoot=')+10).Replace(' Cleanup=Passed','')
        if ([IO.Path]::GetFullPath($actualRoot) -ine [IO.Path]::GetFullPath($expectedRoot)) { throw 'Wrong scenario data root.' }
    }
    $device
}

function Invoke-UnrealValidationStage {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [string] $Root, [Parameter(Mandatory)] [ValidatePattern('^[0-9a-f]{32}$')] [string] $RunId,
        [Parameter(Mandatory)] [string] $OutputDirectory, [Parameter(Mandatory)] [string] $EngineRoot,
        [Parameter(Mandatory)] [ValidatePattern('^B\d\d\.[A-Za-z0-9.]+$')] [string] $CaseId,
        [Parameter(Mandatory)] [ValidateSet('Core','World','Checkpoint')] [string] $Kind, [ValidateRange(0,65535)] [int] $DeviceId=0,
        [string[]] $CoreCases=@())
    $receipts = [ordered]@{}
    $stage = [ordered]@{ Status='Failed'; Reason=''; Receipt=$receipts; Result=$null }
    try {
        $Root = Get-ValidationPath $Root
        $dir = Get-ValidationPath (Join-Path $OutputDirectory "ue-$Kind-$CaseId")
        [void](New-Item -ItemType Directory -Path $dir -ErrorAction Stop)
        $ubt = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe')
        $hostPath = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe')
        $project = Join-Path $Root 'UEgame.uproject'
        if (!(Test-Path -LiteralPath $ubt -PathType Leaf) -or !(Test-Path -LiteralPath $hostPath -PathType Leaf)) {
            $stage.Status = 'Blocked'
            throw 'Missing the specified Unreal Build Tool or Win64 Editor.'
        }
        Import-Module (Join-Path $PSScriptRoot 'ValidationProcessRunner.psm1')
        $native = switch ($Kind) {
            World { "UEgame.WorldScenario.$CaseId" }
            Core { "UEgame.CoreContract.$CaseId" }
            Checkpoint { "UEgame.$CaseId" }
        }
        if ($CoreCases.Count) {
            if ($Kind -ne 'Core' -or ($CoreCases | Where-Object { $_ -cnotmatch '^B\d\d\.[A-Za-z0-9.]+$' }) -or
                @($CoreCases | Sort-Object -Unique).Count -ne $CoreCases.Count) { throw 'Invalid core case selection.' }
            $native = ($CoreCases | ForEach-Object { "UEgame.CoreContract.$_" }) -join '+'
        }
        $testRun = if ($Kind -eq 'Checkpoint') { $RunId } else { [guid]::NewGuid().ToString('N') }
        $plan = [ordered]@{ Directory=$dir; ValidationRunId=$RunId; TestRunId=$testRun; Kind=$Kind; CaseId=$CaseId;
            NativeCase=$native; CoreCases=$CoreCases; Project=$project; BuildProgram=$ubt; HostPath=$hostPath; DeviceId=$DeviceId
            Source=(Get-UnrealSourceIdentity $Root); Artifacts=[ordered]@{} }
        $plan | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $dir 'plan.json')
        $buildArgs = @('UEgameEditor','Win64','Development',"-Project=$project",'-WaitMutex','-NoUBTMakefiles',
            '-NoHotReloadFromIDE','-NoUBA','-MaxParallelActions=1',"-Log=$(Join-Path $dir 'build.log')")
        $receipts.Build = Wait-ValidationProcess (Start-ValidationProcess $ubt $buildArgs $Root $dir 1800)
        Assert-UnrealProcess $receipts.Build
        $targetFile = Join-Path $Root 'Binaries/Win64/UEgameEditor.target'
        $module = Join-Path $Root 'Binaries/Win64/UnrealEditor-UEgame.dll'
        $target = Get-Content -LiteralPath $targetFile -Raw | ConvertFrom-Json
        if ($target.TargetName -cne 'UEgameEditor' -or $target.Platform -cne 'Win64' -or
            $target.Configuration -cne 'Development' -or $target.Architecture -cne 'x64' -or
            "$($target.Version.MajorVersion).$($target.Version.MinorVersion).$($target.Version.PatchVersion)" -cne '5.6.1' -or
            $target.BuildProducts.Path -cnotcontains '$(ProjectDir)/Binaries/Win64/UnrealEditor-UEgame.dll') { throw 'Mismatched UE target receipt.' }
        foreach ($artifact in $targetFile,$module,$hostPath) { $plan.Artifacts[$artifact] = (Get-FileHash -LiteralPath $artifact).Hash }
        $plan | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $dir 'bound-build.json')
        $common = @($project,'-unattended','-nop4','-nosplash','-ini:Engine:[SystemSettings]:EnhancedInput.bEnableAutoUpgrade=0','-Multiprocess',"-ExperimentTestRun=$testRun",'-TestExit=Automation Test Queue Empty')
        if ($Kind -ne 'World') { $common += @('-nullrhi','-nosound') }
        else {
            $scenario = Join-Path $dir 'scenario.ini'
            @('[Scenario]',"TestRunId=$testRun","CaseId=$CaseId",'Map=B01Bootstrap',"DeviceId=$DeviceId") |
                Set-Content -LiteralPath $scenario -Encoding utf8NoBOM
            $common = @($project,'/Game/UEgame/Maps/B01Bootstrap','-game','-dx12','-windowed') + $common[1..($common.Count-1)]
            $common += "-ExperimentTestRequest=$scenario"
            if ($CaseId -ceq 'B14.BootstrapViewportInput') { $common += '-B01AftermathGraybox' }
        }
        if ($Kind -eq 'Checkpoint') {
            $common += @("-UserDir=$(Join-Path $dir 'user')",'-DDC=NoZenLocalFallback')
        }
        $listArgs = $common + @('-ExecCmds=Automation List;Quit',"-abslog=$(Join-Path $dir 'discovery.log')")
        $receipts.Discovery = Wait-ValidationProcess (Start-ValidationProcess $hostPath $listArgs $Root $dir 300)
        Assert-UnrealProcess $receipts.Discovery
        $runArgs = $common + @("-ExecCmds=Automation RunTests $native;Quit","-abslog=$(Join-Path $dir 'execution.log')",
                               "-ReportExportPath=$(Join-Path $dir 'report')")
        $receipts.Execution = Wait-ValidationProcess (Start-ValidationProcess $hostPath $runArgs $Root $dir 300)
        $stage.Result = Read-UnrealStageEvidence $plan $receipts
        $stage.Status='Passed'
        $stage.Reason="Built Win64 Development, discovered and executed $native."
    } catch { $stage.Reason=$_.Exception.Message }
    if ($receipts.Count) { $receipts | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $dir 'processes.json') }
    [pscustomobject]$stage
}
function Invoke-CheckpointRestartStage {
    param([string]$Root, [ValidatePattern('^[0-9a-f]{32}$')][string]$RunId, [string]$EngineRoot)
    $runDir = Get-ValidationPath (Join-Path $Root ".build/validation/$RunId")
    $dir = Get-ValidationPath (Join-Path $runDir 'checkpoint-process')
    $steps = [ordered]@{}
    $status = 'Failed'
    $reason = ''
    try {
        [void](New-Item -ItemType Directory -Path $dir -ErrorAction Stop)
        $request = [ordered]@{SchemaVersion=1; ValidationRunId=$RunId
            WriteCase='UEgame.B12.Checkpoint.ProcessWrite'; ResumeCase='UEgame.B12.Checkpoint.ProcessResume'}
        $request | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dir 'request.json') -Encoding utf8NoBOM
        $records = @{}
        foreach ($phase in 'Write','Resume') {
            $native = $request["${phase}Case"]
            $case = $native.Substring('UEgame.'.Length)
            $step = Invoke-UnrealValidationStage $Root $RunId $runDir $EngineRoot $case Checkpoint
            $steps[$phase] = $step
            if ($step.Status -cne 'Passed') { $status=$step.Status; throw $step.Reason }
            $file = Join-Path $dir ($phase.ToLowerInvariant()+'.json')
            $record = Get-Content -LiteralPath $file -Raw | ConvertFrom-Json -AsHashtable
            if ($record.CaseId -cne $native -or $record.ValidationRunId -cne $RunId -or
                $record.ProcessId -isnot [long] -or $record.ProcessId -ne $step.Receipt.Execution.ProcessId -or
                $record.RunId -isnot [string] -or $record.RunId -cnotmatch '^[1-9][0-9]*$' -or
                $record.ReservedGeneration -isnot [string] -or $record.ReservedGeneration -cnotmatch '^[1-9][0-9]*$' -or
                $record.SourceCommitId -cnotmatch '^(?!0{32}$)[a-fA-F0-9]{32}$') {
                throw "Invalid checkpoint $phase receipt."
            }
            $records[$phase]=$record
        }
        $first=$records.Write
        $second=$records.Resume
        if ($first.ProcessId -eq $second.ProcessId -or $second.WriterProcessId -ne $first.ProcessId -or
            $second.RunId -cne $first.RunId -or $second.SourceCommitId -cne $first.SourceCommitId -or
            $second.ReservedGeneration -cne $first.ReservedGeneration -or $second.ActiveGeneration -isnot [string] -or
            $second.ActiveGeneration -cnotmatch '^[1-9][0-9]*$' -or [uint64]$second.ActiveGeneration -le [uint64]$first.ReservedGeneration -or
            $second.ContinuationCommitId -cnotmatch '^(?!0{32}$)[a-fA-F0-9]{32}$' -or $second.ContinuationCommitId -ieq $first.SourceCommitId -or
            $second.Activated -isnot [bool] -or !$second.Activated -or $second.TimingIncomplete -isnot [bool] -or !$second.TimingIncomplete -or
            ($steps.Write.Result.Artifacts | ConvertTo-Json -Compress) -cne ($steps.Resume.Result.Artifacts | ConvertTo-Json -Compress)) {
            throw 'Restart receipts do not prove continuation of the same run on a new process and generation.'
        }
        $status='Passed'
        $reason='Two native processes verified the durable source, fresh generation and committed continuation before activation.'
    } catch { $reason=$_.Exception.Message }
    [pscustomobject]@{CaseId='B12.Checkpoint.ProcessRestart'; Status=$status; Reason=$reason; Steps=$steps; Directory=$dir}
}
Export-ModuleMember -Function Invoke-UnrealValidationStage, Invoke-CheckpointRestartStage, Read-UnrealStageEvidence, Get-UnrealSourceIdentity

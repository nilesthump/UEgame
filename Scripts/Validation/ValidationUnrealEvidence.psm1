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

function Test-PixelProbeRun($Run) {
    # Older plans and ordinary package runs have no readback option.
    if ($Run -is [Collections.IDictionary]) {
        if (!$Run.Contains('ProbePixels')) { return $false }
    } elseif (!$Run.PSObject.Properties['ProbePixels']) { return $false }
    if ($Run.ProbePixels -isnot [bool]) { throw 'Invalid ProbePixels flag.' }
    if (!$Run.ProbePixels) { return $false }
    $allowed = @{
        viewpresent='UEgame.B05.World.ViewPresentation'
        turnpresent='UEgame.B05.World.TurnPresentation'
        movepresent='UEgame.B05.World.MovePresentation'
        slashpresent='UEgame.B05.World.SlashPresentation'
        aimpresent='UEgame.B05.World.AimPresentation'
        launchpresent='UEgame.B05.World.LaunchPresentation'
        savepresent='UEgame.B05.World.SavePresentation'
        treepresent='UEgame.B05.World.TreePresentation'
        rainpresent='UEgame.B05.World.RainPresentation'
        zoompresent='UEgame.B05.World.ZoomPresentation'
        rotatepresent='UEgame.B05.World.RotatePresentation'
    }
    if ($Run.Name -isnot [string] -or $Run.Name -cnotin $allowed.Keys -or
        $Run.CaseId -cne "B14.$($Run.Name).1" -or $Run.Host -isnot [string] -or $Run.Host -cne 'Viewport' -or
        $Run.Cases -isnot [array] -or $Run.Cases.Count -ne 1 -or $Run.Cases[0] -cne $allowed[$Run.Name]) {
        throw 'ProbePixels requires the matching single B05 presentation case on the Viewport host.'
    }
    return $true
}

# Each catalog entry selects one host. Only the two verified B09 restart
# protocols run a second process against a previous process's saved data.
function New-UnrealSuitePlan($Root, [string[]]$Suite, [switch]$ProbePixels) {
    if ($ProbePixels -and ($Suite.Count -ne 1 -or $Suite[0] -eq 'All')) {
        throw 'ProbePixels requires one explicitly selected presentation suite.'
    }
    $catalog = Get-Content -LiteralPath (Get-ValidationPath (Join-Path $Root 'Validation/Cases/UnrealSuites.json')) -Raw |
        ConvertFrom-Json -AsHashtable
    if ($catalog.SchemaVersion -ne 1 -or $catalog.Suites -isnot [array] -or !$catalog.Suites.Count) {
        throw 'Missing or empty UE suite catalog.'
    }
    $protocols = @{
        ColdStart=@('UEgame.B09.ColdStart.Write','UEgame.B09.ColdStart.Resume')
        EraRecovery=@('UEgame.B09.EraRecovery.Rollback','UEgame.B09.EraRecovery.Resume')
    }
    $entries = [ordered]@{}
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in $catalog.Suites) {
        $name = $entry.Name
        if ($name -isnot [string] -or $name -cnotmatch '^[a-zA-Z][a-zA-Z0-9]+$' -or $name -eq 'All' -or
            $entries.Contains($name) -or $entry.Host -cnotin 'Editor','Offscreen','Viewport' -or
            ($entry.Keys | Where-Object { $_ -cnotin 'Name','Host','Cases','Core','Audio','IsolatedPlayer','RescueGraybox' })) {
            throw "Invalid UE suite definition for $name."
        }
        foreach ($flag in 'Audio','IsolatedPlayer','RescueGraybox','Core') {
            if ($entry.Contains($flag) -and $entry[$flag] -isnot [bool]) { throw "Invalid $flag in $name." }
        }
        if (($entry['IsolatedPlayer'] -and $entry['RescueGraybox']) -or
            ($entry.Host -eq 'Editor' -and ($entry['Audio'] -or $entry['IsolatedPlayer'] -or $entry['RescueGraybox']))) {
            throw "Conflicting host options for $name."
        }
        if ($entry['Core']) {
            if ($name -cne 'core' -or $entry.Host -cne 'Editor' -or $entry.Contains('Cases')) { throw 'Invalid UE core host.' }
            $entry.Cases = @(Get-Content -Raw -LiteralPath (Get-ValidationPath (Join-Path $Root 'Validation/Cases/Core.json')) |
                ConvertFrom-Json | ForEach-Object { "UEgame.CoreContract.$_" })
        }
        if ($entry.Cases -isnot [array] -or !$entry.Cases.Count) { throw "Empty native case selection for $name." }
        foreach ($case in $entry.Cases) {
            if ($case -isnot [string] -or $case -cnotmatch '^UEgame\.(?:WorldScenario\.|CoreContract\.)?B\d\d(?:\.[A-Za-z0-9]+)+$' -or
                $case -match '^(UEgame\.WorldScenario\.B14\.|UEgame\.B12\.Checkpoint\.Process)' -or !$seen.Add($case)) {
                throw "Invalid or duplicate native case for $name."
            }
        }
        if ($protocols.ContainsKey($name)) {
            if (($entry.Cases -join ',') -cne ($protocols[$name] -join ',') -or
                $entry.Host -cne $(if ($name -eq 'ColdStart') {'Offscreen'} else {'Viewport'}) -or
                $entry['IsolatedPlayer'] -or $entry['RescueGraybox']) { throw "Invalid restart pair $name." }
        } elseif ($entry.Cases | Where-Object { $_ -in ($protocols.ColdStart + $protocols.EraRecovery) }) {
            throw 'Restart cases must run as a complete pair.'
        }
        $entries[$name] = $entry
    }
    if ($Suite.Count -eq 1 -and $Suite[0] -eq 'All') { $Suite = @($entries.Keys) }
    if (!$Suite.Count -or @($Suite | Sort-Object -Unique).Count -ne $Suite.Count) { throw 'Empty or repeated UE suite selection.' }
    foreach ($name in $Suite) {
        if (!$entries.Contains($name)) { throw "Unknown UE suite $name." }
        $entry = $entries[$name]
        $id = [guid]::NewGuid().ToString('N')
        $pair = $protocols.ContainsKey($name)
        for ($part=0; $part -lt $(if ($pair) {2} else {1}); ++$part) {
            $cases = if ($pair) { $entry.Cases[$part] } else { $entry.Cases }
            $run = [ordered]@{ Name=$entry.Name; CaseId="B14.$($entry.Name).$($part+1)"; TestRunId=$id
                Host=$entry.Host; Audio=[bool]$entry['Audio']; IsolatedPlayer=[bool]$entry['IsolatedPlayer']
                RescueGraybox=[bool]$entry['RescueGraybox']; Cases=@($cases); Restart=$pair; Resume=($part -eq 1) }
            if ($ProbePixels) {
                if ($name -cne $entry.Name) { throw 'ProbePixels requires the exact suite name.' }
                $run.ProbePixels = $true
                [void](Test-PixelProbeRun $run)
            }
            $run
        }
    }
}

function Get-SuiteArguments($Plan, [bool]$Discovery) {
    $run = $Plan.NativeRun
    $dir = $Plan.Directory
    $user = if ($Discovery) { Join-Path $dir 'discovery-user' }
        else { Join-Path (Split-Path -Parent $dir) "data-$($run.TestRunId)/user" }
    $Plan.Project
    if ($run.Host -eq 'Editor') { '-nullrhi'; '-nosound'; '-DDC=NoZenLocalFallback' }
    else {
        '/Game/UEgame/Maps/B01Bootstrap'; '-game'; '-dx12'; '-windowed'; '-ResX=1280'; '-ResY=720'
        if ($run.Host -eq 'Offscreen') { '-RenderOffscreen' }
        if ($run.IsolatedPlayer) { '-ExperimentIsolatedPlayer' }
        if ($run.RescueGraybox) { '-B01RescueGraybox' }
        if ($run.Audio) { '-AllowAudioInUnattendedMode' }
    }
    '-unattended'; '-nop4'; '-nosplash'; '-NoSaveConfig'; '-Multiprocess'
    '-ini:Engine:[SystemSettings]:EnhancedInput.bEnableAutoUpgrade=0'; '-TestExit=Automation Test Queue Empty'
    "-ExperimentTestRun=$($run.TestRunId)"; "-UserDir=$(Get-ValidationPath $user)"
    if ($Discovery) {
        '-ExecCmds=Automation List;Quit'; "-abslog=$(Join-Path $dir 'discovery.log')"
    } else {
        if (Test-PixelProbeRun $run) {
            if ($Plan.NativeCase -cne ('^'+$run.Cases[0]+'$')) { throw 'ProbePixels native filter mismatch.' }
            '-ProbePixels'
        }
        "-ExecCmds=Automation RunTests $($Plan.NativeCase);Quit"; "-abslog=$(Join-Path $dir 'execution.log')"
        "-ReportExportPath=$(Join-Path $dir 'report')"
    }
}

function Assert-SuiteArguments($Plan, $Receipts) {
    foreach ($phase in 'Discovery','Execution') {
        $expected = @(Get-SuiteArguments $Plan ($phase -eq 'Discovery'))
        $actual = $Receipts[$phase].Arguments
        if ($actual.Count -ne $expected.Count -or (Compare-Object $expected $actual -SyncWindow 0 -CaseSensitive)) {
            throw "UE $phase did not use the planned host and isolated data."
        }
    }
}

function Assert-WorldIsolation($Plan, $Receipts) {
    # Discovery can publish an autosave before it exits. Sharing its Saved
    # directory would bring up run selection in the execution process.
    foreach ($phase in 'Discovery','Execution') {
        $actual=@($Receipts[$phase].Arguments -like '-UserDir=*')
        $expected=Join-Path $Plan.Directory ($phase.ToLowerInvariant()+'-user')
        if ($actual.Count -ne 1 -or $actual[0] -cne "-UserDir=$expected") {
            throw "World $phase requires its own saved data."
        }
    }
}

function Read-UnrealStageEvidence {
    [CmdletBinding()]
    param([Parameter(Mandatory)] $Plan, [Parameter(Mandatory)] $Receipts)
    foreach ($name in 'Build','Discovery','Execution') { Assert-UnrealProcess $Receipts[$name] }
    if ($Plan.Kind -eq 'World') { Assert-WorldIsolation $Plan $Receipts }
    $build = $Receipts.Build
    $discovery = $Receipts.Discovery
    $execution = $Receipts.Execution
    $dir = Get-ValidationPath $Plan.Directory
    $nativeName = $Plan.NativeCase
    if ($Plan.Kind -eq 'Native') { Assert-SuiteArguments $Plan $Receipts }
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
        SourceCommit=$Plan.Source.Commit; SourceContentId=$inputs.ContentId; VerifiedAtCommit=$inputs.Commit
        Artifacts=$Plan.Artifacts; TestRunId=$Plan.TestRunId; Directory=$dir }
}

function Read-UnrealNativeReport($Plan, $WorkerProcessId) {
    $dir = $Plan.Directory
    $nativeName = $Plan.NativeCase
    $expected = @($nativeName)
    if ($Plan.Contains('CoreCases') -and $Plan.CoreCases.Count) {
        $expected = @($Plan.CoreCases | ForEach-Object { "UEgame.CoreContract.$_" })
    }
    if ($Plan.Kind -eq 'Native') {
        $expected = @($Plan.NativeRun.Cases)
        if (!$expected.Count -or $Plan.TestRunId -cne $Plan.NativeRun.TestRunId -or
            $nativeName -cne (($expected | ForEach-Object { '^'+$_+'$' }) -join '+')) {
            throw 'Native filter or test identity differs from the planned cases.'
        }
    }
    $discoveryPath = Get-ValidationPath (Join-Path $dir 'discovery.log')
    $executionPath = Get-ValidationPath (Join-Path $dir 'execution.log')
    $reportDir = Get-ValidationPath (Join-Path $dir 'report')
    $inventory = Get-Content -LiteralPath $discoveryPath -Raw
    $log = Get-Content -LiteralPath $executionPath -Raw
    if ($Plan.Kind -eq 'Native' -and $Plan.NativeRun.Host -ne 'Editor' -and
        $log -cnotmatch 'LogRHI: Loading RHI module D3D12RHI') { throw 'Missing D3D12 game execution.' }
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
        [Parameter(Mandatory)] [ValidateSet('Core','World','Checkpoint','Native')] [string] $Kind, [ValidateRange(0,65535)] [int] $DeviceId=0,
        [string[]] $CoreCases=@(), [Collections.IDictionary] $NativeRun)
    $receipts = [ordered]@{}
    $stage = [ordered]@{ Status='Failed'; Reason=''; Receipt=$receipts; Result=$null }
    try {
        $Root = Get-ValidationPath $Root
        $dir = Get-ValidationPath (Join-Path $OutputDirectory "ue-$Kind-$CaseId")
        [void](New-Item -ItemType Directory -Path $dir -ErrorAction Stop)
        $ubt = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe')
        $hostPath = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe')
        if ($Kind -eq 'Native') {
            $hostPath = Get-ValidationPath (Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe')
            if (!$NativeRun -or $NativeRun.CaseId -cne $CaseId -or !$NativeRun.Cases.Count -or
                $NativeRun.TestRunId -cnotmatch '^[0-9a-f]{32}$' -or
                ($NativeRun.Cases | Where-Object { $_ -cnotmatch '^UEgame\.[A-Za-z0-9.]+$' })) { throw 'Invalid native run.' }
            [void](Test-PixelProbeRun $NativeRun)
        }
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
            Native { ($NativeRun.Cases | ForEach-Object { '^'+$_+'$' }) -join '+' }
        }
        if ($CoreCases.Count) {
            if ($Kind -ne 'Core' -or ($CoreCases | Where-Object { $_ -cnotmatch '^B\d\d\.[A-Za-z0-9.]+$' }) -or
                @($CoreCases | Sort-Object -Unique).Count -ne $CoreCases.Count) { throw 'Invalid core case selection.' }
            $native = ($CoreCases | ForEach-Object { "UEgame.CoreContract.$_" }) -join '+'
        }
        $testRun = if ($Kind -eq 'Checkpoint') { $RunId } elseif ($Kind -eq 'Native') { $NativeRun.TestRunId }
            else { [guid]::NewGuid().ToString('N') }
        $plan = [ordered]@{ Directory=$dir; ValidationRunId=$RunId; TestRunId=$testRun; Kind=$Kind; CaseId=$CaseId;
            NativeCase=$native; CoreCases=$CoreCases; Project=$project; BuildProgram=$ubt; HostPath=$hostPath; DeviceId=$DeviceId
            Source=(Get-UnrealSourceIdentity $Root); Artifacts=[ordered]@{} }
        if ($Kind -eq 'Native') { $plan.NativeRun=$NativeRun }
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
        $runArgs = $common + @("-ExecCmds=Automation RunTests $native;Quit","-abslog=$(Join-Path $dir 'execution.log')",
                               "-ReportExportPath=$(Join-Path $dir 'report')")
        $timeout = 300
        if ($Kind -eq 'World') {
            $listArgs += "-UserDir=$(Join-Path $dir 'discovery-user')"
            $runArgs += "-UserDir=$(Join-Path $dir 'execution-user')"
        }
        if ($Kind -eq 'Native') {
            $listArgs = @(Get-SuiteArguments $plan $true)
            $runArgs = @(Get-SuiteArguments $plan $false)
            $timeout = 480
        }
        $receipts.Discovery = Wait-ValidationProcess (Start-ValidationProcess $hostPath $listArgs $Root $dir $timeout)
        Assert-UnrealProcess $receipts.Discovery
        if ($Kind -eq 'Native') {
            $inventory = Get-Content -Raw -LiteralPath (Join-Path $dir 'discovery.log')
            foreach ($name in $NativeRun.Cases) {
                if (!$inventory.Contains("'$name'")) { throw "Undiscovered native case $name." }
            }
        }
        $receipts.Execution = Wait-ValidationProcess (Start-ValidationProcess $hostPath $runArgs $Root $dir $timeout)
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
function Read-SuiteMarker($Directory, $Run, $WriterPid) {
    $prefix = if ($Run.Name -eq 'ColdStart') { 'Encounter' } else { 'Town' }
    $file = Get-ValidationPath (Join-Path $Directory "data-$($Run.TestRunId)/user/Saved/$prefix-$($Run.TestRunId).txt")
    if ((Get-Item -LiteralPath $file).Length -gt 128) { throw 'Unexpected restart receipt size.' }
    $raw = [IO.File]::ReadAllText($file)
    $fields = $raw -split ' '
    $number = [uint64]0
    if ($fields.Count -ne $(if ($prefix -eq 'Encounter') {3} else {4}) -or $fields[0] -cne "$WriterPid" -or
        @($fields | Where-Object { $_ -cnotmatch '^[1-9][0-9]*\z' -or ![uint64]::TryParse($_,[ref]$number) }).Count) {
        throw 'Restart marker does not identify this writer and world.'
    }
    $raw
}

function Invoke-UnrealSuite {
    [CmdletBinding()]
    param([Parameter(Mandatory)][string]$Root, [Parameter(Mandatory)][string]$EngineRoot,
        [Parameter(Mandatory)][string[]]$Suite, [switch]$ProbePixels)
    $id = [guid]::NewGuid().ToString('N')
    $dir = Get-ValidationPath (Join-Path $Root ".build/validation/$id")
    [void](New-Item -ItemType Directory -Path $dir -ErrorAction Stop)
    $report = [ordered]@{SchemaVersion=1; ValidationRunId=$id; Directory=$dir; Status='Failed'; Reason=''
        Selection=$Suite; Stages=@(); Package='NotRun'; PlayerExperience='NotRun'}
    try {
        if ($ProbePixels) { $report.ProbePixels = $true }
        $runs = @(New-UnrealSuitePlan $Root $Suite -ProbePixels:$ProbePixels)
        if (!$runs.Count) { throw 'No UE cases selected.' }
        $source = Get-UnrealSourceIdentity $Root
        $report.SourceContentId = $source.ContentId
        $report.SourceCommit = $source.Commit
        foreach ($run in $runs) {
            $report.Stages += [ordered]@{Plan=$run; Status='NotRun'; Reason='Pending'; Result=$null}
        }
        $report | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $dir 'plan.json')
        $artifacts = $null
        $writer = $null
        foreach ($item in $report.Stages) {
            $run = $item.Plan
            if ($run.Resume -and (!$writer -or $writer.Id -cne $run.TestRunId)) {
                $item.Reason='The required source checkpoint did not pass.'
                continue
            }
            try {
                $stage = Invoke-UnrealValidationStage -Root $Root -RunId $id -OutputDirectory $dir -EngineRoot $EngineRoot -CaseId $run.CaseId -Kind Native -NativeRun $run
                $item.Status=$stage.Status
                $item.Reason=$stage.Reason
                $item.Result=$stage.Result
                if ($stage.Status -cne 'Passed') { continue }
                $build = $stage.Result.Artifacts | ConvertTo-Json -Compress
                if ($source.ContentId -cne $stage.Result.SourceContentId -or ($artifacts -and $artifacts -cne $build)) {
                    throw 'Source or built artifacts changed during the suite.'
                }
                $artifacts = $build
                $worker = $stage.Receipt.Execution.ProcessId
                if ($run.Resume) {
                    if ($writer.Pid -eq $worker -or $writer.Marker -cne (Read-SuiteMarker $dir $run $writer.Pid)) {
                        throw 'A separate process did not resume the same writer marker.'
                    }
                    $item.WriterProcessId = $writer.Pid
                } elseif ($run.Restart) {
                    $writer = @{ Id=$run.TestRunId; Pid=$worker; Marker=(Read-SuiteMarker $dir $run $worker) }
                    $item.Marker=$writer.Marker
                }
            } catch {
                $item.Status='Failed'
                $item.Reason=$_.Exception.Message
            }
        }
        $states = @($report.Stages | ForEach-Object { $_.Status })
        $report.Status = if ($states -contains 'Failed') {'Failed'} elseif ($states -contains 'Blocked') {'Blocked'}
            elseif ($states -cne 'Passed') {'Failed'} else {'Passed'}
    } catch { $report.Status='Failed'; $report.Reason=$_.Exception.Message }
    $path = Join-Path $dir 'summary.json'
    $report | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $path
    $record = Get-Content -Raw -LiteralPath $path | ConvertFrom-Json
    @("# Unreal suites $id", '', "UE host — $($record.Status) $($record.Reason)", '',
        'Package and player experience were not evaluated.', ''
        foreach ($item in $record.Stages) {
            "## $($item.Plan.CaseId) — $($item.Status)"
            $item.Reason
            "Test run ID — $($item.Plan.TestRunId)"
            foreach ($case in $item.Plan.Cases) { "- $case" }
            ''
        }
    ) | Set-Content -LiteralPath (Join-Path $dir 'summary.md')
    [pscustomobject]$report
}

Export-ModuleMember -Function Invoke-UnrealValidationStage, Invoke-UnrealSuite, Invoke-CheckpointRestartStage, Read-UnrealStageEvidence, Get-UnrealSourceIdentity

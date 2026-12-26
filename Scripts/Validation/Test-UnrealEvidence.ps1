#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$module = Import-Module (Join-Path $PSScriptRoot 'ValidationUnrealEvidence.psm1') -PassThru
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$id = [guid]::NewGuid().ToString('N')
$dir = Join-Path $root ".build/test-ue-evidence/$id"
$report = Join-Path $dir report
[void](New-Item -Path $report -ItemType Directory)
$case = 'B14.IsolatedFileFailure'
$native = "UEgame.WorldScenario.$case"
$run = [guid]::NewGuid().ToString('N')
$plan = @{ Directory=$dir; NativeCase=$native; CaseId=$case; TestRunId=$run; Kind='World' }
$rootValue = Join-Path $dir "data-$run"
$goodCleanup = "TestRunId=$run CaseId=$case ExperimentRun=1 RecoveryGeneration=0 DataRoot=$rootValue Cleanup=Passed"
$list = "LogAutomationCommandLine: Display: Found 1 Automation Tests`nLogAutomationCommandLine: Display: `t'$native'"
$runLog = @('LogInit: Engine Version: 5.6.1-44394996','LogInit: Build Configuration: Development',
    "LogInit: Command Line: -ExperimentTestRun=$run",'LogRHI: Loading RHI module D3D12RHI',
    "Test Started. Name={Scenario} Path={$native}","Test Completed. Result={Success} Name={Scenario} Path={$native}",
    'LogAutomationCommandLine: Display: **** TEST COMPLETE. EXIT CODE: 0 ****') -join [Environment]::NewLine

function New-ReportFixture {
    @{ succeeded=1; succeededWithWarnings=0; failed=0; notRun=0; inProcess=0
        devices=@(@{instance='device-a'; instanceName='host-601'; platform='WindowsEditor'})
        tests=@(@{fullTestPath=$native; state='Success'; errors=0; warnings=0; deviceInstance=@('device-a')
            entries=@(@{event=@{message=$goodCleanup}})}) }
}

$count = 0
function CheckFixture($Name, $Edit, [bool]$Expected) {
    $fixture = New-ReportFixture
    $files = @{list=$list; log=$runLog}
    & $Edit $fixture $files
    $fixture | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $report 'index.json')
    $files.list | Set-Content -LiteralPath (Join-Path $dir 'discovery.log')
    $files.log | Set-Content -LiteralPath (Join-Path $dir 'execution.log')
    $passed = $true
    try { $null = & $module { param($p) Read-UnrealNativeReport $p 601 } $plan }
    catch {
        $passed = $false
        if ($Expected) { throw }
    }
    if ($passed -ne $Expected) { throw "Incorrect native evidence classification for $Name" }
    $script:count++
}
CheckFixture 'complete native record' {} $true
CheckFixture 'no discovery' { param($r,$f) $f.list='' } $false
CheckFixture 'discovery only' { param($r,$f) $f.log='' } $false
CheckFixture 'unknown execution identity' { param($r,$f) $f.log=$f.log.Replace($run,'another') } $false
CheckFixture 'no cases' { param($r) $r.tests=@(); $r.succeeded=0 } $false
CheckFixture 'unplanned case' { param($r) $r.tests[0].fullTestPath='Other' } $false
CheckFixture 'skipped' { param($r) $r.tests[0].state='Skipped' } $false
CheckFixture 'contradictory completion' { param($r,$f) $f.log=$f.log.Replace('Result={Success}','Result={Fail}') } $false
CheckFixture 'localized success' { param($r,$f) $f.log=$f.log.Replace('Result={Success}','Result={成功}') } $true
CheckFixture 'native errors' { param($r) $r.tests[0].errors=1 } $false
CheckFixture 'unknown worker' { param($r) $r.devices[0].instanceName='host-602' } $false
CheckFixture 'false cleanup' { param($r) $r.tests[0].entries[0].event.message=$goodCleanup.Replace('Passed','Failed') } $false
CheckFixture 'foreign data root' { param($r) $r.tests[0].entries[0].event.message=$goodCleanup.Replace($rootValue,$dir) } $false
CheckFixture 'rendering unavailable' { param($r,$f) $f.log=$f.log.Replace('D3D12RHI','NullRHI') } $false
$session = & $module { param($repo) New-UnrealSuitePlan $repo @('session') } $root
$session.TestRunId = $run
$plan.Kind='Native'
$plan.NativeRun=$session
$plan.NativeCase=($session.Cases | ForEach-Object { '^'+$_+'$' }) -join '+'
$list = $list.Replace($native,$session.Cases[0])
$runLog = $runLog.Replace($native,$session.Cases[0])
$native = $session.Cases[0]
function Add-SessionCase($Fixture,$Files) {
    $second = $session.Cases[1]
    $Fixture.succeeded++
    $Fixture.tests += (New-ReportFixture).tests
    $Fixture.tests[1].fullTestPath=$second
    $Files.list=$Files.list.Replace('Found 1','Found 2') + "`nLogAutomationCommandLine: Display: `t'$second'"
    $Files.log=$Files.log.Replace('LogAutomationCommandLine:',
        "Test Started. Name={Session} Path={$second}`nTest Completed. Result={Success} Name={Session} Path={$second}`nLogAutomationCommandLine:")
}
CheckFixture 'both native cases' { param($r,$f) Add-SessionCase $r $f } $true
CheckFixture 'missing second case' {} $false
CheckFixture 'duplicate case in native report' { param($r,$f)
    Add-SessionCase $r $f
    $r.tests[1].fullTestPath=$native
} $false
CheckFixture 'native game without rendering' { param($r,$f)
    Add-SessionCase $r $f
    $f.log=$f.log.Replace('D3D12RHI','NullRHI')
} $false
$plan.NativeCase=$native
CheckFixture 'wrong native filter' { param($r,$f) Add-SessionCase $r $f } $false
"UnrealEvidenceFixtures=$count Passed"

$sample = Join-Path $dir 'source'
foreach ($file in 'UEgame.uproject','spec/contracts/narrative/TEXT.csv','Assets/Audio/SFX/test.wav',
        'Assets/Incoming/download.ogg','Assets/Generated/preview.wav','Assets/catalog.txt') {
    $path = Join-Path $sample $file
    [void][IO.Directory]::CreateDirectory((Split-Path $path))
    [IO.File]::WriteAllText($path, 'original')
}
$initial = Get-UnrealSourceIdentity $sample
foreach ($file in 'Assets/Incoming/download.ogg','Assets/Generated/preview.wav') {
    [IO.File]::WriteAllText((Join-Path $sample $file),'new temporary material')
}
$scratch = Get-UnrealSourceIdentity $sample
if ($initial.ContentId -cne $scratch.ContentId -or $initial.Inputs.Count -ne 4) {
    throw 'Temporary material must not change the product source identity.'
}
[IO.File]::WriteAllText((Join-Path $sample 'Assets/Audio/SFX/test.wav'),'revised production sound')
if ((Get-UnrealSourceIdentity $sample).ContentId -ceq $initial.ContentId) {
    throw 'Production sound changes must invalidate the product source identity.'
}
'ProductMaterialIdentity=Passed'

& $module {
    param($repo,$sample)
    function Reject([scriptblock]$Action,[string]$Message) {
        try { & $Action | Out-Null } catch {
            if ($_.Exception.Message -notmatch $Message) { throw }
            return
        }
        throw "Missing expected rejection — $Message"
    }
    $scenario=@{Directory=$sample}
    $discovery="-UserDir=$(Join-Path $sample 'discovery-user')"
    $execution="-UserDir=$(Join-Path $sample 'execution-user')"
    $calls=@{Discovery=@{Arguments=@($discovery)};Execution=@{Arguments=@($execution)}}
    Assert-WorldIsolation $scenario $calls
    $calls.Execution.Arguments=@($discovery)
    Reject { Assert-WorldIsolation $scenario $calls } 'own saved data'
    $calls.Execution.Arguments=@($execution,'-userdir=shared')
    Reject { Assert-WorldIsolation $scenario $calls } 'own saved data'
    $calls.Execution.Arguments=@($execution)
    $calls.Discovery.Arguments=@()
    Reject { Assert-WorldIsolation $scenario $calls } 'own saved data'
    'WorldIsolation=Passed'
    $all=@(New-UnrealSuitePlan $repo @('All'))
    if (!($all | Where-Object IsolatedPlayer) -or !($all | Where-Object RescueGraybox) -or
        !($all | Where-Object { $_.Host -eq 'Editor' })) { throw 'Missing a suite host.' }
    Reject { New-UnrealSuitePlan $repo @('ColdStart','coldstart') } 'repeated'
    Reject { New-UnrealSuitePlan $repo @('UEgame.B09.ColdStart.Resume') } 'Unknown'
    $runs=@(New-UnrealSuitePlan $repo @('ColdStart','EraRecovery','loss','sources','viewpresent','soundmap'))
    if ($runs.Count -ne 8 -or @($runs.TestRunId | Sort-Object -Unique).Count -ne 6) {
        throw 'Only matching restart pairs may share a test run.'
    }
    $users=@()
    foreach ($run in $runs) {
        if ($run.Cases -isnot [array] -or $run.Cases.Count -ne $(if ($run.Name -eq 'sources') {2} else {1})) {
            throw "Cases must remain an array for $($run.CaseId)."
        }
        $plan=@{NativeRun=$run; Directory=(Join-Path $sample $run.CaseId); Project=(Join-Path $sample 'UEgame.uproject')
            NativeCase=(($run.Cases | ForEach-Object { '^'+$_+'$' }) -join '+')}
        $list=@(Get-SuiteArguments $plan $true)
        $exec=@(Get-SuiteArguments $plan $false)
        $receipts=@{Discovery=@{Arguments=$list};Execution=@{Arguments=$exec}}
        Assert-SuiteArguments $plan $receipts
        $user=@($exec -like '-UserDir=*')
        if ($user.Count -ne 1 -or $list -contains $user[0] -or
            $run.Resume -ne ($users -contains $user[0]) -or $exec -notcontains '-dx12' -or
            ($exec -contains '-RenderOffscreen') -ne ($run.Name -in 'ColdStart','sources') -or
            ($exec -contains '-ExperimentIsolatedPlayer') -ne ($run.Name -eq 'loss') -or
            $exec -contains '-B01RescueGraybox' -or
            ($exec -contains '-AllowAudioInUnattendedMode') -ne ($run.Name -in 'loss','sources','soundmap')) {
            throw "Host or isolation failure in $($run.Name)."
        }
        $users += $user[0]
        $receipts.Execution.Arguments = $exec -replace '^-UserDir=.*','-UserDir=foreign'
        Reject { Assert-SuiteArguments $plan $receipts } 'planned host and isolated data'
        if (!$run.Restart -or $run.Resume) { continue }
        $saved = Join-Path $user[0].Substring(9) 'Saved'
        [void][IO.Directory]::CreateDirectory($saved)
        $prefix = if ($run.Name -eq 'ColdStart') { 'Encounter' } else { 'Town' }
        $marker = Join-Path $saved "$prefix-$($run.TestRunId).txt"
        $value = if ($prefix -eq 'Encounter') { '123 1 2' } else { '123 1 2 3' }
        [IO.File]::WriteAllText($marker,$value)
        if ((Read-SuiteMarker $sample $run 123) -cne $value) { throw 'Invalid restart marker.' }
        Reject { Read-SuiteMarker $sample $run 124 } 'does not identify'
        [IO.File]::WriteAllText($marker,$value.Replace(' 1 ',' 0 '))
        Reject { Read-SuiteMarker $sample $run 123 } 'does not identify'
        [IO.File]::WriteAllText($marker,$value.Replace(' 1 ',' 18446744073709551616 '))
        Reject { Read-SuiteMarker $sample $run 123 } 'does not identify'
        [IO.File]::WriteAllText($marker,'1' * 129)
        Reject { Read-SuiteMarker $sample $run 123 } 'Unexpected restart receipt size'
    }
    $catalog = Join-Path $sample 'Validation/Cases'
    [void][IO.Directory]::CreateDirectory($catalog)
    foreach ($file in 'Core.json','UnrealSuites.json') {
        Copy-Item -LiteralPath (Join-Path $repo "Validation/Cases/$file") -Destination $catalog
    }
    $blocked=Invoke-UnrealSuite -Root $sample -EngineRoot (Join-Path $sample absent) -Suite ColdStart
    if ($blocked.Status -cne 'Blocked' -or $blocked.Stages[0].Status -cne 'Blocked' -or
        $blocked.Stages[1].Status -cne 'NotRun' -or $blocked.PlayerExperience -cne 'NotRun' -or
        !(Test-Path -LiteralPath (Join-Path $blocked.Directory 'summary.md'))) {
        throw 'A missing host must block execution and skip its dependent resume.'
    }
    $path = Join-Path $catalog 'UnrealSuites.json'
    $registry = Get-Content -Raw -LiteralPath $path | ConvertFrom-Json
    foreach ($name in 'viewpresent','turnpresent','movepresent','zoompresent','rotatepresent','slashpresent','aimpresent','launchpresent','savepresent','treepresent','rainpresent') {
        # The nonexistent host lets the public entry write a plan without launching UE.
        $probe = Invoke-UnrealSuite -Root $sample -EngineRoot (Join-Path $sample absent) -Suite $name -ProbePixels
        $saved = Get-Content -Raw -LiteralPath (Join-Path $probe.Directory 'plan.json') | ConvertFrom-Json -AsHashtable
        $run = $saved.Stages[0].Plan
        if ($probe.Status -cne 'Blocked' -or $saved.Stages.Count -ne 1 -or !$saved.ProbePixels -or
            !$run.ProbePixels -or $run.Name -cne $name -or $run.TestRunId -cne $probe.Stages[0].Plan.TestRunId) {
            throw "Missing planned pixel probe for $name."
        }
        $plan = @{NativeRun=$run; Directory=(Join-Path $sample $run.CaseId); Project=(Join-Path $sample 'UEgame.uproject')
            NativeCase=('^'+$run.Cases[0]+'$')}
        $list = @(Get-SuiteArguments $plan $true)
        $exec = @(Get-SuiteArguments $plan $false)
        if ($list -contains '-ProbePixels' -or @($exec -ceq '-ProbePixels').Count -ne 1) {
            throw "Only execution may read pixels for $name."
        }
        $calls = @{Discovery=@{Arguments=$list};Execution=@{Arguments=$exec}}
        Assert-SuiteArguments $plan $calls
        $calls.Discovery.Arguments = $list + '-ProbePixels'
        Reject { Assert-SuiteArguments $plan $calls } 'planned host and isolated data'
        $calls.Discovery.Arguments = $list
        $calls.Execution.Arguments = @($exec -cne '-ProbePixels')
        Reject { Assert-SuiteArguments $plan $calls } 'planned host and isolated data'
        $normal = New-UnrealSuitePlan $sample @($name)
        $normal.TestRunId = $run.TestRunId
        $plan.NativeRun = $normal
        Assert-SuiteArguments $plan $calls
        $calls.Execution.Arguments = $exec
        Reject { Assert-SuiteArguments $plan $calls } 'planned host and isolated data'
        $plan.NativeRun = $run
        $plan.NativeCase = '^UEgame.B05.World.Other$'
        Reject { Get-SuiteArguments $plan $false } 'ProbePixels native filter'
        $run.Host = 'Offscreen'
        Reject { Test-PixelProbeRun $run } 'ProbePixels requires'
        $run.ProbePixels = 'true'
        Reject { Test-PixelProbeRun $run } 'Invalid ProbePixels'
    }
    Reject { New-UnrealSuitePlan $sample @('All') -ProbePixels } 'ProbePixels requires'
    Reject { New-UnrealSuitePlan $sample @('viewpresent','movepresent') -ProbePixels } 'ProbePixels requires'
    Reject { New-UnrealSuitePlan $sample @('ViewPresent') -ProbePixels } 'ProbePixels requires'
    Reject { New-UnrealSuitePlan $sample @('victory') -ProbePixels } 'ProbePixels requires'
    $view = $registry.Suites | Where-Object Name -eq 'viewpresent'
    foreach ($hostName in 'Offscreen','Editor') {
        $view.Host = $hostName
        $registry | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path
        Reject { New-UnrealSuitePlan $sample @('viewpresent') -ProbePixels } 'ProbePixels requires'
    }
    $view.Host = 'Viewport'
    $turn = $registry.Suites | Where-Object Name -eq 'turnpresent'
    $view.Cases,$turn.Cases = $turn.Cases,$view.Cases
    $registry | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path
    Reject { New-UnrealSuitePlan $sample @('viewpresent') -ProbePixels } 'ProbePixels requires'
    $view.Cases,$turn.Cases = $turn.Cases,$view.Cases
    $view.Cases += 'UEgame.B05.World.Other'
    $registry | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path
    Reject { New-UnrealSuitePlan $sample @('viewpresent') -ProbePixels } 'ProbePixels requires'
    $registry = Get-Content -Raw -LiteralPath (Join-Path $repo 'Validation/Cases/UnrealSuites.json') | ConvertFrom-Json
    'PixelProbePlanning=Passed'
    $write = $registry.Suites | Where-Object Name -eq 'ColdStart'
    $write.Cases=@($write.Cases[1])
    $registry | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path
    Reject { New-UnrealSuitePlan $sample @('ColdStart') } 'Invalid restart pair'
    $write.Cases=@('UEgame.WorldScenario.B14.BootstrapViewportInput')
    $registry | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path
    Reject { New-UnrealSuitePlan $sample @('ColdStart') } 'Invalid or duplicate'
} $root $sample
'NativeSuitePlanning=Passed'

$delivery = Import-Module (Join-Path $PSScriptRoot 'ValidationDelivery.psm1') -PassThru
& $delivery {
    $restart = 'B12.Checkpoint.ProcessRestart'
    $world = 'B14.BootstrapViewportInput'
    Assert-DeliveryWorldCases @($world, $restart)
    foreach ($cases in @(@(), @($restart), @($restart,$restart), @($world,$world))) {
        $rejected = $false
        try { Assert-DeliveryWorldCases $cases } catch {
            if ($_.Exception.Message -notmatch 'D3D12 world case|Invalid or duplicate UE case') { throw }
            $rejected = $true
        }
        if (!$rejected) { throw 'Non-world or duplicate delivery plan accepted.' }
    }
    $plan = @{RunId='invalid'; EngineRoot=''; CoreCases=@('B01.Session.WorldReady'); WorldCases=@($restart)}
    try { Complete-DeliveryStages '' '' $plan @{Status='Passed'} } catch {
        if ($_.Exception.Message -notmatch 'D3D12 world case') { throw }
        return
    }
    throw 'A resumed plan must not count checkpoint processes as a D3D12 world.'
}
'DeliveryWorldCases=Passed'

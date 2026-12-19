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

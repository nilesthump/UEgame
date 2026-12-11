#Requires -Version 7.2
<#
.SYNOPSIS
Run a selected core case plan on local WSL, or exchange a request and evidence with a Linux host.
.EXAMPLE
./Scripts/Validation/Invoke-Validation.ps1 -Mode RequestLinux
On the Linux checkout run cmake -DREQUEST=/path/to/request.json -P Scripts/Validation/Run-LinuxCore.cmake.
Transfer .build/validation-linux/<run> and use -Mode ImportLinux -RunId <run> -Bundle <directory>.
#>
[CmdletBinding()]
param(
    [ValidateSet('RunLinux','RequestLinux','ImportLinux')] [string] $Mode='RunLinux',
    [string] $CasePlan=(Join-Path $PSScriptRoot '../../Validation/Cases/B01.Core.json'),
    [string] $RunId,
    [string] $Bundle
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationOrchestrator.psm1')
$repo=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
if ($Mode -eq 'ImportLinux') {
    if (!$RunId -or !$Bundle) { throw 'ImportLinux requires RunId and Bundle.' }
} else {
    if ($RunId -or $Bundle) { throw 'Use ImportLinux for an existing validation request.' }
    $cases=Get-Content -LiteralPath $CasePlan -Raw | ConvertFrom-Json
    $RunId=New-ValidationPlan $repo $cases
}
$result=Invoke-ValidationStage -Root $repo -RunId $RunId -Mode $Mode -Bundle $Bundle
$result | ConvertTo-Json -Depth 12
if ($result.LinuxCore.Status -in 'Failed','Blocked') { exit 1 }

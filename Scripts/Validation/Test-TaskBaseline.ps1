#Requires -Version 5.1
# Exercise the task-mode baseline without changing the checkout or any Git refs.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$checkScript = Join-Path $PSScriptRoot 'Invoke-RepositoryChecks.ps1'
$task = 'spec/tasks/001-causal-prototype/TASKS.md'
$fixtureFiles = @(
    'AGENTS.md', 'CLAUDE.md', 'README.md', '.github/workflows/repository-checks.yml',
    'spec/governance/WORKFLOW.md', 'spec/governance/WRITE_SCOPE.md', 'spec/governance/VALIDATION.md',
    'spec/governance/DIRECTORY.md', 'spec/governance/BRANCH_RULES.md', 'spec/governance/validation.json',
    'spec/architecture/WORKING.json', 'spec/progress/CURRENT.md', 'spec/evidence/evidence.md',
    'spec/releases/README.md', 'spec/releases/state.json', 'spec/releases/0.1.0/PLAN.md',
    'spec/contracts/narrative/TEXT-SOURCE.md', 'spec/contracts/narrative/TEXT.csv',
    'spec/contracts/art/README.md', $task
)
$temporaryRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$fixtureName = 'UEgame-TaskBaseline-' + [Guid]::NewGuid().ToString('N')
$fixture = Join-Path $temporaryRoot $fixtureName

function Assert-BaselineResult {
    param([int] $ExpectedCode, [string] $ExpectedLine)
    $lines = @(& $checkScript -Root $fixture)
    if ($LASTEXITCODE -ne $ExpectedCode -or $lines -notcontains $ExpectedLine) {
        throw ('Expected exit {0} and "{1}". Actual exit {2}, output: {3}' -f
            $ExpectedCode, $ExpectedLine, $LASTEXITCODE, ($lines -join [Environment]::NewLine))
    }
}

try {
    foreach ($relative in $fixtureFiles) {
        $path = Join-Path $fixture $relative
        [void] [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        $content = if ($relative -eq 'spec/releases/state.json') {
            '{"targetVersion":"0.1.0","onlineVersion":null,"onlineTag":null,"status":"unreleased"}'
        } elseif ($relative.EndsWith('.json')) { '{}' } else { 'fixture' }
        [IO.File]::WriteAllText($path, $content)
    }
    # No branch, fixed workspaces, or routing configuration exists in this fixture.
    Assert-BaselineResult 0 'RepositoryBaseline=Passed'
    $taskPath = Join-Path $fixture $task
    [IO.File]::WriteAllText($taskPath, ' ')
    Assert-BaselineResult 1 ('FAIL: Empty required document: ' + $task)
    Remove-Item -LiteralPath $taskPath
    Assert-BaselineResult 1 ('FAIL: Missing required document: ' + $task)
    Write-Output 'TaskBaseline.CasesPassed=3'
}
finally {
    if (Test-Path -LiteralPath $fixture) {
        $resolved = (Resolve-Path -LiteralPath $fixture).ProviderPath
        if ([IO.Path]::GetFullPath($resolved) -ne [IO.Path]::GetFullPath((Join-Path $temporaryRoot $fixtureName))) {
            throw 'Unexpected fixture path.'
        }
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

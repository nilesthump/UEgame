#Requires -Version 7.0
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'ValidationEvidence.psm1') -Force

$fixture = [IO.Path]::GetTempFileName()
$caseA = '<testcase name="Case.A" status="run"><properties/><system-out>Case.A=Passed</system-out></testcase>'
$caseB = $caseA.Replace('Case.A', 'Case.B')
$valid = '<testsuite tests="2" failures="0" disabled="0" skipped="0">' + $caseA + $caseB + '</testsuite>'
$expected = @('Case.B', 'Case.A')

function Assert-Rejected {
    param([string] $Name, [string] $Xml, [string[]] $Plan = $expected)
    [IO.File]::WriteAllText($fixture, $Xml)
    $leaked = [Collections.Generic.List[object]]::new()
    try {
        Read-CTestReport -LiteralPath $fixture -ExpectedCaseId $Plan | ForEach-Object { $leaked.Add($_) }
    }
    catch {
        if ($leaked.Count -ne 0) { throw "Partial success returned before rejection: $Name" }
        Write-Output "Rejected: $Name"
        return
    }
    throw "Accepted invalid input: $Name"
}

try {
    [IO.File]::WriteAllText($fixture, $valid)
    $cases = @(Read-CTestReport -LiteralPath $fixture -ExpectedCaseId $expected)
    if ($cases.Count -ne 2 -or $cases[0].CaseId -cne 'Case.A' -or
        $cases[1].NativeStatus -cne 'run' -or $cases[1].Output -cne 'Case.B=Passed') {
        throw 'Failed to read both native case records.'
    }
    Assert-Rejected 'empty plan' $valid @()
    Assert-Rejected 'duplicate plan' $valid @('Case.A', 'Case.B', 'Case.B')
    Assert-Rejected 'missing planned case' $valid @('Case.A', 'Case.B', 'Case.C')
    Assert-Rejected 'unexpected case' $valid @('Case.A')
    Assert-Rejected 'case-sensitive identity' $valid @('case.a', 'Case.B')
    Assert-Rejected 'duplicate report case' ($valid.Replace($caseB, $caseA))
    Assert-Rejected 'zero executions' '<testsuite tests="0" failures="0" disabled="0" skipped="0"/>'
    Assert-Rejected 'discovery listing' '{"kind":"ctestInfo","tests":[{"name":"Case.A"}]}'
    Assert-Rejected 'conflicting count' ($valid.Replace('tests="2"', 'tests="1"'))
    Assert-Rejected 'missing counter' ($valid.Replace('disabled="0"', ''))
    Assert-Rejected 'suite failure' ($valid.Replace('failures="0"', 'failures="1"'))
    Assert-Rejected 'unknown case status' ($valid.Replace('status="run"', 'status="other"'))
    Assert-Rejected 'case failure' ($valid.Replace('</testcase>', '<failure/></testcase>'))
    Assert-Rejected 'skipped case' ($valid.Replace('</testcase>', '<skipped/></testcase>'))
    Assert-Rejected 'missing check output' ($valid.Replace('Case.B=Passed', ''))
    Assert-Rejected 'runner failure' ($valid.Replace('Case.B=Passed', 'Case.B=Failed'))
    Assert-Rejected 'another case succeeded' ($valid.Replace('Case.B=Passed', 'Case.A=Passed'))
    Assert-Rejected 'placeholder output' ($valid.Replace('Case.B=Passed', 'tests discovered'))
    Assert-Rejected 'conflicting outcomes' ($valid.Replace('Case.B=Passed', "Case.B=Failed`nCase.B=Passed"))
    Assert-Rejected 'duplicate outcomes' ($valid.Replace('Case.B=Passed', "Case.B=Passed`nCase.B=Passed"))
    Assert-Rejected 'nested output element' ($valid.Replace('Case.B=Passed', '<data>Case.B=Passed</data>'))
    Assert-Rejected 'truncated XML' ($valid.Replace('</testsuite>', ''))
    [IO.File]::Delete($fixture)
    try {
        Read-CTestReport -LiteralPath $fixture -ExpectedCaseId $expected | Out-Null
    } catch [System.Management.Automation.ItemNotFoundException] {
        Write-Output 'Rejected: missing report'
        Write-Output 'CTestReportChecks=Passed'
        return
    }
    throw 'Accepted missing report.'
}
finally {
    [IO.File]::Delete($fixture)
}

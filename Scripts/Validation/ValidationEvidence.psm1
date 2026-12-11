#Requires -Version 7.0
Set-StrictMode -Version Latest

function Read-CTestReport {
    <#
    .SYNOPSIS
    Read a CTest 3.28 core execution report against the CaseIds selected before execution.
    .DESCRIPTION
    Returns the native case records after validating the whole report. A caller
    must also validate discovery, process and build identity to accept a stage.
    #>
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [string] $LiteralPath,
        [Parameter(Mandatory)] [string[]] $ExpectedCaseId
    )

    $remaining = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($id in $ExpectedCaseId) {
        if ([string]::IsNullOrWhiteSpace($id) -or !$remaining.Add($id)) {
            throw "Empty or duplicate planned CaseId '$id'."
        }
    }

    $path = (Get-Item -LiteralPath $LiteralPath -ErrorAction Stop).FullName
    $document = [xml]::new()
    $reader = [Xml.XmlReader]::Create($path, [Xml.XmlReaderSettings]::new())
    try { $document.Load($reader) } finally { $reader.Dispose() }
    $suite = $document.SelectSingleNode('/testsuite')
    if ($null -eq $suite -or $null -ne $suite.SelectSingleNode('*[not(self::testcase)]')) {
        throw 'Expected a CTest execution testsuite containing testcase records.'
    }
    $cases = $suite.SelectNodes('testcase')
    if ($cases.Count -eq 0 -or $suite.GetAttribute('tests') -cne [string]$cases.Count) {
        throw 'Empty CTest report or inconsistent test count.'
    }
    foreach ($counter in 'failures', 'disabled', 'skipped') {
        if ($suite.GetAttribute($counter) -cne '0') {
            throw "CTest report has missing or nonzero '$counter'."
        }
    }
    if ($suite.HasAttribute('errors') -and $suite.GetAttribute('errors') -cne '0') {
        throw 'CTest report contains suite errors.'
    }

    $results = foreach ($case in $cases) {
        $id = $case.GetAttribute('name')
        if (!$remaining.Remove($id)) {
            throw "Unexpected or repeated CTest CaseId '$id'."
        }
        $status = $case.GetAttribute('status')
        if ($status -cne 'run' -or $null -ne $case.SelectSingleNode('*[not(self::properties or self::system-out)]')) {
            throw "Case '$id' has an unsuccessful or unrecognized CTest record (status '$status')."
        }
        $output = $case.SelectNodes('system-out')
        if ($output.Count -ne 1 -or $null -ne $output[0].SelectSingleNode('*')) {
            throw "Missing or ambiguous core check output for '$id'."
        }
        # experiment_core_checks writes exactly one CaseId=result record per invocation.
        $nativeText = $output[0].InnerText
        $record = $nativeText.TrimEnd([char[]]"`r`n")
        if (![string]::Equals($record, "$id=Passed", [StringComparison]::Ordinal)) {
            throw "Core check output does not confirm success for '$id'."
        }
        [pscustomobject]@{ CaseId = $id; NativeStatus = $status; Output = $nativeText }
    }
    if ($remaining.Count -ne 0) {
        throw "Missing CTest cases: $($remaining -join ', ')."
    }
    $results
}

Export-ModuleMember -Function Read-CTestReport

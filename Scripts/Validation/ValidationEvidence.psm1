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

function Get-ValidationPath {
    # Reject redirects in every ancestor. All evidence writes use a new owned directory.
    param([Parameter(Mandatory)] [string] $Path)
    $full = [IO.Path]::GetFullPath($Path)
    $parent = $full
    while ($parent) {
        if (Test-Path -LiteralPath $parent) {
            $entry = Get-Item -LiteralPath $parent -Force -ErrorAction Stop
            if (($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Linked validation path: $parent"
            }
        }
        $parent = [IO.Path]::GetDirectoryName($parent)
    }
    $full
}

function Get-LinuxCoreInputs {
    param([Parameter(Mandatory)] [string] $Root)
    $files = @('CMakeLists.txt', 'Scripts/Validation/Run-LinuxCore.cmake')
    foreach ($dir in 'Tests/Shared','Tests/ExperimentCore','Source/UEgame/Private/ExperimentCore','Source/UEgame/Private/Contracts') {
        $start = Get-ValidationPath (Join-Path $Root $dir)
        $files += @(Get-ChildItem -LiteralPath $start -Force -Recurse -File -ErrorAction Stop |
            ForEach-Object { [IO.Path]::GetRelativePath($Root, $_.FullName).Replace('\','/') })
    }
    $result = [ordered]@{}
    foreach ($file in $files | Sort-Object -CaseSensitive) {
        $path = Get-ValidationPath (Join-Path $Root $file)
        $result.Add($file, (Get-FileHash -LiteralPath $path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant())
    }
    $result
}

function Read-LinuxCoreEvidence {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [string] $RequestPath,
        [Parameter(Mandatory)] [string] $Bundle,
        [Parameter(Mandatory)] [string] $ImportDirectory
    )
    $ErrorActionPreference = 'Stop'
    $request = Get-Content -LiteralPath $RequestPath -Raw | ConvertFrom-Json -AsHashtable
    $responsePath = Get-ValidationPath (Join-Path $Bundle 'response.json')
    $response = Get-Content -LiteralPath $responsePath -Raw | ConvertFrom-Json -AsHashtable
    $digest = (Get-FileHash -LiteralPath $RequestPath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($response.RunId -cne $request.RunId -or $response.RequestDigest -cne $digest) {
        throw 'Linux response identifies a different request.'
    }
    $steps = @('machine','compiler','cmake','ctest','configure','build','discovery','execution')
    $required = @('os-release','execution.xml','compile_commands.json','experiment_core_checks','libexperiment_core.a')
    foreach ($step in $steps) { $required += "$step.out", "$step.err", "$step.exit" }
    if ($response.Files.Count -ne $required.Count) { throw 'Unexpected Linux evidence inventory.' }
    $dest = Get-ValidationPath $ImportDirectory
    [void](New-Item -ItemType Directory -Path $dest -ErrorAction Stop)
    foreach ($name in $required) {
        $source = Get-ValidationPath (Join-Path $Bundle $name)
        $target = Join-Path $dest $name
        [IO.File]::Copy($source, $target, $false)
        $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -cne $response.Files[$name]) { throw "Linux evidence bytes differ: $name" }
    }
    # Store the inspected response values, with the imported immutable evidence.
    $response | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $dest 'response.json') -Encoding utf8NoBOM
    foreach ($step in $steps) {
        if ((Get-Content -LiteralPath (Join-Path $dest "$step.exit") -Raw).Trim() -cne '0') {
            throw "Linux stage failed: $step"
        }
    }
    $os = Get-Content -LiteralPath (Join-Path $dest 'os-release')
    if ($os -cnotcontains 'ID=ubuntu' -or $os -cnotcontains 'VERSION_ID="24.04"') { throw 'Wrong Linux distribution.' }
    $versions = [ordered]@{}
    foreach ($tool in @{ machine='^x86_64$'; compiler='^13\.[0-9]+\.[0-9]+$'; cmake='^cmake version 3\.28\.[0-9]+$'; ctest='^ctest version 3\.28\.[0-9]+$' }.GetEnumerator()) {
        $line = Get-Content -LiteralPath (Join-Path $dest "$($tool.Key).out") -TotalCount 1
        if ($line -cnotmatch $tool.Value) { throw "Incompatible $($tool.Key) $line." }
        $versions.Add($tool.Key, $line)
    }
    if ($response.ExecutableSha256 -cne $response.Files['experiment_core_checks'] -or
        $response.LibrarySha256 -cne $response.Files['libexperiment_core.a']) { throw 'Build artifact identity mismatch.' }
    foreach ($artifact in 'experiment_core_checks','libexperiment_core.a','build.out','configure.out','execution.out') {
        if ((Get-Item -LiteralPath (Join-Path $dest $artifact)).Length -eq 0) { throw "Empty build evidence: $artifact" }
    }
    $commands = @(Get-Content -LiteralPath (Join-Path $dest 'compile_commands.json') -Raw | ConvertFrom-Json)
    if ($commands.Count -eq 0) { throw 'No compilation records.' }
    $buildPath = [string]$commands[0].directory
    $suffix = "/.build/validation-linux/$($request.RunId)/build"
    if (!$buildPath.EndsWith($suffix, [StringComparison]::Ordinal)) { throw 'Compiler records belong to a different run.' }
    $repo = $buildPath.Substring(0, $buildPath.Length - $suffix.Length)
    $units = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($file in $request.Inputs.Keys) {
        if ($file -clike 'Source/UEgame/Private/ExperimentCore/src/*.cpp' -or $file -ceq 'Tests/ExperimentCore/main.cpp') {
            [void]$units.Add("$repo/$file")
        }
        $include = 'Source/UEgame/Private/ExperimentCore/include/'
        if ($file.StartsWith($include, [StringComparison]::Ordinal) -and $file.EndsWith('.h')) {
            $probe = $file.Substring($include.Length) -creplace '[^A-Za-z0-9_]', '_'
            [void]$units.Add("$buildPath/$probe.cpp")
        }
    }
    foreach ($unit in $commands) {
        if ($unit.directory -cne $buildPath -or !$units.Remove($unit.file)) { throw 'Unexpected translation unit in Linux build.' }
    }
    if ($units.Count) { throw "Missing core/header compilation: $($units -join ', ')." }
    $discovery = Get-Content -LiteralPath (Join-Path $dest 'discovery.out') -Raw | ConvertFrom-Json
    if ($discovery.kind -cne 'ctestInfo' -or $discovery.version.major -ne 1) { throw 'Unknown CTest discovery format.' }
    $expected = [Collections.Generic.HashSet[string]]::new([string[]]$request.ExpectedCaseId, [StringComparer]::Ordinal)
    foreach ($case in $discovery.tests) {
        if (!$expected.Remove($case.name) -or $case.command.Count -ne 2 -or
            $case.command[0] -cne "$buildPath/experiment_core_checks" -or $case.command[1] -cne $case.name) {
            throw "Unexpected discovery or executable binding: $($case.name)"
        }
    }
    if ($expected.Count) { throw "Missing discovered cases: $($expected -join ', ')" }
    $cases = @(Read-CTestReport -LiteralPath (Join-Path $dest 'execution.xml') -ExpectedCaseId $request.ExpectedCaseId)
    [pscustomobject]@{ RunId=$request.RunId; BuildId=$response.ExecutableSha256; Versions=$versions; Cases=$cases; Evidence=$dest }
}

Export-ModuleMember -Function Read-CTestReport, Get-ValidationPath, Get-LinuxCoreInputs, Read-LinuxCoreEvidence

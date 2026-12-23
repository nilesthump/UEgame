#Requires -Version 7.2
Set-StrictMode -Version Latest

function Read-Counter($Value,[string]$Name,[long]$Minimum=0,[long]$Maximum=[long]::MaxValue) {
    $number = 0L
    if (($Value -isnot [string] -and $Value -isnot [long] -and $Value -isnot [int] -and
        $Value -isnot [uint32] -and $Value -isnot [uint64]) -or
        "$Value" -cnotmatch '^[0-9]+\z' -or ![long]::TryParse("$Value",[ref]$number) -or
        $number -lt $Minimum -or $number -gt $Maximum) { throw "Invalid $Name." }
    $number
}

<#
.SYNOPSIS
Match closed Present() intervals to a previously recorded PresentMon 1.8 -qpc_time CSV.
.DESCRIPTION
Intervals must have distinct FrameId values and disjoint [BeginQpc, EndQpc] ranges
on the same machine and QPC clock as the trace. Use the recorded QPC frequency.
Select a process, never a nearest frame. Read Frames only with overall Status Matched.
DisplayedQpc uses QPCTime plus msUntilDisplayed converted to the nearest tick.
QuantizationMs includes half the last printed decimal place and half a QPC tick.
It excludes ETW timing, clock capture, lost events, composition and display error.
Even a unique association proves neither visible content nor input latency.
PresentMon can omit the first present of each chain. Missing frames stay missing.
.EXAMPLE
Read-PresentMonFrames -CsvPath .\present.csv -ProcessId 1536 -QpcFrequency 10000000 -Intervals @(@{FrameId=71;BeginQpc=100123;EndQpc=100355})
.LINK
https://github.com/GameTechDev/PresentMon/blob/v1.8.0/PresentMon/CsvOutput.cpp
#>
function Read-PresentMonFrames {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$CsvPath,
        [Parameter(Mandatory)][AllowNull()]$ProcessId,
        [Parameter(Mandatory)][AllowNull()]$QpcFrequency,
        [Parameter(Mandatory)][AllowEmptyCollection()][AllowNull()][object[]]$Intervals
    )
    $ErrorActionPreference='Stop'
    $frames=[Collections.Generic.List[object]]::new()
    $diagnostics=[Collections.Generic.List[string]]::new()
    $result=[pscustomobject]@{
        Status='Invalid'; CsvPath=$CsvPath; ProcessId=$ProcessId; QpcFrequency=$QpcFrequency
        SwapChainAddress=$null; Frames=$frames; Diagnostics=$diagnostics
        OtherProcessRows=0; OutsideIntervalRows=0
        Limitations='ETW estimate only. Quantization excludes capture error, lost events, composition and panel timing. Verify input, clock and visible content separately.'
    }
    $reader=$null
    try {
        $process=Read-Counter $ProcessId ProcessId 1 ([uint32]::MaxValue)
        $frequency=Read-Counter $QpcFrequency QpcFrequency 1
        if (!$Intervals -or !$Intervals.Count) { throw 'No frame intervals.' }
        $ids=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($item in $Intervals) {
            $id=$item.FrameId
            if ($id -isnot [string]) { $null=Read-Counter $id FrameId }
            if ([string]::IsNullOrWhiteSpace("$id") -or !$ids.Add("$id")) { throw 'Empty or duplicate FrameId.' }
            $begin=Read-Counter $item.BeginQpc BeginQpc
            $end=Read-Counter $item.EndQpc EndQpc $begin
            $frames.Add([pscustomobject]@{FrameId=$id; BeginQpc=$begin; EndQpc=$end; Status='Invalid'
                Rows=[Collections.Generic.List[object]]::new(); PresentQpc=$null; MsUntilDisplayed=$null
                DisplayedQpc=$null; QuantizationMs=$null})
        }
        $ordered=@($frames | Sort-Object BeginQpc)
        for ($i=1;$i -lt $ordered.Count;++$i) {
            if ($ordered[$i].BeginQpc -le $ordered[$i-1].EndQpc) { throw 'Overlapping closed QPC intervals.' }
        }
        $starts=[long[]]$ordered.BeginQpc
        $chains=@{}
        $allChains=@{}
        $reader=[Microsoft.VisualBasic.FileIO.TextFieldParser]::new((Get-Item -LiteralPath $CsvPath).FullName)
        $reader.SetDelimiters(',')
        $reader.TrimWhiteSpace=$false
        if ($reader.EndOfData) { throw 'Empty CSV.' }
        $header=$reader.ReadFields()
        $index=@{}
        for ($i=0;$i -lt $header.Count;++$i) {
            $name=$header[$i]
            if ([string]::IsNullOrWhiteSpace($name) -or $index.ContainsKey($name)) { throw 'Invalid or duplicate CSV header.' }
            $index[$name]=$i
        }
        foreach ($name in 'ProcessID','SwapChainAddress','Dropped','msUntilDisplayed','QPCTime') {
            if (!$index.ContainsKey($name)) { throw "Missing CSV column $name." }
        }
        while (!$reader.EndOfData) {
            $line=$reader.LineNumber
            $fields=$reader.ReadFields()
            if ($fields.Count -ne $header.Count) { throw "Column count mismatch on line $line." }
            $owner=Read-Counter $fields[$index.ProcessID] "ProcessID on line $line" 1 ([uint32]::MaxValue)
            if ($owner -ne $process) { ++$result.OtherProcessRows; continue }
            $qpc=Read-Counter $fields[$index.QPCTime] "QPCTime on line $line" 1
            $address=$fields[$index.SwapChainAddress]
            if ($address -notmatch '^0x[0-9a-f]{1,16}\z' -or $address -match '^0x0+\z') {
                throw "Invalid swap chain on line $line."
            }
            $chain='0x{0:X16}' -f [Convert]::ToUInt64($address.Substring(2),16)
            $allChains[$chain]=$true
            $slot=[array]::BinarySearch($starts,$qpc)
            if ($slot -lt 0) { $slot=(-bnot $slot)-1 }
            if ($slot -lt 0 -or $qpc -gt $ordered[$slot].EndQpc) { ++$result.OutsideIntervalRows; continue }
            $chains[$chain]=$true
            $raw=$fields[$index.msUntilDisplayed]
            $dropped=$fields[$index.Dropped]
            $row=[ordered]@{Line=$line; ProcessId=$owner; QPCTime=$qpc; SwapChainAddress=$chain
                Dropped=$dropped; MsUntilDisplayed=$raw}
            foreach ($name in 'Application','Runtime','PresentMode','AllowsTearing') {
                if ($index.ContainsKey($name)) { $row[$name]=$fields[$index[$name]] }
            }
            $ordered[$slot].Rows.Add($row)
            if ($dropped -cnotmatch '^[01]\z' -or $raw -cnotmatch '^[0-9]+(?:\.[0-9]{1,14})?\z') {
                throw "Invalid Dropped or msUntilDisplayed on line $line."
            }
        }
        if ($allChains.Count -gt 1) { $diagnostics.Add("Multiple process swap chains in CSV — $($allChains.Keys -join ', ')") }
        if ($chains.Count -eq 1) { $result.SwapChainAddress=@($chains.Keys)[0] }
        if ($chains.Count -gt 1) { $diagnostics.Add('Selected intervals span multiple swap chains.') }
        foreach ($frame in $frames) {
            $rows=$frame.Rows
            if (!$rows.Count) { $frame.Status='Missing' }
            elseif ($rows.Count -gt 1) { $frame.Status='Ambiguous' }
            elseif ($rows[0].Dropped -eq '1') { $frame.Status='Dropped' }
            elseif ($chains.Count -ne 1) { $frame.Status='ChainConflict' }
            else {
                $raw=$rows[0].MsUntilDisplayed
                $frame.PresentQpc=$rows[0].QPCTime
                $frame.MsUntilDisplayed=[decimal]::Parse($raw,[cultureinfo]::InvariantCulture)
                $ticks=[decimal]::Round($frame.MsUntilDisplayed*$frequency/1000D,0)
                if ($ticks -le 0) { $frame.Status='NoDisplay' }
                else {
                    $frame.DisplayedQpc=[long]($ticks+$frame.PresentQpc)
                    $precision=if ($raw.Contains('.')) { $raw.Length-$raw.IndexOf('.')-1 } else { 0 }
                    $frame.QuantizationMs=500.0/$frequency+0.5*[math]::Pow(10,-$precision)
                    $frame.Status='Matched'
                }
            }
            if ($frame.Status -ne 'Matched') { $diagnostics.Add("Frame $($frame.FrameId) — $($frame.Status), $($rows.Count) candidates.") }
        }
        # A single chain cannot establish a first displayed frame if the
        # timestamp order is reversed or two frames share one display tick.
        $previous=$null
        foreach ($frame in $ordered) {
            if ($null -eq $frame.DisplayedQpc) { continue }
            if ($previous -and $frame.DisplayedQpc -le $previous.DisplayedQpc) {
                $previous.Status=$frame.Status='DisplayOrderConflict'
                $diagnostics.Add("Conflicting display order for frames $($previous.FrameId) and $($frame.FrameId).")
            }
            $previous=$frame
        }
        $result.Status=if ($frames.Status -cne 'Matched') {'Incomplete'} else {'Matched'}
    } catch {
        $diagnostics.Add($_.Exception.Message)
    } finally {
        if ($reader) { $reader.Dispose() }
    }
    $result
}

Export-ModuleMember -Function Read-PresentMonFrames

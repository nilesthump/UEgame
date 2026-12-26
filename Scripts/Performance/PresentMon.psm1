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

function Get-DisplayQpc([long]$Qpc,[decimal]$Delay,[long]$Frequency) {
    $ticks=[decimal]::Round($Delay*$Frequency/1000D,0)
    if ($ticks -le 0) { return 0L }
    [long]($ticks+$Qpc)
}

# Keep the gap diagnostic independent of the interval match. Each endpoint
# must be strictly ordered against every earlier and later event on its chain.
function Set-DisplayOrder($Timeline,$Matched,[long]$Frequency,$Diagnostics) {
    $maxPresent=$maxDisplay=0L
    foreach ($event in $Timeline) {
        $event.Ordered=$event.Qpc -gt $maxPresent -and $event.Display -gt $maxDisplay
        $maxPresent=[math]::Max($maxPresent,$event.Qpc)
        $maxDisplay=[math]::Max($maxDisplay,$event.Display)
    }
    $minPresent=$minDisplay=[long]::MaxValue
    $next=$null
    for ($i=$Timeline.Count-1;$i -ge 0;--$i) {
        $event=$Timeline[$i]
        $unique=$event.Ordered -and $event.Qpc -lt $minPresent -and $event.Display -lt $minDisplay
        $frame=$Matched[$event.Line]
        if ($frame -and !$unique) {
            # A bad gap alone proves nothing. Only reject a selected row if
            # another known display contradicts its actual present QPC order.
            # Scan for a witness only on the exceptional path (out-of-order
            # CSV rows, ties or inversions), never for ordinary valid samples.
            foreach ($other in $Timeline) {
                if (!$other.Display) { continue }
                if (($other.Qpc -lt $event.Qpc -and $other.Display -ge $event.Display) -or
                    ($other.Qpc -gt $event.Qpc -and $other.Display -le $event.Display)) {
                    $frame.Status='DisplayOrderConflict'
                    $frame.OrderConflictLine=$other.Line
                    $Diagnostics.Add("Frame $($frame.FrameId) — conflicting display order on lines $($event.Line) and $($other.Line).")
                    break
                }
            }
        } elseif ($frame -and $next) {
            $frame.NextDisplayLine=$next.Line
            $frame.NextDisplayedQpc=$next.Display
            $frame.NextDisplayGapMs=($next.Display-$event.Display)*1000D/$Frequency
        }
        $next=if ($unique) { $event } else { $null }
        $minPresent=[math]::Min($minPresent,$event.Qpc)
        if ($event.Display) { $minDisplay=[math]::Min($minDisplay,$event.Display) }
    }
}

<#
.SYNOPSIS
Match closed Present() intervals to a previously recorded PresentMon 1.8 -qpc_time CSV.
.DESCRIPTION
Intervals must have distinct FrameId values and disjoint [BeginQpc, EndQpc] ranges
on the same machine and QPC clock as the trace. Use the recorded QPC frequency.
Select a process, never a nearest frame. Read Frames only with overall Status Matched.
DisplayedQpc uses QPCTime plus msUntilDisplayed converted to the nearest tick.
NextDisplayGapMs measures the interval to the next unambiguous, non-dropped
display estimate for this PID and swap chain, even outside selected intervals.
Missing or uncertain successors stay null. An observed display
order conflict involving a selected row (even with an unselected row) makes
that frame DisplayOrderConflict and the association Incomplete.
OrderConflictLine identifies a conflicting CSV row. A gap cannot establish pixel visibility.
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
                DisplayedQpc=$null; QuantizationMs=$null; OrderConflictLine=$null
                NextDisplayLine=$null; NextDisplayedQpc=$null; NextDisplayGapMs=$null})
        }
        $ordered=@($frames | Sort-Object BeginQpc)
        for ($i=1;$i -lt $ordered.Count;++$i) {
            if ($ordered[$i].BeginQpc -le $ordered[$i-1].EndQpc) { throw 'Overlapping closed QPC intervals.' }
        }
        $starts=[long[]]$ordered.BeginQpc
        $chains=@{}
        $timelines=@{}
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
            if (!$timelines.ContainsKey($chain)) { $timelines[$chain]=[Collections.Generic.List[object]]::new() }
            $raw=$fields[$index.msUntilDisplayed]
            $dropped=$fields[$index.Dropped]
            $valid=$dropped -cmatch '^[01]\z' -and $raw -cmatch '^[0-9]+(?:\.[0-9]{1,14})?\z'
            # Skip explicit drops. An unknown display time breaks adjacency
            # without turning an unselected row into a fatal parse error.
            if ($dropped -cne '1') {
                $display=0L
                if ($valid) {
                    try {
                        $delay=[decimal]::Parse($raw,[cultureinfo]::InvariantCulture)
                        $display=Get-DisplayQpc $qpc $delay $frequency
                    } catch { $display=0L }
                }
                $timelines[$chain].Add(@{Line=$line;Qpc=$qpc;Display=$display;Ordered=$false})
            }
            $slot=[array]::BinarySearch($starts,$qpc)
            if ($slot -lt 0) { $slot=(-bnot $slot)-1 }
            if ($slot -lt 0 -or $qpc -gt $ordered[$slot].EndQpc) { ++$result.OutsideIntervalRows; continue }
            $chains[$chain]=$true
            $row=[ordered]@{Line=$line; ProcessId=$owner; QPCTime=$qpc; SwapChainAddress=$chain
                Dropped=$dropped; MsUntilDisplayed=$raw; SyncInterval=$null; AllowsTearing=$null}
            foreach ($name in 'Application','Runtime','PresentMode','SyncInterval','AllowsTearing') {
                if ($index.ContainsKey($name)) { $row[$name]=$fields[$index[$name]] }
            }
            $ordered[$slot].Rows.Add($row)
            if (!$valid) {
                throw "Invalid Dropped or msUntilDisplayed on line $line."
            }
        }
        if ($timelines.Count -gt 1) { $diagnostics.Add("Multiple process swap chains in CSV — $($timelines.Keys -join ', ')") }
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
                $display=Get-DisplayQpc $frame.PresentQpc $frame.MsUntilDisplayed $frequency
                if (!$display) { $frame.Status='NoDisplay' }
                else {
                    $frame.DisplayedQpc=$display
                    $precision=if ($raw.Contains('.')) { $raw.Length-$raw.IndexOf('.')-1 } else { 0 }
                    $frame.QuantizationMs=500.0/$frequency+0.5*[math]::Pow(10,-$precision)
                    $frame.Status='Matched'
                }
            }
            if ($frame.Status -ne 'Matched') { $diagnostics.Add("Frame $($frame.FrameId) — $($frame.Status), $($rows.Count) candidates.") }
        }
        $matched=@{}
        foreach ($frame in $frames) {
            if ($frame.Status -eq 'Matched') { $matched[$frame.Rows[0].Line]=$frame }
        }
        if ($matched.Count) { Set-DisplayOrder $timelines[$result.SwapChainAddress] $matched $frequency $diagnostics }
        $result.Status=if ($frames.Status -cne 'Matched') {'Incomplete'} else {'Matched'}
    } catch {
        $diagnostics.Add($_.Exception.Message)
    } finally {
        if ($reader) { $reader.Dispose() }
    }
    $result
}

Export-ModuleMember -Function Read-PresentMonFrames

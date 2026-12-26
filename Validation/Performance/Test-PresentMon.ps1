#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
Import-Module (Join-Path $root 'Scripts/Performance/PresentMon.psm1')
$dir=Join-Path $root ('.build/test-presentmon/'+[guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $dir)
# Synthetic data only. No process, ETW session or game is started here.
$header='Application,ProcessID,SwapChainAddress,Runtime,SyncInterval,PresentFlags,Dropped,TimeInSeconds,msInPresentAPI,msBetweenPresents,AllowsTearing,PresentMode,msUntilRenderComplete,msUntilDisplayed,msBetweenDisplayChange,QPCTime'
$first='UEgame.exe,42,0x000000000000000A,DXGI,0,0,0,1,0,10,0,Composed: Flip,0.8,2.25000000000000,0,100'
$second=$first.Replace(',100',',210').Replace('2.25000000000000','61.00000000000000')
$other=$first.Replace(',42,',',142,').Replace('000A,','000B,')
$chain=$second.Replace('000A,','000C,')
$one=@{FrameId=1;BeginQpc=100;EndQpc=110}
$two=@{FrameId='camera';BeginQpc=200;EndQpc=210}
$count=0

function Check($Name,$Data,$Expected,$Windows=@($one),$Frequency=10000000,$Process=42,$HeaderLine=$header) {
    $stem=Join-Path $dir ('sample-{0:D2}' -f ($count+1))
    $csv="$stem.csv"
    @($HeaderLine)+@($Data) | Set-Content -LiteralPath $csv -Encoding utf8NoBOM
    $result=Read-PresentMonFrames -CsvPath $csv -ProcessId $Process -QpcFrequency $Frequency -Intervals $Windows
    [ordered]@{Synthetic=$true;Test=$Name;Expected=$Expected;Intervals=$Windows;Result=$result} |
        ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$stem.json"
    if ($result.Status -cne $Expected -or ($Expected -ne 'Matched' -and !$result.Diagnostics.Count)) {
        throw "$Name — $($result | ConvertTo-Json -Depth 7 -Compress)"
    }
    ++$script:count
    $result
}

function Assert-UnknownGap($Frame) {
    if ($null -ne $Frame.NextDisplayLine -or $null -ne $Frame.NextDisplayedQpc -or $null -ne $Frame.NextDisplayGapMs) {
        throw "Unexpected successor for frame $($Frame.FrameId)."
    }
}

$read=Check 'Inclusive bounds and original frame order' @($first,$other,$second) Matched @($two,$one)
if ($read.Frames.Count -ne 2 -or $read.OtherProcessRows -ne 1 -or
    $read.Frames[0].FrameId -cne 'camera' -or $read.Frames[0].PresentQpc -ne 210 -or
    $read.Frames[0].DisplayedQpc -ne 610210 -or $read.Frames[1].DisplayedQpc -ne 22600 -or
    $read.Frames[1].QuantizationMs -lt .00005 -or $read.Frames[1].Rows[0].Line -ne 2) {
    throw 'Wrong display estimate, PID filter, order or precision.'
}
Assert-UnknownGap $read.Frames[0]
if ($read.Frames[1].NextDisplayLine -ne 4 -or $read.Frames[1].NextDisplayedQpc -ne 610210 -or
    $read.Frames[1].NextDisplayGapMs -ne 58.761D) { throw 'Wrong successor in reversed interval order.' }
$read=Check 'Outside chain is diagnostic only' @($first,$chain) Matched
if (!$read.Diagnostics.Count -or $read.OutsideIntervalRows -ne 1 -or $read.SwapChainAddress -cne '0x000000000000000A') {
    throw 'Missing separate process-wide chain warning.'
}
Assert-UnknownGap $read.Frames[0]
$big=9007199254740993L
$read=Check 'Exact integer ticks above double precision' $first.Replace(',100',",$big") Matched @(@{FrameId=0;BeginQpc=$big;EndQpc=$big})
if ($read.Frames[0].DisplayedQpc -ne ($big+22500L)) { throw 'Lost high QPC bits.' }
$read=Check 'One tick gap above double precision' @($first.Replace(',100',",$big"),$first.Replace(',100',",$($big+1)")) Matched @(@{FrameId=0;BeginQpc=$big;EndQpc=$big})
if ($read.Frames[0].NextDisplayedQpc -ne ($big+22501L) -or $read.Frames[0].NextDisplayGapMs -ne .0001D) {
    throw 'One tick gap rounded or lost.'
}
$read=Check 'No nearest row outside interval' @($other,$second) Incomplete
if ($read.Frames[0].Status -cne 'Missing') { throw 'Unknown process counted as a match.' }
$read=Check 'Duplicate row' @($first,$first) Incomplete
if ($read.Frames[0].Status -cne 'Ambiguous' -or $read.Frames[0].Rows.Count -ne 2) { throw 'Duplicate was discarded.' }
$read=Check 'Two chains in selected intervals' @($first,$chain) Incomplete @($one,$two)
if ($read.Frames.Status -cne 'ChainConflict' -or $read.Frames[0].DisplayedQpc) { throw 'Changed chain accepted.' }
$zero=$first.Replace('2.25000000000000','0.00000000000000')
$dropped=$zero.Replace('DXGI,0,0,0,','DXGI,0,0,1,')
$tearing=$first.Replace('DXGI,0,0,0,','DXGI,00,0,0,').Replace(',0,Composed',',1,Composed')
$read=Check 'Follow only same PID and chain past explicit drops' @($tearing,$other.Replace('000B,','000A,'),$chain,$dropped.Replace(',100',',125'),$second.Replace('0x000000000000000A','0xa')) Matched
$frame=$read.Frames[0]
if ($frame.NextDisplayLine -ne 6 -or $frame.NextDisplayedQpc -ne 610210 -or $frame.NextDisplayGapMs -ne 58.761D -or
    $frame.Rows[0].SyncInterval -isnot [string] -or $frame.Rows[0].SyncInterval -cne '00' -or
    $frame.Rows[0].AllowsTearing -isnot [string] -or $frame.Rows[0].AllowsTearing -cne '1') {
    throw 'Lost raw flags or selected the wrong display outside the interval.'
}
$read=Check 'No optional flags' @('42,0xA,0,2.25,100','42,0xA,0,2.25,500') Matched -HeaderLine 'ProcessID,SwapChainAddress,Dropped,msUntilDisplayed,QPCTime'
if ($null -ne $read.Frames[0].Rows[0].SyncInterval -or $null -ne $read.Frames[0].Rows[0].AllowsTearing -or
    $read.Frames[0].NextDisplayGapMs -ne .04D) { throw 'Optional flags required or invented.' }
foreach ($bad in '0','NaN','9999999999999999999999999999999') {
    $unknown=$first.Replace(',100',',125').Replace('2.25000000000000',$bad)
    $read=Check 'Indeterminate display outside interval' @($first,$unknown,$second) Matched
    Assert-UnknownGap $read.Frames[0]
}
$read=Check 'Unknown drop flag outside interval' @($first,$dropped.Replace(',100',',125').Replace('DXGI,0,0,1,','DXGI,0,0,?,') ,$second) Matched
Assert-UnknownGap $read.Frames[0]
$read=Check 'Only dropped successors' @($first,$dropped.Replace(',100',',125')) Matched
Assert-UnknownGap $read.Frames[0]
$read=Check 'Duplicate successor' @($first,$second,$second) Matched
Assert-UnknownGap $read.Frames[0]
$read=Check 'Nonadjacent duplicate display tick' @($first,$second,$second.Replace(',210',',240'),$second.Replace(',210',',250').Replace('61.00000000000000','60.996')) Matched
Assert-UnknownGap $read.Frames[0]
$read=Check 'Reversed present order outside interval' @($first,$second,$second.Replace(',210',',200').Replace('61.00000000000000','62')) Matched
Assert-UnknownGap $read.Frames[0]
function Assert-Conflict($Read,$Line) {
    $frame=$Read.Frames[0]
    if ($frame.Status -cne 'DisplayOrderConflict' -or $frame.OrderConflictLine -ne $Line -or
        $frame.PresentQpc -ne 100 -or $frame.DisplayedQpc -ne 22600 -or $frame.Rows.Count -ne 1) {
        throw 'Lost the raw response or the conflicting source line.'
    }
    Assert-UnknownGap $frame
}
$prior=$second.Replace(',210',',90')
$read=Check 'Prior display passes the response' @($prior,$first,$second) Incomplete
Assert-Conflict $read 2
$read=Check 'Unselected earlier row behind an intervening display' @($prior,$first.Replace(',100',',99'),$first) Incomplete
Assert-Conflict $read 2
$read=Check 'Unselected later row beyond the next display' @($first,$second,$first.Replace(',100',',250').Replace('2.25000000000000','0.11')) Incomplete
Assert-Conflict $read 4
$read=Check 'Out-of-order present involving selected response' @($second.Replace(',210',',125').Replace('61.00000000000000','0.1'),$first) Incomplete
Assert-Conflict $read 2
$read=Check 'CSV order alone is not a conflicting display' @($second,$first) Matched @($one,$two)
foreach ($frame in $read.Frames) {
    if ($null -ne $frame.OrderConflictLine) { throw 'File order was substituted for present time.' }
    Assert-UnknownGap $frame
}
$read=Check 'Independent surrounding displays survive a local conflict' @(
    $first.Replace(',100',',50').Replace('2.25000000000000','0.01'),
    $prior,$first,$second
) Incomplete @($one,$two,@{FrameId='early';BeginQpc=49;EndQpc=51})
Assert-Conflict $read 3
if ($read.Frames[1].Status -cne 'Matched' -or $read.Frames[2].Status -cne 'Matched') {
    throw 'A local timing conflict invalidated unrelated inputs.'
}
Assert-UnknownGap $read.Frames[2]
$read=Check 'Other PID and chain cannot invalidate a display' @($prior.Replace(',42,',',43,'),$prior.Replace('000A,','000B,'),$first) Matched
if ($null -ne $read.Frames[0].OrderConflictLine) { throw 'Conflict from an unrelated row.' }
Assert-UnknownGap $read.Frames[0]
$read=Check 'Dropped does not erase other matches' @($dropped,$second) Incomplete @($one,$two)
if ($read.Frames[0].Status -cne 'Dropped' -or $read.Frames[0].DisplayedQpc -or
    $read.Frames[1].DisplayedQpc -ne 610210) { throw 'Partial report lost a valid or dropped sample.' }
Assert-UnknownGap $read.Frames[0]
$read=Check 'No display time' $zero Incomplete
if ($read.Frames[0].Status -cne 'NoDisplay' -or $read.Frames[0].DisplayedQpc) { throw 'Present alone is not display.' }
$null=Check 'Header only' @() Incomplete
$null=Check 'Between endpoints' $first.Replace(',100',',105') Matched
foreach ($delay in '2.23900000000000','1.00000000000000') {
    $later=$second.Replace('61.00000000000000',$delay)
    $read=Check 'Repeated or reversed unselected display tick' @($first,$later) Incomplete
    Assert-Conflict $read 3
    $read=Check 'Repeated or reversed display tick' @($first,$later) Incomplete @($two,$one)
    if ($read.Frames.Status -cne 'DisplayOrderConflict') { throw 'Ambiguous display order accepted.' }
}
$null=Check 'Second present in same interval' @($first,$first.Replace(',100',',110')) Incomplete
$null=Check 'Empty selection' $first Invalid @()
$null=Check 'Repeated id' $first Invalid @($one,@{FrameId='1';BeginQpc=120;EndQpc=121})
$null=Check 'Shared boundary' $first Invalid @($one,@{FrameId=2;BeginQpc=110;EndQpc=121})
$null=Check 'Reversed interval' $first Invalid @(@{FrameId=1;BeginQpc=100;EndQpc=99})
$null=Check 'Floating ticks' $first Invalid @(@{FrameId=1;BeginQpc=99.9;EndQpc=101})
$null=Check 'Zero frequency' $first Invalid @($one) 0
$null=Check 'Bad PID' $first Invalid @($one) 10000000 0
$null=Check 'Missing QPC column' $first Invalid -HeaderLine $header.Replace('QPCTime','Time')
$null=Check 'Duplicate column' $first Invalid -HeaderLine $header.Replace('TimeInSeconds','qPcTime')
$null=Check 'Extra value' ($first+',0') Invalid
$null=Check 'Bad QPC unit' $first.Replace(',100',',100.0') Invalid
$null=Check 'Bad dropped flag' $first.Replace('DXGI,0,0,0,','DXGI,0,0,?,') Invalid
$null=Check 'Unknown address' $first.Replace('000A,','0000,') Invalid
foreach ($bad in 'NaN','-0.1','1e9','','18446744073709551616') {
    $null=Check 'Invalid or overflowing display time' $first.Replace('2.25000000000000',$bad) Invalid
}
"PresentMonFixtures=$count Passed ($dir)"

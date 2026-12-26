#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
Import-Module "$root/Scripts/Performance/ViewPixels.psm1"

# Synthetic parser fixtures only. No UE, GPU or display observation.
$saved=Join-Path $root ".build/pixel-fixtures/$([guid]::NewGuid().ToString('N'))"
$dir=Join-Path $saved 'ProbePixels/17'
[void](New-Item -ItemType Directory -Path $dir)
$chain='0x0000000000000123'
$inputs=@(
    @{Sample=1; PID=17; Frame=110; Input=[uint64]4611686018427387905}
    @{Sample=2; PID=17; Frame=115; Input=[uint64]4611686018427387906}
)
$association=@{ProcessId=17; SwapChainAddress=$chain; Status='Matched'; Frames=@(
    @{FrameId=110; Status='Matched'; Rows=@(@{SwapChainAddress=$chain;Dropped='0'})}
    @{FrameId=115; Status='Matched'; Rows=@(@{SwapChainAddress=$chain;Dropped='0'})}
)}
$files=@($inputs | ForEach-Object {Join-Path $dir "17-$($_.Sample)-$($_.Frame).raw"})
function Assert-PixelRejection([string[]]$Lines,[string]$Reason) {
    try {
        $null=Read-ViewPixels -Messages $Lines -Samples $inputs -Association $association -Saved $saved
    } catch {return}
    throw "Invalid pixels accepted: $Reason"
}
foreach ($bits in 8,10) {
    $lines=@($inputs | ForEach-Object {
        "ViewPixels Sample=$($_.Sample) PID=17 Input=$($_.Input) Base=$($_.Frame-1) Frame=$($_.Frame) " +
        "Chain=291 Width=1280 Height=720 X=576 Y=416 Size=128 Format=$bits Changed=$($_.Sample-1)"
    })
    $raw=[byte[]]::new(131072)
    $raw[65539]=if ($bits -eq 8) {255} else {192}
    [IO.File]::WriteAllBytes($files[0],$raw)
    if ($bits -eq 8) {$raw[131070]=128} else {$raw[131071]=32}
    [IO.File]::WriteAllBytes($files[1],$raw)
    $rows=@(Read-ViewPixels -Messages $lines -Samples $inputs -Association $association -Saved $saved)
    if ($rows.Count -ne 2 -or $rows[0].RgbChanges -ne 0 -or $rows[1].RgbChanges -ne 1 -or
        $rows[0].MaxChannelDelta8 -ne 0 -or $rows[0].PixelsAtLeast16 -or $rows[0].PixelsAtLeast64 -or
        $rows[1].MaxChannelDelta8 -ne 128 -or $rows[1].PixelsAtLeast16 -ne 1 -or $rows[1].PixelsAtLeast64 -ne 1 -or
        $rows[0].PSObject.Properties['AimRegion'] -or
        $rows[0].VisibleFeedback -ne 'Unverified') {throw "RGB or alpha mismatch for $bits bits."}
    $rain=$inputs[0].Clone()
    $rain.Kind=11
    $rain.InputFrame=$rain.Frame-1
    $one=$association.Clone()
    $one.Frames=@($association.Frames[0])
    $results=@(Read-ViewPixels -Messages @($lines[0]) -Samples @($rain) -Association $one -Saved $saved)
    if ($results.Count -ne 1 -or $results[0].RgbChanges -ne 0) {throw 'Missing rain view sample.'}
    # A map draw can legitimately occur several frames after the input.
    $maps=@($inputs | ForEach-Object {
        $copy=$_.Clone()
        $copy.Kind=3
        $copy.InputFrame=$copy.Frame-3
        $copy.MapLeft=994
        $copy.MapTop=24
        $copy.MapRight=1234
        $copy.MapBottom=264
        $copy
    })
    $metadata=@($lines | ForEach-Object {
        $_.Replace('Base=109','Base=107').Replace('Base=114','Base=112').Replace('X=576 Y=416','X=1050 Y=80')
    })
    foreach ($kind in 3,4) {
        foreach ($map in $maps) { $map.Kind=$kind }
        $results=@(Read-ViewPixels -Messages $metadata -Samples $maps -Association $association -Saved $saved)
        if ($results.Count -ne 2 -or $results[1].RgbChanges -ne 1) { throw 'Lost a map sample.' }
        if ($results[0].MapBefore.BothObserved -or $results[0].MapAfter.BothObserved) {
            throw 'Accepted a grayscale map as having both outlines.'
        }
        # The first plane is blank. The second contains orange and green
        # pixels in UE BGRA8 or A2B10G10R10 layout.
        $pair=[byte[]]::new(131072)
        $town=if ($bits -eq 8) {0x00ff8000} else {0x000803ff}
        $forest=if ($bits -eq 8) {0x0000ff00} else {0x000ffc00}
        foreach ($i in 0..9) {
            [BitConverter]::GetBytes([uint32]$town).CopyTo($pair,65536+$i*4)
            [BitConverter]::GetBytes([uint32]$forest).CopyTo($pair,65600+$i*4)
        }
        [IO.File]::WriteAllBytes($files[0],$pair)
        $startup=$metadata.Clone()
        $startup[0]=$startup[0].Replace('Changed=0','Changed=20')
        $startupRows=@(Read-ViewPixels -Messages $startup -Samples $maps -Association $association -Saved $saved)
        if ($startupRows[0].MapBefore.BothObserved -or !$startupRows[0].MapAfter.BothObserved -or
            $startupRows[0].MapAfter.Town -ne 10 -or $startupRows[0].MapAfter.Forest -ne 10) {
            throw "Wrong startup map color counts at $bits bits."
        }
        [IO.File]::WriteAllBytes($files[0],[byte[]]::new(131072))
        foreach ($field in 'Base=107','X=1050','Y=80') {
            $badMap=$metadata.Clone()
            $badMap[0]=$badMap[0].Replace($field,$field+'1')
            $reject=$false
            try { $null=Read-ViewPixels -Messages $badMap -Samples $maps -Association $association -Saved $saved }
            catch { $reject=$true }
            if (!$reject) { throw "Accepted wrong minimap $field." }
        }
    }
    foreach ($kind in 5,6,7,9) {
        $combat=@($inputs | ForEach-Object {
            $copy=$_.Clone()
            $copy.Kind=$kind
            $copy.InputFrame=$copy.Frame-1
            $copy.RegionLeft=576
            $copy.RegionTop=416
            $copy.RegionRight=704
            $copy.RegionBottom=544
            if ($kind -eq 6) { $copy.Combat=@{X=640;Y=480} }
            $copy
        })
        if ($kind -eq 9) {
            $combat[1]=$inputs[1].Clone()
            $combat[1].Kind=10
            $combat[1].InputFrame=$combat[1].Frame-1
        }
        $results=@(Read-ViewPixels -Messages $lines -Samples $combat -Association $association -Saved $saved)
        if ($results.Count -ne 2) {throw 'Missing action sample.'}
        $combat[0].RegionTop=415
        $reject=$false
        try { $null=Read-ViewPixels -Messages $lines -Samples $combat -Association $association -Saved $saved }
        catch { $reject=$true }
        if (!$reject) {throw 'Accepted wrong action region.'}
    }
    # Off-centre reticle at (11,27) in the plane. Include both box corners,
    # adjacent outside pixels, a negative channel change and a multichannel hit.
    $aim=$inputs[0].Clone()
    $aim.Kind=6
    $aim.InputFrame=$aim.Frame-1
    $aim.RegionLeft=576; $aim.RegionTop=416; $aim.RegionRight=704; $aim.RegionBottom=544
    $aim.Combat=@{X=[uint64]587;Y=[uint64]443}
    $pair=[byte[]]::new(131072)
    $unit=if ($bits -eq 8) {1} else {4}
    $rgb=if ($bits -eq 8) {0x00ffffff} else {0x3fffffff}
    $changes=@(
        @(4,20,0,(15*$unit)),
        @(11,27,(($unit-1) -shl $bits),((16*$unit) -shl $bits)),
        @(18,34,((64*$unit) -shl (2*$bits)),0),
        @(19,27,0,$rgb),
        @(12,25,(210*$unit),(147*$unit)),
        @(11,35,0,(16*$unit))
    )
    if ($bits -eq 10) { $changes+=,@(10,27,0,3) } # native difference, identical high 8 bits
    foreach ($pixel in $changes) {
        $offset=4*(128*$pixel[1]+$pixel[0])
        [BitConverter]::GetBytes([uint32]$pixel[2]).CopyTo($pair,$offset)
        [BitConverter]::GetBytes([uint32]$pixel[3]).CopyTo($pair,65536+$offset)
    }
    [IO.File]::WriteAllBytes($files[0],$pair)
    $line=$lines[0].Replace('Changed=0',"Changed=$($changes.Count)")
    $row=Read-ViewPixels -Messages @($line) -Samples @($aim) -Association $one -Saved $saved
    $box=$row.AimRegion
    if ($row.VisibleFeedback -cne 'Unverified' -or $row.RgbChanges -ne $changes.Count -or
        $row.MaxChannelDelta8 -ne 255 -or $row.PixelsAtLeast16 -ne 5 -or $row.PixelsAtLeast64 -ne 2 -or
        $box.X -ne 580 -or $box.Y -ne 436 -or $box.Width -ne 15 -or $box.Height -ne 15 -or
        $box.RegionPixels -ne 225 -or $box.MaxChannelDelta8 -ne 64 -or
        $box.PixelsAtLeast16 -ne 3 -or $box.PixelsAtLeast64 -ne 1) {
        throw "Wrong full or reticle RGB strength for $bits bits."
    }
    $aim.Combat=@{X=576;Y=416}
    $box=(Read-ViewPixels -Messages @($line) -Samples @($aim) -Association $one -Saved $saved).AimRegion
    if ($box.X -ne 576 -or $box.Y -ne 416 -or $box.RegionPixels -ne 64 -or
        $box.Width -ne 8 -or $box.Height -ne 8 -or $box.MaxChannelDelta8 -or
        $box.PixelsAtLeast16 -or $box.PixelsAtLeast64) { throw 'Incorrect clipped reticle region.' }
    foreach ($badAim in @(@{X=704;Y=416},@{X=576;Y=415},@{})) {
        $aim.Combat=$badAim
        $reject=$false
        try { $null=Read-ViewPixels -Messages @($line) -Samples @($aim) -Association $one -Saved $saved }
        catch { $reject=$true }
        if (!$reject) { throw 'Invalid reticle centre accepted.' }
    }
    [IO.File]::WriteAllBytes($files[0],[byte[]]::new(131072))
    $bad=@{
        'Sample=2'='Sample=1'; 'PID=17'='PID=18'; 'Input=4'='Input=5'; 'Frame=115'='Frame=116'
        'Base=114'='Base=110'; 'Chain=291'='Chain=293'; 'Y=416'='Y=417'; 'Size=128'='Size=127'
        "Format=$bits"='Format=9'; 'Changed=1'='Changed=0'; 'X=576'='X=576 X=576'
        'Width=1280'='Width=1278'; 'Height=720'='Bad=720'; 'Changed='='Changed=-'
    }
    foreach ($key in $bad.Keys) {
        Assert-PixelRejection @($lines[0],$lines[1].Replace($key,$bad[$key])) $key
    }
    Assert-PixelRejection @($lines[0]) 'missing record'
    $second=$association.Frames[1]
    $second.Rows[0].SwapChainAddress='0x0000000000000124'
    Assert-PixelRejection $lines 'foreign present'
    $second.Rows[0].SwapChainAddress=$chain
    $second.Rows[0].Dropped='1'
    Assert-PixelRejection $lines 'dropped marked matched'
    $association.Status='Incomplete'
    $second.Status='Dropped'
    $rows=@(Read-ViewPixels -Messages $lines -Samples $inputs -Association $association -Saved $saved)
    if ($rows[1].PresentStatus -ne 'Dropped') {throw 'Lost a dropped frame.'}
    $second.Rows[0].Dropped='0'
    $association.Status=$second.Status='Matched'
    [IO.File]::WriteAllBytes($files[1],[byte[]]::new(131071))
    Assert-PixelRejection $lines 'truncated raw data'
}
'ViewPixels synthetic fixtures passed (8 and 10 bit).'

#Requires -Version 7.2
Set-StrictMode -Version Latest

# The rescue minimap has orange town and green forest outlines. Count
# both independently on each plane. A gray material placeholder can
# otherwise produce a large difference on the first control input.
function Measure-MapColors([byte[]]$Bytes,[int]$Offset,[int]$Bits) {
    $town=0
    $forest=0
    for ($p=$Offset;$p -lt $Offset+65536;$p+=4) {
        if ($Bits -eq 8) {
            $b=$Bytes[$p]
            $g=$Bytes[$p+1]
            $r=$Bytes[$p+2]
        } else {
            $v=[BitConverter]::ToUInt32($Bytes,$p)
            $r=($v -band 1023) -shr 2
            $g=($v -shr 12) -band 255
            $b=($v -shr 22) -band 255
        }
        if ($r -gt 90 -and $r -gt 1.35*$g -and $g -gt 1.25*$b) {++$town}
        if ($g -gt 75 -and $g -gt 1.3*$r -and $g -gt 1.2*$b) {++$forest}
    }
    [pscustomobject]@{Town=$town;Forest=$forest;BothObserved=($town -gt 8 -and $forest -gt 8)}
}

# Read only the isolated game's compact pair of SDR back-buffer regions.
# RGB differences alone cannot establish causality, visibility or scanout.
function Read-ViewPixels {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string[]]$Messages,
        [Parameter(Mandatory)][object[]]$Samples,
        [Parameter(Mandatory)]$Association,
        [Parameter(Mandatory)][string]$Saved
    )
    $ErrorActionPreference='Stop'
    $lines=@($Messages | Where-Object { $_ -clike 'ViewPixels *' })
    if (!$Samples.Count -or $lines.Count -ne $Samples.Count -or $Association.Frames.Count -ne $Samples.Count -or
        $Association.Status -eq 'Invalid' -or ![BitConverter]::IsLittleEndian) {
        throw 'Incomplete pixel observations or unsupported byte order.'
    }
    $chain=$null
    $shape=$null
    $result=for ($i=0; $i -lt $Samples.Count; ++$i) {
        $sample=$Samples[$i]
        $frame=$Association.Frames[$i]
        $obs=@{}
        foreach ($pair in ($lines[$i].Split(' ') | Select-Object -Skip 1)) {
            if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z') {throw 'Malformed pixel metadata.'}
            $obs.Add($Matches[1],[uint64]$Matches[2])
        }
        $fields='Sample','PID','Input','Base','Frame','Chain','Width','Height','X','Y','Size','Format','Changed'
        if ($obs.Count -ne $fields.Count -or ($fields | Where-Object {!$obs.ContainsKey($_)})) {
            throw 'Missing or extra pixel fields.'
        }
        $map=$sample.ContainsKey('Kind') -and $sample.Kind -in 3,4
        if ($sample.ContainsKey('Kind') -and $sample.Kind -in 5,6,7,9) {
            if ($obs.Base -ne $sample.InputFrame -or $obs.Base+1 -ne $obs.Frame -or
                $sample.RegionRight -gt $obs.Width -or $sample.RegionBottom -gt $obs.Height -or
                $sample.RegionLeft+128 -ne $sample.RegionRight -or $sample.RegionTop+128 -ne $sample.RegionBottom) {
                throw 'Unexpected action baseline or region.'
            }
            $x=$sample.RegionLeft
            $y=$sample.RegionTop
        } elseif ($map) {
            # The normal map refresh may skip frames. Keep the pre-input baseline.
            if ($obs.Base -ne $sample.InputFrame -or $obs.Base -ge $obs.Frame -or
                $sample.MapRight -gt $obs.Width -or $sample.MapBottom -gt $obs.Height -or
                $sample.MapLeft+128 -gt $sample.MapRight -or $sample.MapTop+128 -gt $sample.MapBottom) {
                throw 'Unexpected minimap baseline or paint bounds.'
            }
            $x=[Math]::Floor(($sample.MapLeft+$sample.MapRight)/2)-64
            $y=[Math]::Floor(($sample.MapTop+$sample.MapBottom)/2)-64
        } else {
            if ($obs.Base+1 -ne $obs.Frame) {throw 'Nonconsecutive camera frames.'}
            $x=[Math]::Floor($obs.Width/2)-64
            $y=[Math]::Floor($obs.Height*2/3)-64
        }
        if ($obs.Sample -ne $i+1 -or $obs.Sample -ne $sample.Sample -or $obs.PID -ne $sample.PID -or
            $obs.PID -ne $Association.ProcessId -or $obs.Input -ne $sample.Input -or !$obs.Base -or
            $obs.Frame -ne $sample.Frame -or $frame.FrameId -ne $obs.Frame -or
            !$obs.Chain -or $obs.Size -ne 128 -or $obs.Format -notin 8,10 -or $obs.Changed -gt 16384 -or
            $obs.Width -lt 128 -or $obs.Height -lt 256 -or $obs.Width -gt 16384 -or $obs.Height -gt 16384 -or
            $obs.X -ne $x -or $obs.Y -ne $y) {
            throw 'Foreign frame, input or unexpected pixel region.'
        }
        $addr='0x{0:X16}' -f $obs.Chain
        $layout="$($obs.Width)x$($obs.Height):$($obs.Format)"
        if ($i -and ($addr -cne $chain -or $layout -cne $shape)) {throw 'Changed swap chain or pixel format.'}
        $chain=$addr
        $shape=$layout
        # Missing/ambiguous/Dropped intervals still cannot supply a display time.
        # For any uniquely identified row also verify the native chain pointer.
        if ($frame.Rows.Count -eq 1 -and $frame.Rows[0].SwapChainAddress -cne $addr) {
            throw 'PresentMon row belongs to another swap chain.'
        }
        if ($frame.Status -ceq 'Matched' -and
            ($frame.Rows.Count -ne 1 -or $Association.SwapChainAddress -cne $addr -or $frame.Rows[0].Dropped -ne '0')) {
            throw 'Inconsistent display association.'
        }
        $path=Join-Path $Saved "ProbePixels/$($obs.PID)/$($obs.PID)-$($obs.Sample)-$($obs.Frame).raw"
        $file=Get-Item -LiteralPath $path
        if ($file.PSIsContainer -or $file.Length -ne 131072) {throw 'Missing or truncated raw pixel pair.'}
        $bytes=[IO.File]::ReadAllBytes($file.FullName)
        $mask=if ($obs.Format -eq 8) {0x00FFFFFF} else {0x3FFFFFFF}
        $changed=0
        for ($k=0; $k -lt 65536; $k+=4) {
            $base=[BitConverter]::ToUInt32($bytes,$k)
            $target=[BitConverter]::ToUInt32($bytes,$k+65536)
            if (($base -band $mask) -ne ($target -band $mask)) { ++$changed }
        }
        if ($changed -ne $obs.Changed) {throw 'Raw RGB differences disagree with the game report.'}
        $record=[pscustomobject]@{Observation=$obs; RawPath=$file.FullName; Chain=$addr; RgbChanges=$changed
            PresentStatus=$frame.Status; RegionPixels=16384; VisibleFeedback='Unverified'}
        if ($map) {
            $record | Add-Member NoteProperty MapBefore (Measure-MapColors $bytes 0 $obs.Format)
            $record | Add-Member NoteProperty MapAfter (Measure-MapColors $bytes 65536 $obs.Format)
        }
        $record
    }
    $result
}
Export-ModuleMember -Function Read-ViewPixels

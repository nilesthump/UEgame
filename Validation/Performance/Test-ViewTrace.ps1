#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Import-Module "$PSScriptRoot/../../Scripts/Performance/ViewTrace.psm1"

# Synthetic metadata only. Never opens a window or calls PresentMon.
function New-ProbeLine([int]$Kind,[int]$Index) {
    $frame=100+$Index
    $q=1000*$Index
    $id=if ($Kind) { [uint64]4611686018427387904+$Index } else { $Index }
    $revision=if ($Kind) { 2 } else { $Index+1 }
    $text="ViewProbe Sample=$Index PID=17 Run=2147483657 Generation=0 Control=4 Input=$id " +
        "Sent=$q Expected=$($q+1) Received=$($q+1) Entered=$($q+2) Applied=$($q+3) " +
        "Revision=$revision Frame=$frame Drawn=$($q+4) BeginQpc=$($q+5) EndQpc=$($q+6) " +
        "Starts=1 Ends=1 Notifications=1 Active=$($Index%2)"
    if ($Kind -ge 3) {
        $text+=" Kind=$Kind Views=1 Windows=1 InputFrame=$($frame-3) EnteredFrame=$($frame-2) " +
            "AppliedFrame=$($frame-2) Serial=$frame AxisPpm=$(@(1000000,70000)[$Kind-3]) Delta=$(@(8000,1400)[$Kind-3]) Captured=$($q+4) CaptureFrame=$frame " +
            "MapLeft=994 MapTop=24 MapRight=1234 MapBottom=264"
    } elseif ($Kind) {
        $text+=" Kind=$Kind FirstPerson=1 Views=1 Windows=1 InputFrame=$($frame-1) " +
            "EnteredFrame=$frame AppliedFrame=$frame Serial=$frame Delta=40"
    }
    $text
}

function Assert-RejectedProbe([string[]]$Lines,[int]$Kind,[string]$Reason) {
    try { $null=Read-ViewInputs -Messages $Lines -Worker 17 -Kind $Kind -Inputs 6 }
    catch { return }
    throw "Accepted invalid $Reason for kind $Kind."
}

foreach ($kind in 0,1,2,3,4) {
    $extra=0
    $lines=@(1..6 | ForEach-Object {New-ProbeLine $kind $_})
    $result=@(Read-ViewInputs -Messages $lines -Worker 17 -Kind $kind -Inputs 6)
    if ($result.Count -ne 6 -or $result[1].Active -ne 0 -or $result[0].Active -ne 1 -or $result[0].FrameId -ne 101) {
        throw "Lost first or inactive sample, kind $kind."
    }
    $mutations=@{
        'Expected=1001'='Expected=1002'; 'Active=1'='Active=2'; 'EndQpc=1006'='EndQpc=1004'
        'PID=17'='PID=19'; 'Control=4'='Control=3'; 'Notifications=1'='Notifications=2'
        'Run=2147483657'='Run=99'; 'Frame=101 '='Frame=103 '; 'Revision=2'='Revision=10'
        'Starts=1'='Starts=1 Starts=1'; 'Sample=1'='Sample=2'
    }
    if ($kind -ge 3) {
        $delta=if ($kind -eq 3) {8000} else {1400}
        $other=if ($kind -eq 3) {1400} else {8000}
        foreach ($wrongDelta in 40,$other,20000) {
            Assert-RejectedProbe ($lines -creplace "Delta=$delta ", "Delta=$wrongDelta ") $kind "map delta $wrongDelta"
            ++$extra
        }
        Assert-RejectedProbe ($lines -creplace 'AxisPpm=[0-9]+ ','AxisPpm=0 ') $kind 'missing sensitivity'
        ++$extra
        foreach ($inputFrame in 97,99) {
            $bad=$lines.Clone()
            $bad[0]=$bad[0].Replace('InputFrame=98 ',"InputFrame=$inputFrame ")
            Assert-RejectedProbe $bad $kind "map input frame $inputFrame"
            ++$extra
        }
        $mutations+=@{
            'EnteredFrame=99'='EnteredFrame=98'; 'Views=1'='Views=2'; "Delta=$delta"='Delta=0'
            'Serial=101'='Serial=102'; "Kind=$kind"='Kind=0'; 'MapRight=1234'='MapRight=1024'
            'MapTop=24'='MapTop=162'; 'Captured=1004'='Captured=1002'; 'CaptureFrame=101'='CaptureFrame=99'
            'MapLeft=994'='MapLeft=994 FirstPerson=1'; 'InputFrame=98'='InputFrame=101'
        }
    } elseif ($kind) {
        $mutations+=@{
            'EnteredFrame=101'='EnteredFrame=100'; 'Views=1'='Views=2'; 'Delta=40'='Delta=0'
            'Serial=101'='Serial=102'; "Kind=$kind"='Kind=0'; 'FirstPerson=1'='FirstPerson=0'
        }
    } else {
        $mutations['Input=1']='Input=4611686018427387905'
    }
    foreach ($key in $mutations.Keys) {
        $bad=$lines.Clone()
        if (!$bad[0].Contains($key)) {throw "Missing fixture token $key."}
        $bad[0]=$bad[0].Replace($key,$mutations[$key])
        Assert-RejectedProbe $bad $kind $key
    }
    Write-Output "Kind $kind retained all six samples and rejected $($mutations.Count+$extra) malformed timelines."
}

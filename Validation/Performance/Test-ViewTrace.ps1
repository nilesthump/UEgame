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
    $id=if ($Kind -in 1,2,3,4) { [uint64]4611686018427387904+$Index } else { $Index }
    $revision=if ($Kind) { 2 } else { $Index+1 }
    $text="ViewProbe Sample=$Index PID=17 Run=2147483657 Generation=0 Control=4 Input=$id " +
        "Sent=$q Expected=$($q+1) Received=$($q+1) Entered=$($q+2) Applied=$($q+3) " +
        "Revision=$revision Frame=$frame Drawn=$($q+4) BeginQpc=$($q+5) EndQpc=$($q+6) " +
        "Starts=1 Ends=1 Notifications=1 Active=$($Index%2)"
    if ($Kind -ge 5) {
        if ($Kind -eq 6) {$text=$text.Replace('Control=4',"Control=$($Index+3)")}
        $text+=" Kind=$Kind FirstPerson=$([int]($Kind -ne 5)) Views=1 Windows=1 InputFrame=$($frame-1) " +
            "EnteredFrame=$frame AppliedFrame=$frame Serial=$frame RegionLeft=500 RegionTop=300 RegionRight=628 RegionBottom=428"
    } elseif ($Kind -ge 3) {
        $text+=" Kind=$Kind Views=1 Windows=1 InputFrame=$($frame-3) EnteredFrame=$($frame-2) " +
            "AppliedFrame=$($frame-2) Serial=$frame AxisPpm=$(@(1000000,70000)[$Kind-3]) Delta=$(@(8000,1400)[$Kind-3]) Captured=$($q+4) CaptureFrame=$frame " +
            "MapLeft=994 MapTop=24 MapRight=1234 MapBottom=264"
    } elseif ($Kind) {
        $text+=" Kind=$Kind FirstPerson=1 Views=1 Windows=1 InputFrame=$($frame-1) " +
            "EnteredFrame=$frame AppliedFrame=$frame Serial=$frame Delta=40"
    }
    $text
}

function New-ActionLine([int]$Kind,[int]$Index) {
    $frame=100+$Index
    $q=1000*$Index
    $aim=$Kind -eq 6
    $line="CombatProbe Sample=$Index PID=17 Input=$Index Attack=$(if ($Kind -eq 5) {0} else {3}) " +
        "Hold=$([int]$aim) Frame=$frame Received=$($q+1) Step=$($Index+9) Settled=$($q+4) X=564 Y=364 "
    if ($aim) {
        $line+='Queued=0 Entered=0 Created=0 ActionRun=0 Source=0 SourceGeneration=0 ActionSerial=0 Entity=0 '+"Paint=$($q+4)"
    } else {
        $line+="Queued=$($q+3) Entered=$($q+3) Created=$($q+4) ActionRun=2147483657 Source=2 SourceGeneration=1 " +
            "ActionSerial=$Index Entity=$($Index+40) Paint=0"
    }
    $line
}

function New-LoadLine([int]$Index) {
    $frame=100+$Index
    $q=1000*$Index
    $prior=$Index-1
    $seen=[int]($Index -gt 1)
    "LaunchLoad Sample=$Index PID=17 Run=2147483657 Generation=0 Control=4 Input=$Index " +
        "InputFrame=$($frame-1) Frame=$frame Binding=1 Spatial=2 PreBegin=$($q+1) PreEnd=$($q+1) RawAt=$($q+2) " +
        "DrawBegin=$($q+4) DrawEnd=$($q+4) RescueBefore=1 Rescue=1 ReadyBefore=1 Ready=1 " +
        "EnemiesBefore=5 Enemies=5 ChildBefore=1 Child=1 TargetBefore=0 Target=1 " +
        "PreExisting=$prior Live=$Index Advanced=$prior NewRock=1 Unique=1 Concurrent=$seen Loaded=$seen"
}

function Test-LaunchLoad([string[]]$Lines) {
    $valid=@(Read-ViewInputs -Messages $Lines -Worker 17 -Kind 7 -Inputs 6)
    if ($valid[0].Load.Loaded -or !$valid[1].Load.Loaded -or $valid[1].Load.TwoPriorAdvanced -or
        !$valid[2].Load.TwoPriorAdvanced) {throw 'Lost distinction between new and prior projectiles.'}
    $light=$Lines.Clone()
    $light[14]=$light[14].Replace('EnemiesBefore=5','EnemiesBefore=4').Replace('Loaded=1','Loaded=0')
    $accepted=@(Read-ViewInputs -Messages $light -Worker 17 -Kind 7 -Inputs 6)
    if ($accepted[2].Load.TwoPriorAdvanced -or !$accepted[2].Load.Concurrent -or
        $accepted.Count -ne $valid.Count) {throw 'Lighter samples must survive.'}
    $mutate=@{
        'Sample=3'='Sample=1';'PID=17'='PID=19';'Run=2147483657'='Run=2';'Generation=0'='Generation=1'
        'Control=4'='Control=1';'Input=3'='Input=2';'InputFrame=102'='InputFrame=103';'Frame=103'='Frame=99'
        'Binding=1'='Binding=2';'Spatial=2'='Spatial=3';'PreBegin=3001'='PreBegin=3000';'PreEnd=3001'='PreEnd=3003'
        'RawAt=3002'='RawAt=3003';'DrawBegin=3004'='DrawBegin=3003';'DrawEnd=3004'='DrawEnd=3005'
        'RescueBefore=1'='RescueBefore=0';'Rescue=1'='Rescue=0';'EnemiesBefore=5'='EnemiesBefore=4'
        'Enemies=5'='Enemies=6';'ReadyBefore=1'='ReadyBefore=0';'Ready=1'='Ready=0'
        'ChildBefore=1'='ChildBefore=0';'Child=1'='Child=0';'TargetBefore=0'='TargetBefore=2';'Target=1'='Target=3'
        'PreExisting=2'='PreExisting=1';'Live=3'='Live=2';'Advanced=2'='Advanced=0';'NewRock=1'='NewRock=0'
        'Unique=1'='Unique=0';'Concurrent=1'='Concurrent=0';'Loaded=1'='Loaded=0'
    }
    foreach ($word in $mutate.Keys) {
        $bad=$Lines.Clone()
        if (!$bad[14].Contains($word)) {throw "Missing load fixture token $word."}
        $bad[14]=$bad[14].Replace($word,$mutate[$word])
        Assert-RejectedProbe $bad 7 $word
    }
    Assert-RejectedProbe $Lines[0..16] 7 'one missing load'
    Assert-RejectedProbe ($Lines+$Lines[17]) 7 'duplicate load'
    foreach ($change in @('Live=4','Live=5000','PreExisting=3')) {
        $bad=$Lines.Clone()
        $bad[14]=$bad[14].Replace($(if ($change -like 'Live=*') {'Live=3'} else {'PreExisting=2'}),$change)
        Assert-RejectedProbe $bad 7 $change
    }
    $mutate.Count+5
}

function Assert-RejectedProbe([string[]]$Lines,[int]$Kind,[string]$Reason) {
    try { $null=Read-ViewInputs -Messages $Lines -Worker 17 -Kind $Kind -Inputs 6 }
    catch { return }
    throw "Accepted invalid $Reason for kind $Kind."
}

foreach ($kind in 0,1,2,3,4,5,6,7) {
    $extra=0
    $lines=@(1..6 | ForEach-Object {New-ProbeLine $kind $_})
    if ($kind -ge 5) {
        $lines+=@(1..6 | ForEach-Object {New-ActionLine $kind $_})
        if ($kind -eq 7) {
            $lines+=@(1..6 | ForEach-Object {New-LoadLine $_})
            $extra+=Test-LaunchLoad $lines
        }
        $wrong=@{'Sample=1'='Sample=2';'Input=1'='Input=2';'Step=10'='Step=11';'X=564'='X=628'
            'Settled=1004'='Settled=1005'; 'Received=1001'='Received=1000'; 'PID=17'='PID=18'}
        if ($kind -eq 6) {
            Assert-RejectedProbe ($lines -creplace 'Paint=1004','Paint=1003') $kind 'paint before Drawn'
            $wrong+=@{'Paint=1004'='Paint=0'; 'Queued=0'='Queued=1003'; 'ActionRun=0'='ActionRun=13'}
        } else {
            Assert-RejectedProbe ($lines -creplace 'SourceGeneration=1 ','SourceGeneration=0 ') $kind 'zero generations throughout'
            $wrong+=@{'SourceGeneration=1'='SourceGeneration=0'
                'Created=1004'='Created=1002';'ActionRun=2147483657'='ActionRun=17'
                'ActionSerial=1'='ActionSerial=2'; 'Entity=41'='Entity=0'; 'Paint=0'='Paint=1004'}
        }
        $extra+=$wrong.Count+1
        foreach ($needle in $wrong.Keys) {
            $bad=$lines.Clone()
            $bad[6]=$lines[6].Replace($needle,$wrong[$needle])
            Assert-RejectedProbe $bad $kind "combat field $needle"
        }
    }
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
    if ($kind -ge 5) {
        $mutations+=@{'RegionLeft=500'='RegionLeft=501';'Serial=101'='Serial=102';'InputFrame=100'='InputFrame=99'
            'Views=1'='Views=0';'AppliedFrame=101'='AppliedFrame=102';'Input=1'='Input=4611686018427387905'}
    } elseif ($kind -ge 3) {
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

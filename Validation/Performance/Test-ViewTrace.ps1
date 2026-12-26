#Requires -Version 7.2
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Import-Module "$PSScriptRoot/../../Scripts/Performance/ViewTrace.psm1"

$kinds='Switch','Turn','Move','Zoom','Rotate','Slash','Aim','Launch','Save','Tree'
for ($i=0;$i -lt $kinds.Count;++$i) {
    $planned=Get-ViewProbeScenario $kinds[$i]
    $name=if ($i) { $kinds[$i] } else { 'View' }
    if ($planned.Kind -ne $i -or $planned.Suite -cne ($name.ToLowerInvariant()+'present') -or
        $planned.NativeCase -cne "UEgame.B05.World.${name}Presentation" -or
        !$planned.Scenario -or !$planned.DeltaUnit) {throw "Wrong scenario for $name."}
    if ($i -eq 8 -and $planned.DeltaUnit -cne 'post-save view revision') {throw 'Missing post-save view unit.'}
}

# Synthetic metadata only. Never opens a window or calls PresentMon.
function New-ProbeLine([int]$Kind,[int]$Index) {
    $frame=if ($Kind -eq 8) {101+20*($Index-1)} else {100+$Index}
    $q=1000*$Index
    $id=if ($Kind -in 1,2,3,4) { [uint64]4611686018427387904+$Index } else { $Index }
    if ($Kind -eq 8) {$id=2*$Index-1}
    $revision=if ($Kind -in 0,8) { $Index+1 } else { 2 }
    $text="ViewProbe Sample=$Index PID=17 Run=2147483657 Generation=0 Control=4 Input=$id " +
        "Sent=$q Expected=$($q+1) Received=$($q+1) Entered=$($q+2) Applied=$($q+3) " +
        "Revision=$revision Frame=$frame Drawn=$($q+4) BeginQpc=$($q+5) EndQpc=$($q+6) " +
        "Starts=1 Ends=1 Notifications=1 Active=$($Index%2)"
    if ($Kind -eq 8) {
        $text=$text.Replace('Control=4',"Control=$(3*$Index+1)")
        $text+=" Kind=8 Views=1 Windows=1 InputFrame=$($frame-1) EnteredFrame=$frame AppliedFrame=$frame Serial=$frame"
    } elseif ($Kind -ge 5) {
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

function New-SaveLine([int]$Index) {
    $frame=101+20*($Index-1)
    $q=1000*$Index
    $ticks=if ($Index -eq 4) {3} else {2}
    "SaveProbe Sample=$Index PID=17 Run=2147483657 Generation=0 Control=$(3*$Index+1) Input=$(2*$Index-1) " +
        "InputFrame=$($frame-1) Frame=$frame Request=$($q-100) Capture=$($q-90) CommitFirst=$($q-70) " +
        "CommitLast=$($q-40) Opened=$($q-20) Baseline=$($q-10) RequestFrame=$($frame-6) " +
        "CommitFrame=$($frame-1-$ticks) CommitTicks=$ticks FrozenTicks=$ticks PausedTicks=$([int]($Index -eq 2)) " +
        "Interruptions=3 CheckpointHigh=18446744073709551615 CheckpointLow=$Index CommitHigh=9223372036854775808 CommitLow=$Index"
}

function Test-SaveProbe([string[]]$Lines) {
    $valid=@(Read-ViewInputs -Messages $Lines -Worker 17 -Kind 8 -Inputs 6)
    if ($valid.Count -ne 6 -or $valid[1].Save.PausedTicks -ne 1 -or $valid[3].Save.CommitTicks -ne 3 -or
        $valid[0].Save.CheckpointHigh -ne [uint64]::MaxValue -or $valid[5].Save.CommitLow -ne 6) {
        throw 'Missing pause, extended commit, or full save identity.'
    }
    # Zero in either half is legitimate. Only the combined GUID must be nonzero.
    $edge=$Lines.Clone()
    $edge[6]=$edge[6].Replace('CheckpointHigh=18446744073709551615','CheckpointHigh=0').Replace('CommitLow=1','CommitLow=0')
    $edge[6]=$edge[6].Replace('Request=900','Request=910').Replace('Baseline=990','Baseline=1000')
    $null=Read-ViewInputs -Messages $edge -Worker 17 -Kind 8 -Inputs 6

    $mutate=@{
        'Sample=2'='Sample=1'; 'PID=17'='PID=77'; 'Run=2147483657'='Run=99'; 'Generation=0'='Generation=2'
        'Control=7'='Control=6'; 'Input=3'='Input=4'; 'InputFrame=120'='InputFrame=119'; ' Frame=121'=' Frame=122'
        'Request=1900'='Request=1006'; 'Capture=1910'='Capture=1899'; 'CommitFirst=1930'='CommitFirst=1910'
        'CommitLast=1960'='CommitLast=1929'; 'Opened=1980'='Opened=1960'; 'Baseline=1990'='Baseline=1979'
        'RequestFrame=115'='RequestFrame=101'; 'CommitFrame=118'='CommitFrame=119'
        'CommitTicks=2'='CommitTicks=3'; 'FrozenTicks=2'='FrozenTicks=1'; 'PausedTicks=1'='PausedTicks=5'
        'Interruptions=3'='Interruptions=2'; 'CheckpointLow=2'='CheckpointLow=1'; 'CommitLow=2'='CommitLow=1'
        'CheckpointHigh=18446744073709551615'='CheckpointHigh=9223372036854775808'
        'CommitHigh=9223372036854775808 CommitLow=2'='CommitHigh=18446744073709551615 CommitLow=1'
        ' CommitLow=2'=''; 'CheckpointLow=2 CommitHigh'='CheckpointLow=2 CheckpointLow=2 CommitHigh'
        'Request=1900 Capture'='Request=1911 Capture'; 'Baseline=1990 RequestFrame'='Baseline=2001 RequestFrame'
        'RequestFrame=115 CommitFrame'='RequestFrame=118 CommitFrame'
        'CommitFrame=118 CommitTicks=2 FrozenTicks=2'='CommitFrame=119 CommitTicks=1 FrozenTicks=1'
        'CommitTicks=2 FrozenTicks=2'='CommitTicks=4294967296 FrozenTicks=4294967296'
        'CheckpointHigh=18446744073709551615 CheckpointLow=2'='CheckpointHigh=0 CheckpointLow=0'
    }
    foreach ($word in $mutate.Keys) {
        $bad=$Lines.Clone()
        if (!$bad[7].Contains($word)) {throw "Missing save fixture token $word."}
        $bad[7]=$bad[7].Replace($word,$mutate[$word])
        Assert-RejectedProbe $bad 8 $word
    }
    $count=$mutate.Count
    foreach ($change in @(
        @('Request=900','Request=0'),@('RequestFrame=95','RequestFrame=0'),
        @('Interruptions=3','Interruptions=0'),@('Interruptions=3','Interruptions=4'),
        @('CommitHigh=9223372036854775808 CommitLow=1','CommitHigh=0 CommitLow=0'),
        @('CommitLow=1','CommitLow=18446744073709551616'),@('CommitLow=1','CommitLow=1 Fake=2')
    )) {
        $bad=$Lines.Clone()
        $bad[6]=$bad[6].Replace($change[0],$change[1])
        Assert-RejectedProbe $bad 8 $change[1]
        ++$count
    }
    foreach ($change in @(@('Input=3 ','Input=2 '),@('Control=7 ','Control=8 '))) {
        # Mutate both receipts so matching alone cannot spot the invalid progression.
        $bad=$Lines.Clone()
        foreach ($i in 1,7) {$bad[$i]=$bad[$i].Replace($change[0],$change[1])}
        Assert-RejectedProbe $bad 8 $change[1]
        ++$count
    }
    Assert-RejectedProbe $Lines[0..10] 8 'missing save'
    Assert-RejectedProbe ($Lines+$Lines[6]) 8 'extra save'
    Assert-RejectedProbe ($Lines+(New-ActionLine 5 1)) 8 'foreign combat receipt'
    Assert-RejectedProbe ($Lines+(New-LoadLine 1)) 8 'foreign launch receipt'
    $switch=@(1..6 | ForEach-Object {New-ProbeLine 0 $_})
    Assert-RejectedProbe ($switch+$Lines[6]) 0 'foreign save receipt'
    $count+5
}

function Assert-RejectedProbe([string[]]$Lines,[int]$Kind,[string]$Reason,[int]$Inputs=6) {
    try { $null=Read-ViewInputs -Messages $Lines -Worker 17 -Kind $Kind -Inputs $Inputs }
    catch { return }
    throw "Accepted invalid $Reason for kind $Kind."
}

function Test-TreeProbe {
    $receipt='TreeProbe PID=17 Run=2147483657 Generation=0 Binding=1 Spatial=2 Epoch=3 Entity=1000 ' +
        'EntityGeneration=1 Lineage=1000 Swings=3 SlashInput=1 SlashFrame=101 SlashAction=1 ' +
        'InitialGeometry=2 InitialNav=4 CutFrame=103 CutAt=1100 CutGeometry=3 CutId=20 CutNav=5 ' +
        'SplitFrame=116 SplitAt=1700 StumpGeometry=6 Log=1007 LogGeneration=1 LogGeometry=2 SplitPose=2 ' +
        'FallInput=7 FallFrame=121 PrePose=4 Pose=5 PrePending=1 Pending=1 FinalFrame=131 FinalPose=9 FinalNav=8'
    $lines=@(
        (New-ProbeLine 5 1).Replace('Kind=5','Kind=9')
        New-ActionLine 5 1
        (New-ProbeLine 8 2).Replace('Kind=8','Kind=10').Replace(' Input=3 ',' Input=7 ')
        'Tree swing input=1 frame=101 action=1 geometry=2->3'
        'Tree swing input=3 frame=107 action=4 geometry=3->5'
        'Tree swing input=5 frame=113 action=8 geometry=5->6'
        $receipt
    )
    $valid=@(Read-ViewInputs -Messages $lines -Worker 17 -Kind 9 -Inputs 2)
    if ($valid.Count -ne 2 -or $valid[0].Kind -ne 9 -or $valid[1].Kind -ne 10 -or
        $valid[0].Tree.CutId -ne 20 -or $valid[0].Combat.Attack -ne 0 -or
        $valid[0].Tree.Strikes.Count -ne 3 -or $valid[0].Tree.Strikes[1].Action -ne 4 -or
        $valid[0].Tree.Strikes[2].Before -ne 5 -or $valid[0].Tree.Strikes[2].After -ne 6 -or
        $valid[1].FrameId -ne 121 -or $valid[1].Active -or $valid[1].ContainsKey('Save') -or
        $valid[1].ContainsKey('Combat') -or $valid[1].ContainsKey('Tree')) {
        throw 'Lost the action, tree observation or inactive fall response.'
    }
    # A cut may be observed before the first Present ends. Final pose can
    # equal the response pose if the log stops while navigation catches up.
    foreach ($swings in 2,8,9) {
        $edge=$lines[0..2]
        $id=1
        $before=2
        for ($i=0;$i -lt $swings;++$i) {
            $frame=if ($i) {103+$i} else {101}
            $after=$before+3+$i
            $edge+="Tree swing input=$id frame=$frame action=$($i+1) geometry=$before->$after"
            $before=$after
            $id+=2+$i
        }
        $edge[2]=$edge[2].Replace('Control=7','Control=4').Replace(' Input=7 '," Input=$id ")
        $edge+=$receipt.Replace('Swings=3',"Swings=$swings").Replace('FallInput=7',"FallInput=$id").
            Replace('StumpGeometry=6',"StumpGeometry=$before").
            Replace('FinalPose=9','FinalPose=5').Replace('CutAt=1100','CutAt=1005').Replace('Log=1007','Log=99999')
        if ($swings -gt 8) {
            Assert-RejectedProbe $edge 9 'more swings than the native scenario permits' 2
            continue
        }
        $null=Read-ViewInputs -Messages $edge -Worker 17 -Kind 9 -Inputs 2
    }
    $mutations=@(
        @{
            'Kind=9'='Kind=5'; 'FirstPerson=0'='FirstPerson=1'; 'Sample=1'='Sample=2'; 'Views=1'='Views=2'
            'InputFrame=100'='InputFrame=99'; 'RegionLeft=500'='RegionLeft=501'; 'Serial=101'='Serial=121'
            'Windows=1'='Windows=1 Delta=1'; ' Frame=101'=' Frame=102'; 'AppliedFrame=101'='AppliedFrame=102'
        }
        @{
            'Attack=0'='Attack=3'; 'Hold=0'='Hold=1'; 'Sample=1'='Sample=2'; 'Input=1'='Input=6'
            'ActionSerial=1'='ActionSerial=2'; 'SourceGeneration=1'='SourceGeneration=2'; 'X=564'='X=628'
            'Created=1004'='Created=1002'; 'ActionRun=2147483657'='ActionRun=13'; 'Paint=0'='Paint=1004'
            'Hold=0 Frame'='hold=0 Frame'
        }
        @{
            'Kind=10'='Kind=8'; 'Sample=2'='Sample=1'; 'Control=7'='Control=3'; 'Revision=3'='Revision=2'
            'Run=2147483657'='Run=2'; 'Generation=0'='Generation=1'; ' Input=7 '=' Input=6 '
            'InputFrame=120'='InputFrame=119'; 'EnteredFrame=121'='EnteredFrame=122'; 'Views=1'='Views=0'
            'AppliedFrame=121'='AppliedFrame=120'; 'Windows=1'='Windows=1 FirstPerson=1'; 'Serial=121'='Serial=0'
        }
        @{
            'input=1'='input=2'; 'frame=101'='frame=102'; 'action=1'='action=2'; 'geometry=2'='geometry=1'
            'geometry=2->3'='geometry=2->2'; 'action=1 geometry'='action=-1 geometry'
        }
        @{
            'input=3'='input=1'; 'frame=107'='frame=103'; 'action=4'='action=1'; 'geometry=3'='geometry=4'
            'geometry=3->5'='geometry=3->3'; 'input=3 frame'='input=3 input=3 frame'
        }
        @{
            'input=5'='input=7'; 'frame=113'='frame=116'; 'action=8'='action=4'; 'geometry=5'='geometry=4'
            'geometry=5->6'='geometry=5->7'; 'frame=113 action'='frame=106 action'
            'action=8 geometry'='action=18446744073709551616 geometry'; '5->6'='5->6 extra=1'
        }
        @{
            ' PID=17'=' PID=16'; ' Run=2147483657'=' Run=1'; ' Generation=0'=' Generation=2'; ' Binding=1'=' Binding=3'
            ' Spatial=2'=' Spatial=0'; ' Epoch=3'=' Epoch=0'; ' Entity=1000'=' Entity=1001'
            ' EntityGeneration=1'=' EntityGeneration=0'; ' Lineage=1000'=' Lineage=1001'; ' Swings=3'=' Swings=1'
            ' SlashInput=1'=' SlashInput=3'; ' SlashFrame=101'=' SlashFrame=100'; ' SlashAction=1'=' SlashAction=3'
            ' InitialGeometry=2'=' InitialGeometry=0'; ' InitialNav=4'=' InitialNav=0'
            ' CutFrame=103'=' CutFrame=101'; ' CutAt=1100'=' CutAt=1004'; ' CutGeometry=3'=' CutGeometry=2'
            ' CutId=20'=' CutId=0'; ' CutNav=5'=' CutNav=4'; ' SplitFrame=116'=' SplitFrame=103'
            ' SplitAt=1700'=' SplitAt=1100'; ' StumpGeometry=6'=' StumpGeometry=3'
            ' Log=1007'=' Log=1000'; ' LogGeneration=1'=' LogGeneration=0'; ' LogGeometry=2'=' LogGeometry=0'
            ' SplitPose=2'=' SplitPose=0'; ' FallInput=7'=' FallInput=8'; ' FallFrame=121'=' FallFrame=120'
            ' PrePose=4'=' PrePose=2'; ' Pose=5'=' Pose=4'; ' PrePending=1'=' PrePending=0'; ' Pending=1'=' Pending=0'
            ' FinalFrame=131'=' FinalFrame=121'; ' FinalPose=9'=' FinalPose=4'; ' FinalNav=8'=' FinalNav=5'
            'SplitAt=1700'='SplitAt=2000'; 'SplitFrame=116'='SplitFrame=120'; 'Log=1007'='Log=100000'
            'CutId=20'='CutId=-1'; 'FinalNav=8'='FinalNav=18446744073709551616'; 'Pending=1 FinalFrame'='Pending=2 FinalFrame'
            'CutGeometry=3'='CutGeometry=4'; 'Swings=3'='Swings=2'
            ' FinalPose=9 '=' '; 'FinalFrame=131'='FinalFrame=131 Unknown=1'; 'PrePending=1'='PrePending=1 PrePending=1'
            'Entity=1000 EntityGeneration=1 Lineage=1000'='Entity=1001 EntityGeneration=1 Lineage=1001'
        }
    )
    $count=1 # Nine otherwise well-formed swings rejected above.
    for ($i=0;$i -lt $mutations.Count;++$i) {
        foreach ($word in $mutations[$i].Keys) {
            $bad=$lines.Clone()
            if (!$bad[$i].Contains($word)) {throw "Missing tree fixture token $word."}
            $bad[$i]=$bad[$i].Replace($word,$mutations[$i][$word])
            Assert-RejectedProbe $bad 9 "record $i $word" 2
            ++$count
        }
    }
    Assert-RejectedProbe $lines[0..5] 9 'missing tree' 2
    Assert-RejectedProbe $lines[0,2,3,4,5,6] 9 'missing slash receipt' 2
    Assert-RejectedProbe $lines[2,1,0,3,4,5,6] 9 'reversed views' 2
    Assert-RejectedProbe $lines[0,1,2,3,5,6] 9 'missing intermediate swing' 2
    Assert-RejectedProbe $lines[0,1,2,3,5,4,6] 9 'swapped swings' 2
    Assert-RejectedProbe ($lines+$lines[4]) 9 'duplicate swing' 2
    Assert-RejectedProbe $lines 9 'six requested inputs'
    Assert-RejectedProbe $lines 10 'fall as standalone run' 2
    Assert-RejectedProbe ($lines+$receipt) 9 'duplicate tree' 2
    Assert-RejectedProbe ($lines+$lines[1]) 9 'extra combat receipt' 2
    Assert-RejectedProbe ($lines+(New-SaveLine 1)) 9 'foreign save' 2
    Assert-RejectedProbe ($lines+(New-LoadLine 1)) 9 'foreign launch' 2
    $switch=@(1..6 | ForEach-Object {New-ProbeLine 0 $_})
    Assert-RejectedProbe ($switch+$receipt) 0 'foreign tree'
    Assert-RejectedProbe ($switch+$lines[3]) 0 'foreign swing'
    Write-Output "Kind 9 retained both samples and rejected $($count+14) malformed timelines."
}

foreach ($kind in 0,1,2,3,4,5,6,7,8) {
    $extra=0
    $lines=@(1..6 | ForEach-Object {New-ProbeLine $kind $_})
    if ($kind -eq 8) {
        $lines+=@(1..6 | ForEach-Object {New-SaveLine $_})
        $extra+=Test-SaveProbe $lines
    } elseif ($kind -ge 5) {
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
    if ($kind -eq 8) {
        $mutations+=@{
            'Kind=8'='Kind=7'; 'Windows=1'='Windows=2'; 'Views=1'='Views=0'; 'InputFrame=100'='InputFrame=99'
            'EnteredFrame=101'='EnteredFrame=100'; 'AppliedFrame=101'='AppliedFrame=102'
            'Serial=101'='Serial=0'; 'Input=1'='Input=4611686018427387905'; 'Views=1 Windows'='Views=1 Delta=1 Windows'
        }
    } elseif ($kind -ge 5) {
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

function Test-RainProbe {
    $plan=Get-ViewProbeScenario Rain
    if ($plan.Kind -ne 11 -or $plan.Name -cne 'Rain' -or $plan.Suite -cne 'rainpresent' -or
        $plan.NativeCase -cne 'UEgame.B05.World.RainPresentation' -or !$plan.Scenario -or
        $plan.DeltaUnit -cne 'view revision') {throw 'Wrong rescue rain scenario.'}

    $view=(New-ProbeLine 8 1).Replace('Kind=8','Kind=11').Replace(' Input=1 ',' Input=9 ')
    $rain='RainProbe PID=17 Run=2147483657 Generation=0 Control=4 Input=9 Frame=101 ' +
        'Binding=2 Spatial=3 Epoch=1 Entity=1000 EntityGeneration=1 HoldInput=3 ReleaseInput=6 Action=4 Projectile=25 ' +
        'HoldFrame=10 ReleaseFrame=30 IgniteFrame=40 RainFrame=90 ThinFrame=96 ' +
        'IgniteMs=167100 RainMs=180001 ThinMs=180520 BaseMs=180525 DrawMs=180530 ' +
        'InitialRadiusUm=280000 ThinRadiusUm=274100 InitialGeometry=1 ThinGeometry=5 ' +
        'InitialNav=6 PrePending=1 Pending=1 FinalFrame=108 FinalNav=10'
    $lines=@($view,$rain)
    $sample=@(Read-ViewInputs -Messages $lines -Worker 17 -Kind 11 -Inputs 1)
    if ($sample.Count -ne 1 -or $sample[0].Kind -ne 11 -or $sample[0].FrameId -ne 101 -or
        $sample[0].Rain.Count -ne 34 -or $sample[0].Rain.ThinRadiusUm -ne 274100 -or
        !$sample[0].Rain.Pending -or $sample[0].ContainsKey('Save') -or $sample[0].ContainsKey('Combat') -or
        $sample[0].ContainsKey('Tree')) {throw 'Missing rain sample or unrelated observation.'}

    # Allow the first rain millisecond, thinning at the input baseline,
    # and a rebuild that has already published at the first changed draw.
    $edge=$lines.Clone()
    $edge[0]=$edge[0].Replace('Active=1','Active=0')
    $edge[1]=$edge[1].Replace('ThinFrame=96','ThinFrame=100').Replace('IgniteMs=167100','IgniteMs=179999').
        Replace('RainMs=180001','RainMs=180000').Replace('ThinMs=180520','ThinMs=180525').
        Replace(' Pending=1 ',' Pending=0 ').Replace('DrawMs=180530','DrawMs=299999')
    $edge=$edge -creplace 'Run=2147483657','Run=18446744073709551615' -creplace 'Generation=0','Generation=3'
    $result=@(Read-ViewInputs -Messages $edge -Worker 17 -Kind 11 -Inputs 1)
    if ($result.Count -ne 1 -or $result[0].Rain.Pending -or $result[0].Active -or
        $result[0].Rain.Run -ne [uint64]::MaxValue -or $result[0].Rain.Generation -ne 3) {
        throw 'Lost a valid inactive rain observation or its full run identity.'
    }

    $mutations=@(
        @{
            'Kind=11'='Kind=10'; 'Sample=1'='Sample=2'; 'InputFrame=100'='InputFrame=99'
            'EnteredFrame=101'='EnteredFrame=100'; 'AppliedFrame=101'='AppliedFrame=102'
            'Serial=101'='Serial=0'; 'Views=1'='Views=2'; 'Windows=1'='Windows=0'
            'Views=1 Windows'='Views=1 FirstPerson=1 Windows'; 'Received=1001'='Received=1002'
            'Notifications=1'='Notifications=2'; 'BeginQpc=1005'='BeginQpc=1003'
        }
        @{
            ' PID=17'=' PID=42'; ' Run=2147483657'=' Run=33'; ' Generation=0'=' Generation=1'
            ' Control=4'=' Control=5'; ' Input=9'=' Input=8'; ' Frame=101'=' Frame=100'
            'Binding=2'='Binding=0'; 'Spatial=3'='Spatial=0'; 'Epoch=1'='Epoch=2'
            'Entity=1000'='Entity=1001'; 'EntityGeneration=1'='EntityGeneration=2'
            'HoldInput=3'='HoldInput=0'; 'ReleaseInput=6'='ReleaseInput=3'; ' ReleaseInput=6'=' ReleaseInput=9'
            'Action=4'='Action=0'; 'Projectile=25'='Projectile=0'
            'HoldFrame=10'='HoldFrame=0'; 'ReleaseFrame=30'='ReleaseFrame=10'
            'IgniteFrame=40'='IgniteFrame=30'; 'RainFrame=90'='RainFrame=40'
            'ThinFrame=96'='ThinFrame=90'; ' ThinFrame=96'=' ThinFrame=101'
            'IgniteMs=167100'='IgniteMs=180000'; ' IgniteMs=167100'=' IgniteMs=0'
            'RainMs=180001'='RainMs=179999'; 'ThinMs=180520'='ThinMs=180001'
            'BaseMs=180525'='BaseMs=180519'; 'DrawMs=180530'='DrawMs=180525'; ' DrawMs=180530'=' DrawMs=300000'
            'InitialRadiusUm=280000'='InitialRadiusUm=274100'; 'ThinRadiusUm=274100'='ThinRadiusUm=0'
            'InitialGeometry=1'='InitialGeometry=0'; 'ThinGeometry=5'='ThinGeometry=1'
            'InitialNav=6'='InitialNav=0'; 'FinalNav=10'='FinalNav=6'
            'PrePending=1'='PrePending=0'; ' Pending=1'=' Pending=2'; 'FinalFrame=108'='FinalFrame=101'
            ' FinalNav=10'=''; 'FinalFrame=108 FinalNav=10'='FinalFrame=108 FinalNav=18446744073709551616'
            'Spatial=3 Epoch=1'='Epoch=1 Spatial=3'; 'Binding=2 Spatial'='Binding=2 Binding=2 Spatial'
            ' Projectile=25'=' Projectile=-3'; 'Epoch=1 Entity'='epoch=1 Entity'
        }
    )
    $count=0
    for ($i=0;$i -lt $mutations.Count;++$i) {
        foreach ($word in $mutations[$i].Keys) {
            $bad=$lines.Clone()
            if (!$bad[$i].Contains($word)) {throw "Missing rain fixture token $word."}
            $bad[$i]=$bad[$i].Replace($word,$mutations[$i][$word])
            Assert-RejectedProbe $bad 11 "record $i $word" 1
            ++$count
        }
    }
    Assert-RejectedProbe @($view) 11 'missing rain' 1
    Assert-RejectedProbe ($lines+$rain) 11 'duplicate rain' 1
    Assert-RejectedProbe ($lines+$view) 11 'duplicate view' 1
    Assert-RejectedProbe $lines 11 'two requested rain samples' 2
    Assert-RejectedProbe ($lines+(New-SaveLine 1)) 11 'foreign checkpoint' 1
    Assert-RejectedProbe ($lines+(New-ActionLine 5 1)) 11 'foreign slash' 1
    Assert-RejectedProbe ($lines+(New-LoadLine 1)) 11 'foreign launch' 1
    Assert-RejectedProbe ($lines+'TreeProbe PID=17') 11 'foreign tree' 1
    Assert-RejectedProbe ($lines -creplace ' Input=9 ',' Input=4611686018427387904 ') 11 'axis input' 1
    $switch=@(1..6 | ForEach-Object {New-ProbeLine 0 $_})
    Assert-RejectedProbe ($switch+$rain) 0 'foreign rain'
    Write-Output "Kind 11 retained the rain sample and rejected $($count+10) malformed timelines."
}

Test-TreeProbe
Test-RainProbe

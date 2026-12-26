#Requires -Version 7.2
Set-StrictMode -Version Latest

# Keep each scenario and its unit together. The save probe has a distinct
# timeline even though the visible action after reopening is a view switch.
function Get-ViewProbeScenario([string]$Action) {
    $spec=switch ($Action) {
        Switch { @{Kind=0; Name='View'; DeltaUnit='view revision'
            Scenario='Six simulated V taps in the stationary rescue view'} }
        Turn { @{Kind=1; Name='Turn'; DeltaUnit='microdegrees of yaw'
            Scenario='Six first-person mouse turns, alternating +40 and -40 from rest'} }
        Move { @{Kind=2; Name='Move'; DeltaUnit='micrometres forward'
            Scenario='Six first-person forward starts with W from rest'} }
        Zoom { @{Kind=3; Name='Zoom'; DeltaUnit='thousandths of a centimetre'
            Scenario='Six mouse wheel zooms after entering map inspection in the rescue scene'} }
        Rotate { @{Kind=4; Name='Rotate'; DeltaUnit='thousandths of a degree'
            Scenario='Six alternating raw mouse drags of 40 units in inspection, scaled by Mouse2D sensitivity'} }
        Slash { @{Kind=5; Name='Slash'; DeltaUnit='blade'
            Scenario='Six horizontal swings from rest in third person'} }
        Aim { @{Kind=6; Name='Aim'; DeltaUnit='reticle'
            Scenario='Six first-person rock aim holds with interrupted cleanup'} }
        Launch { @{Kind=7; Name='Launch'; DeltaUnit='projectile'
            Scenario='Six first-person rock releases after holding aim'} }
        Save { @{Kind=8; Name='Save'; DeltaUnit='post-save view revision'
            Scenario='Six ordinary checkpoints followed by the first V tap after each verified gameplay reopening'} }
        Tree { @{Kind=9; Name='Tree'; DeltaUnit='blade then view revision'
            Scenario='First horizontal strike on a town tree after magic rescue, then a V tap as the log falls after further strikes'} }
        Rain { @{Kind=11; Name='Rain'; DeltaUnit='view revision'
            Scenario='One V tap during rain after a fireball ignites a tree and the thinning trunk triggers a navigation rebuild'} }
        default {throw "Unknown presentation action $Action."}
    }
    $spec.Suite=$spec.Name.ToLowerInvariant()+'present'
    $spec.NativeCase='UEgame.B05.World.'+$spec.Name+'Presentation'
    $spec
}

# Keep all samples, including inactive windows. Their display association
# is separate from the validity of the game-side timeline.
function Read-ViewInputs {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string[]]$Messages,
        [Parameter(Mandatory)][uint32]$Worker,
        [Parameter(Mandatory)][ValidateSet(0,1,2,3,4,5,6,7,8,9,11)][int]$Kind,
        [Parameter(Mandatory)][ValidateRange(1,1000)][int]$Inputs
    )
    $ErrorActionPreference='Stop'
    $rain=$kind -eq 11
    $rains=@($Messages | Where-Object {$_ -cmatch '^RainProbe(?:\s|$)'})
    if ($rains.Count -ne [int]$rain -or ($rain -and $Inputs -ne 1)) {
        throw 'Unexpected rain probe or input count.'
    }
    # Tree pairs two different responses in the same world. Only the first
    # has a combat receipt. The later V tap is unrelated to checkpointing.
    $tree=$kind -eq 9
    $trees=@($Messages | Where-Object {$_ -clike 'TreeProbe *'})
    $strikes=@($Messages | Where-Object {$_ -cmatch '^Tree swing(?:\s|$)'})
    if ($trees.Count -ne [int]$tree -or ($tree -and $Inputs -ne 2) -or (!$tree -and $strikes.Count)) {
        throw 'Unexpected tree probe or input count.'
    }
    $actions=@($Messages | Where-Object {$_ -clike 'CombatProbe *'})
    $combat=$kind -in 5,6,7
    $receipts=if ($combat) {$Inputs} else {[int]$tree}
    if ($actions.Count -ne $receipts) {
        throw 'Unexpected combat probe count.'
    }
    $loads=@($Messages | Where-Object {$_ -clike 'LaunchLoad *'})
    if (($kind -eq 7 -and $loads.Count -ne $Inputs) -or ($kind -ne 7 -and $loads.Count)) {
        throw 'Unexpected launch load count.'
    }
    $saves=@($Messages | Where-Object {$_ -clike 'SaveProbe *'})
    if (($kind -eq 8 -and $saves.Count -ne $Inputs) -or ($kind -ne 8 -and $saves.Count)) {
        throw 'Unexpected save probe count.'
    }
    $ids=[System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $frames=@(foreach ($line in $Messages) {
        if ($line -cnotlike 'ViewProbe Sample=*') {
            if (($tree -or $rain) -and $line -clike 'ViewProbe *') {throw 'Malformed view sample.'}
            continue
        }
        $x=@{}
        foreach ($pair in ($line.Split(' ') | Select-Object -Skip 1)) {
            if ($pair -cnotmatch '^[A-Za-z]+=[0-9]+\z') {throw 'Malformed view trace field.'}
            $k,$v=$pair.Split('=')
            $x.Add($k,[uint64]$v)
        }
        $common='Sample','PID','Run','Generation','Control','Input','Sent','Expected','Active','Received','Entered',
            'Applied','Revision','Frame','Drawn','BeginQpc','EndQpc','Starts','Ends','Notifications'
        foreach ($field in $common) {
            if (!$x.ContainsKey($field)) {throw "Missing $field in view trace."}
        }
        if ($x.PID -ne $worker -or $x.Starts -ne 1 -or $x.Ends -ne 1 -or $x.Notifications -ne 1 -or
            !$x.Control -or !$x.Sent -or $x.Active -gt 1 -or $x.Expected -ne $x.Received -or $x.Received -lt $x.Sent -or !$x.Revision -or
            !$x.Input -or !$x.Run -or !$x.Frame -or !$x.Received -or $x.Received -gt $x.Entered -or
            $x.Entered -gt $x.Applied -or $x.Applied -gt $x.Drawn -or $x.Drawn -gt $x.BeginQpc -or $x.BeginQpc -gt $x.EndQpc) {
            throw 'Missing or unordered view transition.'
        }
        if (!$kind -and ($x.ContainsKey('Kind') -or $x.Input -ge [uint64]4611686018427387904)) {
            throw 'Unexpected axis trace in switch run.'
        }
        $fall=$tree -and $x.Sample -eq 2
        if ($kind -eq 8 -or $fall -or $rain) {
            $fields=$common+@('Kind','Views','Windows','InputFrame','EnteredFrame','AppliedFrame','Serial')
            $expectedKind=if ($fall) {10} else {$kind}
            if ($x.Count -ne $fields.Count -or ($x.Keys | Where-Object {$_ -cnotin $fields}) -or
                !$x.Sample -or $x.Sample -gt $Inputs -or $x.Kind -ne $expectedKind -or $x.Views -ne 1 -or $x.Windows -ne 1 -or
                !$x.Serial -or !$x.InputFrame -or [decimal]$x.InputFrame+1 -ne $x.Frame -or
                $x.EnteredFrame -ne $x.Frame -or $x.AppliedFrame -ne $x.Frame -or
                $x.Input -ge [uint64]4611686018427387904) {
                throw 'Mismatched view switch or input frame.'
            }
            if ($kind -eq 8) {$x.Save=Read-SaveProbe $saves[$x.Sample-1] $x $ids}
        } elseif ($combat -or $tree) {
            $fields=$common+@('Kind','FirstPerson','Views','Windows','InputFrame','EnteredFrame','AppliedFrame','Serial',
                'RegionLeft','RegionTop','RegionRight','RegionBottom')
            foreach ($field in $fields) {
                if (!$x.ContainsKey($field)) {throw "Missing $field in action sample."}
            }
            if ($tree -and ($x.Sample -ne 1 -or $x.Count -ne $fields.Count -or ($x.Keys | Where-Object {$_ -cnotin $fields}))) {
                throw 'Unexpected tree slash sample.'
            }
            if ($x.Kind -ne $kind -or $x.FirstPerson -ne [int]($kind -in 6,7) -or $x.Views -ne 1 -or
                $x.Windows -ne 1 -or !$x.Serial -or !$x.InputFrame -or [decimal]$x.InputFrame+1 -ne $x.Frame -or
                $x.EnteredFrame -ne $x.Frame -or $x.AppliedFrame -ne $x.Frame -or
                $x.Input -ge [uint64]4611686018427387904 -or $x.RegionLeft+128 -ne $x.RegionRight -or
                $x.RegionTop+128 -ne $x.RegionBottom -or $x.RegionRight -gt 16384 -or $x.RegionBottom -gt 16384) {
                throw 'Mismatched action, camera or first response frame.'
            }
            $x.Combat=Read-CombatProbe $actions[$x.Sample-1] $x
            if ($kind -eq 7) {$x.Load=Read-LaunchLoad $loads[$x.Sample-1] $x}
        } elseif ($kind) {
            $fields='Kind','Views','Windows','InputFrame','EnteredFrame','AppliedFrame','Serial','Delta'
            if ($kind -lt 3) { $fields+='FirstPerson' }
            else { $fields+='Captured','CaptureFrame','MapLeft','MapTop','MapRight','MapBottom','AxisPpm' }
            foreach ($field in $fields) {
                if (!$x.ContainsKey($field)) {throw "Missing $field in axis sample."}
            }
            if ($x.Kind -ne $kind -or ($kind -lt 3 -and $x.FirstPerson -ne 1) -or $x.Views -ne 1 -or $x.Windows -ne 1 -or
                !$x.Serial -or !$x.Delta -or !$x.InputFrame -or $x.InputFrame -gt $x.EnteredFrame -or $x.EnteredFrame -ne $x.AppliedFrame -or
                $x.AppliedFrame -gt $x.Frame -or $x.Input -lt [uint64]4611686018427387904) {
                throw 'Axis sample lacks an unambiguous response.'
            }
            # The map consumes input on the next frame. Capture can follow later.
            # The raw drag is 40 units. Enhanced Input scales by Mouse2D sensitivity
            # and the map rotates half a degree per scaled unit. Allow quantization only.
            if ($kind -ge 3 -and ($x.ContainsKey('FirstPerson') -or $x.Captured -lt $x.Applied -or
                $x.Captured -gt $x.Drawn -or $x.CaptureFrame -ne $x.Frame -or
                $x.InputFrame+1 -ne $x.EnteredFrame -or ($kind -eq 3 -and ($x.Delta -ne 8000 -or $x.AxisPpm -ne 1000000)) -or
                ($kind -eq 4 -and (!$x.AxisPpm -or $x.AxisPpm -gt 9000000 -or
                    [math]::Abs(([decimal]$x.Delta*50)-$x.AxisPpm) -gt 25)) -or
                $x.MapRight -gt 16384 -or $x.MapBottom -gt 16384 -or $x.MapLeft+128 -gt $x.MapRight -or
                $x.MapTop+128 -gt $x.MapBottom)) {
                throw 'Invalid minimap input, delta, capture, paint or bounds.'
            }
        }
        $x.FrameId=$x.Frame
        $x
    })
    if ($frames.Count -ne $Inputs -or @($frames.Input | Sort-Object -Unique).Count -ne $Inputs -or
        @($frames.Run | Sort-Object -Unique).Count -ne 1 -or ($kind -notin 6,8,9 -and @($frames.Control | Sort-Object -Unique).Count -ne 1) -or
        @($frames.Generation | Sort-Object -Unique).Count -ne 1) {throw 'Missing, repeated or foreign input.'}
    $revisionStep = [int]($kind -in 0,8,9)
    for ($i=0;$i -lt $frames.Count;++$i) {
        if ($frames[$i].Sample -ne $i+1 -or ($i -gt 0 -and (
            ($kind -eq 7 -and $frames[$i].Load.Spatial -ne $frames[$i-1].Load.Spatial) -or
            ($kind -eq 6 -and $frames[$i].Control -ne $frames[$i-1].Control+1) -or
            ($tree -and $frames[$i].Control -lt $frames[$i-1].Control) -or
            ($kind -eq 8 -and ($frames[$i].Save.Request -le $frames[$i-1].EndQpc -or
                $frames[$i].Save.RequestFrame -le $frames[$i-1].Frame -or
                [decimal]$frames[$i-1].Control+$frames[$i].Save.Interruptions -ne $frames[$i].Control -or
                $frames[$i].Input -le $frames[$i-1].Input+1)) -or
            ($combat -and $frames[$i].Combat.Step -le $frames[$i-1].Combat.Step) -or
            ($kind -in 5,7 -and ($frames[$i].Combat.ActionSerial -le $frames[$i-1].Combat.ActionSerial -or
                $frames[$i].Combat.Source -ne $frames[$i-1].Combat.Source -or
                $frames[$i].Combat.SourceGeneration -ne $frames[$i-1].Combat.SourceGeneration)) -or
            ($kind -in 3,4 -and $frames[$i].AxisPpm -ne $frames[$i-1].AxisPpm) -or
            [decimal]$frames[$i].Revision -ne [decimal]$frames[$i-1].Revision+$revisionStep -or
            ($kind -and $frames[$i].Serial -le $frames[$i-1].Serial) -or $frames[$i].Input -le $frames[$i-1].Input -or
            $frames[$i].Frame -le $frames[$i-1].Frame -or $frames[$i].Sent -le $frames[$i-1].EndQpc))) {
            throw 'Out-of-order or interrupted probe inputs.'
        }
    }
    if ($tree) {$frames[0].Tree=Read-TreeProbe $trees[0] $frames[0] $frames[1] $strikes}
    if ($rain) {$frames[0].Rain=Read-RainProbe $rains[0] $frames[0]}
    $frames
}

# Fireball and rain are preconditions. Only the subsequent V tap is timed
# for presentation. The millisecond fields are on the environment clock.
function Read-RainProbe([string]$Line,$View) {
    $keys='PID','Run','Generation','Control','Input','Frame'
    $fields=$keys+@('Binding','Spatial','Epoch','Entity','EntityGeneration','HoldInput','ReleaseInput',
        'Action','Projectile','HoldFrame','ReleaseFrame','IgniteFrame','RainFrame','ThinFrame',
        'IgniteMs','RainMs','ThinMs','BaseMs','DrawMs','InitialRadiusUm','ThinRadiusUm',
        'InitialGeometry','ThinGeometry','InitialNav','PrePending','Pending','FinalFrame','FinalNav')
    $parts=$Line.Split(' ')
    if ($parts.Count -ne $fields.Count+1) {throw 'Incomplete or extra rain fields.'}
    $r=@{}
    for ($i=0;$i -lt $fields.Count;++$i) {
        if ($parts[$i+1] -cnotmatch '^([A-Za-z]+)=([0-9]+)\z' -or $Matches[1] -cne $fields[$i]) {
            throw "Malformed rain field $($fields[$i])."
        }
        $r[$fields[$i]]=[uint64]$Matches[2]
    }
    foreach ($field in $keys) {
        if ($r[$field] -ne $View[$field]) {throw "Wrong rain $field."}
    }
    if (!$r.Binding -or !$r.Spatial -or $r.Epoch -ne 1 -or $r.Entity -ne 1000 -or
        $r.EntityGeneration -ne 1 -or !$r.Action -or !$r.Projectile -or
        !$r.HoldInput -or $r.HoldInput -ge $r.ReleaseInput -or $r.ReleaseInput -ge $View.Input) {
        throw 'Missing rescue tree or fireball input identity.'
    }
    if (!$r.HoldFrame -or $r.HoldFrame -ge $r.ReleaseFrame -or $r.ReleaseFrame -ge $r.IgniteFrame -or
        $r.IgniteFrame -ge $r.RainFrame -or $r.RainFrame -ge $r.ThinFrame -or $r.ThinFrame -gt $View.InputFrame -or
        !$r.IgniteMs -or $r.IgniteMs -ge 180000 -or $r.RainMs -lt 180000 -or $r.RainMs -ge $r.ThinMs -or
        $r.ThinMs -gt $r.BaseMs -or $r.BaseMs -ge $r.DrawMs -or $r.DrawMs -ge 300000) {
        throw 'Unordered fireball, rain, thinning or view response.'
    }
    # The navigation rebuild must be pending at the baseline. It can
    # complete by the first changed draw. Preserve both observations.
    if (!$r.ThinRadiusUm -or $r.ThinRadiusUm -ge $r.InitialRadiusUm -or
        !$r.InitialGeometry -or $r.InitialGeometry -ge $r.ThinGeometry -or
        !$r.InitialNav -or $r.InitialNav -ge $r.FinalNav -or $r.PrePending -ne 1 -or
        $r.Pending -gt 1 -or $r.FinalFrame -le $View.Frame) {
        throw 'Missing rain thinning or navigation update.'
    }
    $r
}

function Read-CombatProbe([string]$Line,$View) {
    $c=@{}
    foreach ($pair in ($Line.Split(' ') | Select-Object -Skip 1)) {
        if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z') {throw 'Malformed action receipt.'}
        $c.Add($Matches[1],[uint64]$Matches[2])
    }
    $fields='Sample','PID','Input','Attack','Hold','Frame','Received','Queued','Entered','Created','Settled',
        'Step','ActionRun','Source','SourceGeneration','ActionSerial','Entity','Paint','X','Y'
    if ($c.Count -ne $fields.Count -or ($c.Keys | Where-Object {$_ -cnotin $fields})) {
        throw 'Incomplete or unexpected action fields.'
    }
    foreach ($field in 'Sample','PID','Input','Frame','Received') {
        if ($View[$field] -ne $c[$field]) {throw "Wrong action $field."}
    }
    $attack=if ($View.Kind -in 5,9) {0} else {3}
    if ($c.Attack -ne $attack -or $c.Hold -ne [int]($View.Kind -eq 6) -or
        !$c.Step -or $c.Settled -lt $View.Applied -or $c.Settled -gt $View.Drawn -or
        $c.X -lt $View.RegionLeft -or $c.X -ge $View.RegionRight -or
        $c.Y -lt $View.RegionTop -or $c.Y -ge $View.RegionBottom) {throw 'Wrong attack, step or region.'}
    if ($c.Hold) {
        if ($c.Queued -or $c.Entered -or $c.Created -or $c.ActionRun -or $c.Source -or $c.SourceGeneration -or
            $c.ActionSerial -or $c.Entity -or $c.Paint -lt $View.Drawn -or $c.Paint -gt $View.BeginQpc) {
            throw 'Unexpected attack or missing aim paint.'
        }
    } elseif ($c.Paint -or $c.ActionRun -ne $View.Run -or !$c.Source -or !$c.SourceGeneration -or
        !$c.ActionSerial -or !$c.Entity -or
        $c.Queued -lt $View.Applied -or $c.Entered -lt $c.Queued -or $c.Created -lt $c.Entered -or
        $c.Created -gt $c.Settled) {throw 'Missing committed action or inconsistent action timeline.'}
    $c
}

# The first swing makes the original cut. Further swings separate a log.
# Navigation must still be pending at both ends of the V response, then
# advance after the observation. Keep the IDs from the same simulated run.
function Read-TreeProbe([string]$Line,$Slash,$Fall,[string[]]$Strikes) {
    $fields='PID','Run','Generation','Binding','Spatial','Epoch','Entity','EntityGeneration','Lineage',
        'Swings','SlashInput','SlashFrame','SlashAction','InitialGeometry','InitialNav','CutFrame','CutAt',
        'CutGeometry','CutId','CutNav','SplitFrame','SplitAt','StumpGeometry','Log','LogGeneration','LogGeometry',
        'SplitPose','FallInput','FallFrame','PrePose','Pose','PrePending','Pending','FinalFrame','FinalPose','FinalNav'
    $t=@{}
    foreach ($pair in ($Line.Split(' ') | Select-Object -Skip 1)) {
        if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z' -or $Matches[1] -cnotin $fields) {
            throw 'Malformed tree observation.'
        }
        $t.Add($Matches[1],[uint64]$Matches[2])
    }
    if ($t.Count -ne $fields.Count) {throw 'Missing tree fields.'}
    foreach ($field in 'PID','Run','Generation') {
        if ($t[$field] -ne $Slash[$field]) {throw "Wrong tree $field."}
    }
    if (!$t.Spatial -or !$t.Epoch -or $t.Binding -ne $Slash.Combat.SourceGeneration -or
        $t.SlashAction -ne $Slash.Combat.ActionSerial -or $t.SlashInput -ne $Slash.Input -or
        $t.SlashFrame -ne $Slash.Frame -or $t.FallInput -ne $Fall.Input -or $t.FallFrame -ne $Fall.Frame -or
        $t.Swings -lt 2 -or $t.Swings -gt 8 -or $t.Swings -ne $Strikes.Count) {
        throw 'Inconsistent tree binding, swings or response identity.'
    }
    # The town revisit selects the first planted tree. New wood IDs are
    # allocated below the grass range by LandscapeAssembly.
    if ($t.Entity -ne 1000 -or $t.Lineage -ne $t.Entity -or !$t.EntityGeneration -or
        $t.Log -le $t.Entity -or $t.Log -ge 100000 -or !$t.LogGeneration -or !$t.LogGeometry -or
        !$t.CutId -or !$t.InitialGeometry -or $t.InitialGeometry -ge $t.CutGeometry -or
        $t.CutGeometry -ge $t.StumpGeometry) {
        throw 'Invalid tree lineage, initial cut or new log.'
    }
    # The render thread can still be presenting while the game advances.
    if ($t.SlashFrame -ge $t.CutFrame -or $t.CutFrame -ge $t.SplitFrame -or
        $t.SplitFrame -ge $Fall.InputFrame -or $t.FallFrame -ge $t.FinalFrame -or
        $Slash.Drawn -ge $t.CutAt -or $t.CutAt -ge $t.SplitAt -or $t.SplitAt -ge $Fall.Sent) {
        throw 'Unordered cut, split or falling-tree response.'
    }
    if (!$t.SplitPose -or $t.SplitPose -ge $t.PrePose -or $t.PrePose -ge $t.Pose -or
        $t.Pose -gt $t.FinalPose -or $t.PrePending -ne 1 -or $t.Pending -ne 1 -or
        !$t.InitialNav -or $t.InitialNav -ge $t.CutNav -or $t.CutNav -ge $t.FinalNav) {
        throw 'Missing log motion, pending navigation or publication.'
    }
    # Each swing can commit several geometric changes. The first cut is
    # observed during the opening swing, before the next strike begins.
    $previous=$null
    $t.Strikes=@(foreach ($row in $Strikes) {
        if ($row -cnotmatch '^Tree swing input=([0-9]+) frame=([0-9]+) action=([0-9]+) geometry=([0-9]+)->([0-9]+)\z') {
            throw 'Malformed tree swing.'
        }
        $hit=@{Input=[uint64]$Matches[1]; Frame=[uint64]$Matches[2]; Action=[uint64]$Matches[3]
            Before=[uint64]$Matches[4]; After=[uint64]$Matches[5]}
        if ($hit.Input -ge $Fall.Input -or $hit.Frame -ge $t.SplitFrame -or $hit.After -le $hit.Before) {
            throw 'Tree swing outside the cut timeline or without a committed change.'
        }
        if (!$previous) {
            if ($hit.Input -ne $Slash.Input -or $hit.Frame -ne $Slash.Frame -or
                $hit.Action -ne $Slash.Combat.ActionSerial -or $hit.Before -ne $t.InitialGeometry -or
                $hit.After -lt $t.CutGeometry) {
                throw 'First swing does not match the measured slash and opening.'
            }
        } elseif ($hit.Input -le $previous.Input -or $hit.Frame -le $previous.Frame -or
            $hit.Frame -le $t.CutFrame -or $hit.Action -le $previous.Action -or $hit.Before -ne $previous.After) {
            throw 'Reordered tree swings or discontinuous geometry.'
        }
        $previous=$hit
        $hit
    })
    if ($previous.After -ne $t.StumpGeometry) {throw 'Final swing did not produce the reported stump.'}
    $t
}

# Timed observations around a rock release. A single projectile is still
# a valid sample. Never let a lighter frame count as loaded or disappear.
function Read-LaunchLoad([string]$Line,$View) {
    $x=@{}
    foreach ($pair in ($Line.Split(' ') | Select-Object -Skip 1)) {
        if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z') {throw 'Malformed launch observation.'}
        $x.Add($Matches[1],[uint64]$Matches[2])
    }
    $keys='Sample','PID','Run','Generation','Control','Input','InputFrame','Frame'
    $bits='RescueBefore','Rescue','ReadyBefore','Ready','ChildBefore','Child','NewRock','Unique','Concurrent','Loaded'
    $fields=$keys+$bits+@('Binding','Spatial','PreBegin','PreEnd','RawAt','DrawBegin','DrawEnd',
        'EnemiesBefore','Enemies','TargetBefore','Target','PreExisting','Live','Advanced')
    if ($x.Count -ne $fields.Count -or ($fields | Where-Object {!$x.ContainsKey($_)})) {
        throw 'Incomplete or unexpected launch observation.'
    }
    foreach ($field in $keys) {
        if ($x[$field] -ne $View[$field]) {throw "Wrong launch $field."}
    }
    if (!$x.Binding -or $x.Binding -ne $View.Combat.SourceGeneration -or !$x.Spatial -or
        $x.PreBegin -lt $View.Received -or $x.PreEnd -lt $x.PreBegin -or
        $x.RawAt -lt $x.PreEnd -or $x.RawAt -gt $View.Entered -or
        $x.DrawBegin -lt $View.Combat.Settled -or $x.DrawEnd -lt $x.DrawBegin -or $x.DrawEnd -gt $View.Drawn) {
        throw 'Wrong launch binding or sampling interval.'
    }
    if (($bits | Where-Object {$x[$_] -gt 1}) -or $x.Enemies -gt 5 -or $x.EnemiesBefore -gt 5 -or
        $x.TargetBefore -gt 2 -or $x.Target -gt 2 -or $x.Advanced -gt $x.PreExisting -or
        $x.PreExisting -ge $View.Combat.ActionSerial -or $x.Live -gt ([decimal]$x.PreExisting+$x.NewRock) -or
        $x.Live -lt ([decimal]$x.Advanced+$x.NewRock)) {throw 'Inconsistent launch counts.'}
    $concurrent=$x.Unique -and $x.NewRock -and $x.Advanced
    $loaded=$concurrent -and $x.RescueBefore -and $x.Rescue -and $x.ReadyBefore -and $x.Ready -and
        $x.ChildBefore -and $x.Child -and $x.EnemiesBefore -eq 5 -and $x.Enemies -eq 5 -and
        $x.TargetBefore -ne 2 -and $x.Target -ne 2
    if ($x.Concurrent -ne [int][bool]$concurrent -or $x.Loaded -ne [int][bool]$loaded) {
        throw 'Unsubstantiated launch load.'
    }
    $x.TwoPriorAdvanced=[bool]($loaded -and $x.Advanced -ge 2)
    $x
}

# Control is closed from observed Capture through the last Commit tick.
# Engine pause and player freeze are distinct. Keep the original observations
# so the caller can derive wall-clock bounds with the actual QPC frequency.
function Read-SaveProbe([string]$Line,$View,[System.Collections.Generic.HashSet[string]]$Ids) {
    $keys='Sample','PID','Run','Generation','Control','Input','InputFrame','Frame'
    $counts='CommitTicks','FrozenTicks','PausedTicks','Interruptions'
    $fields=$keys+$counts+@('Request','Capture','CommitFirst','CommitLast','Opened','Baseline',
        'RequestFrame','CommitFrame','CheckpointHigh','CheckpointLow','CommitHigh','CommitLow')
    $s=@{}
    foreach ($pair in ($Line.Split(' ') | Select-Object -Skip 1)) {
        if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z' -or $Matches[1] -cnotin $fields) {
            throw 'Malformed save observation.'
        }
        $s.Add($Matches[1],[uint64]$Matches[2])
    }
    if ($s.Count -ne $fields.Count) {throw 'Missing save fields.'}
    foreach ($field in $keys) {
        if ($s[$field] -ne $View[$field]) {throw "Wrong save $field."}
    }
    if (!$s.Request -or $s.Request -gt $s.Capture -or $s.Capture -ge $s.CommitFirst -or
        $s.CommitFirst -gt $s.CommitLast -or $s.CommitLast -ge $s.Opened -or
        $s.Opened -gt $s.Baseline -or $s.Baseline -gt $View.Sent) {
        throw 'Missing or unordered save, commit or reopened baseline.'
    }
    if (($counts | Where-Object {$s[$_] -gt [int]::MaxValue}) -or
        !$s.RequestFrame -or $s.RequestFrame -ge $s.CommitFrame -or
        [decimal]$s.CommitFrame+$s.CommitTicks -ne $s.InputFrame -or
        $s.CommitTicks -lt 2 -or $s.FrozenTicks -ne $s.CommitTicks -or
        [decimal]$s.RequestFrame+$s.PausedTicks -ge $s.InputFrame -or
        !$s.Interruptions -or $s.Interruptions -ge $s.Control) {
        throw 'Invalid save frame, freeze, pause or interruption counts.'
    }
    # Pair both unsigned halves exactly, including values above Int64.MaxValue.
    foreach ($prefix in 'Checkpoint','Commit') {
        $high=$s[$prefix+'High']
        $low=$s[$prefix+'Low']
        if ((!$high -and !$low) -or !$Ids.Add(('{0:X16}{1:X16}' -f $high,$low))) {
            throw 'Missing or reused checkpoint or commit identity.'
        }
    }
    $s
}

Export-ModuleMember -Function Read-ViewInputs,Get-ViewProbeScenario

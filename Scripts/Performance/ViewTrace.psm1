#Requires -Version 7.2
Set-StrictMode -Version Latest

# Keep all samples, including inactive windows. Their display association
# is separate from the validity of the game-side timeline.
function Read-ViewInputs {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string[]]$Messages,
        [Parameter(Mandatory)][uint32]$Worker,
        [Parameter(Mandatory)][ValidateRange(0,7)][int]$Kind,
        [Parameter(Mandatory)][ValidateRange(1,1000)][int]$Inputs
    )
    $ErrorActionPreference='Stop'
    $actions=@($Messages | Where-Object {$_ -clike 'CombatProbe *'})
    if (($Kind -ge 5 -and $actions.Count -ne $Inputs) -or ($Kind -lt 5 -and $actions.Count)) {
        throw 'Unexpected combat probe count.'
    }
    $loads=@($Messages | Where-Object {$_ -clike 'LaunchLoad *'})
    if (($kind -eq 7 -and $loads.Count -ne $Inputs) -or ($kind -ne 7 -and $loads.Count)) {
        throw 'Unexpected launch load count.'
    }
    $frames=@(foreach ($line in $Messages) {
        if ($line -cnotlike 'ViewProbe Sample=*') {continue}
        $x=@{}
        foreach ($pair in ($line.Split(' ') | Select-Object -Skip 1)) {
            if ($pair -cnotmatch '^[A-Za-z]+=[0-9]+\z') {throw 'Malformed view trace field.'}
            $k,$v=$pair.Split('=')
            $x.Add($k,[uint64]$v)
        }
        foreach ($field in 'Sample','PID','Run','Generation','Control','Input','Sent','Expected','Active','Received','Entered',
                'Applied','Revision','Frame','Drawn','BeginQpc','EndQpc','Starts','Ends','Notifications') {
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
        if ($kind -ge 5) {
            foreach ($field in 'Kind','FirstPerson','Views','Windows','InputFrame','EnteredFrame','AppliedFrame','Serial',
                'RegionLeft','RegionTop','RegionRight','RegionBottom') {
                if (!$x.ContainsKey($field)) {throw "Missing $field in action sample."}
            }
            if ($x.Kind -ne $kind -or $x.FirstPerson -ne [int]($kind -ne 5) -or $x.Views -ne 1 -or
                $x.Windows -ne 1 -or !$x.Serial -or !$x.InputFrame -or $x.InputFrame+1 -ne $x.Frame -or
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
        @($frames.Run | Sort-Object -Unique).Count -ne 1 -or ($kind -ne 6 -and @($frames.Control | Sort-Object -Unique).Count -ne 1) -or
        @($frames.Generation | Sort-Object -Unique).Count -ne 1) {throw 'Missing, repeated or foreign input.'}
    $revisionStep = [int]($kind -eq 0)
    for ($i=0;$i -lt $frames.Count;++$i) {
        if ($frames[$i].Sample -ne $i+1 -or ($i -gt 0 -and (
            ($kind -eq 7 -and $frames[$i].Load.Spatial -ne $frames[$i-1].Load.Spatial) -or
            ($kind -eq 6 -and $frames[$i].Control -ne $frames[$i-1].Control+1) -or
            ($kind -ge 5 -and $frames[$i].Combat.Step -le $frames[$i-1].Combat.Step) -or
            ($kind -in 5,7 -and ($frames[$i].Combat.ActionSerial -le $frames[$i-1].Combat.ActionSerial -or
                $frames[$i].Combat.Source -ne $frames[$i-1].Combat.Source -or
                $frames[$i].Combat.SourceGeneration -ne $frames[$i-1].Combat.SourceGeneration)) -or
            ($kind -in 3,4 -and $frames[$i].AxisPpm -ne $frames[$i-1].AxisPpm) -or
            $frames[$i].Revision -ne $frames[$i-1].Revision+$revisionStep -or
            ($kind -and $frames[$i].Serial -le $frames[$i-1].Serial) -or $frames[$i].Input -le $frames[$i-1].Input -or
            $frames[$i].Frame -le $frames[$i-1].Frame -or $frames[$i].Sent -le $frames[$i-1].EndQpc))) {
            throw 'Out-of-order or interrupted probe inputs.'
        }
    }
    $frames
}

function Read-CombatProbe([string]$Line,$View) {
    $c=@{}
    foreach ($pair in ($Line.Split(' ') | Select-Object -Skip 1)) {
        if ($pair -cnotmatch '^([A-Za-z]+)=([0-9]+)\z') {throw 'Malformed action receipt.'}
        $c.Add($Matches[1],[uint64]$Matches[2])
    }
    $fields='Sample','PID','Input','Attack','Hold','Frame','Received','Queued','Entered','Created','Settled',
        'Step','ActionRun','Source','SourceGeneration','ActionSerial','Entity','Paint','X','Y'
    if ($c.Count -ne $fields.Count -or ($fields | Where-Object {!$c.ContainsKey($_)})) {
        throw 'Incomplete or unexpected action fields.'
    }
    foreach ($field in 'Sample','PID','Input','Frame','Received') {
        if ($View[$field] -ne $c[$field]) {throw "Wrong action $field."}
    }
    if ($c.Attack -ne @(0,3,3)[$View.Kind-5] -or $c.Hold -ne [int]($View.Kind -eq 6) -or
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

Export-ModuleMember -Function Read-ViewInputs

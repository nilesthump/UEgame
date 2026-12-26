#Requires -Version 7.2
Set-StrictMode -Version Latest

# Keep all samples, including inactive windows. Their display association
# is separate from the validity of the game-side timeline.
function Read-ViewInputs {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string[]]$Messages,
        [Parameter(Mandatory)][uint32]$Worker,
        [Parameter(Mandatory)][ValidateRange(0,4)][int]$Kind,
        [Parameter(Mandatory)][ValidateRange(1,1000)][int]$Inputs
    )
    $ErrorActionPreference='Stop'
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
        if ($kind) {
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
        @($frames.Run | Sort-Object -Unique).Count -ne 1 -or @($frames.Control | Sort-Object -Unique).Count -ne 1 -or
        @($frames.Generation | Sort-Object -Unique).Count -ne 1) {throw 'Missing, repeated or foreign input.'}
    $revisionStep = [int]($kind -eq 0)
    for ($i=0;$i -lt $frames.Count;++$i) {
        if ($frames[$i].Sample -ne $i+1 -or ($i -gt 0 -and (
            ($kind -in 3,4 -and $frames[$i].AxisPpm -ne $frames[$i-1].AxisPpm) -or
            $frames[$i].Revision -ne $frames[$i-1].Revision+$revisionStep -or
            ($kind -and $frames[$i].Serial -le $frames[$i-1].Serial) -or $frames[$i].Input -le $frames[$i-1].Input -or
            $frames[$i].Frame -le $frames[$i-1].Frame -or $frames[$i].Sent -le $frames[$i-1].EndQpc))) {
            throw 'Out-of-order or interrupted probe inputs.'
        }
    }
    $frames
}

Export-ModuleMember -Function Read-ViewInputs

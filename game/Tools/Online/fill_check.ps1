
$ZonePackage = '/Game/BrokenSky/Maps/L_Zone'

function Get-MapPackage([string]$Text) {
    if ($Text -match '^\s*(?:[A-Za-z0-9.\-]+(?::\d+)?)?(/Game(?:/[A-Za-z0-9_]+)+)(?:\.[A-Za-z0-9_]+)?(?:[?#].*)?\s*$') { return $Matches[1] }
    return $null
}

if (-not ('BSOnline.Ending' -as [type])) {
    Add-Type -Namespace BSOnline -Name Ending -MemberDefinition @'
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool TerminateProcess(IntPtr process, uint exitCode);
'@
}
$RunnerExitCode = 0x42534B4C

function Stop-OwnProgram($Process, [int]$WaitMs = 15000, [switch]$EvenIfEnded, [Nullable[datetime]]$Before = $null) {
    if (-not $EvenIfEnded -and $Process.HasExited) { return [pscustomobject]@{ At = $null; Said = 'it had ended by itself' } }
    $before = if ($null -ne $Before) { [datetime]$Before } else { [datetime]::UtcNow }
    $taken, $why = $false, ''
    try {
        $taken = [BSOnline.Ending]::TerminateProcess($Process.Handle, [uint32]$RunnerExitCode)
        if (-not $taken) { $why = ([ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())).Message }
    } catch { $why = $_.Exception.Message }
    if (-not $Process.WaitForExit($WaitMs)) { return [pscustomobject]@{ At = $null; Said = "it was still running $($WaitMs / 1000) s after the call to end it$(if ($why) { " ($why)" })" } }
    $code = $Process.ExitCode
    $exit = $Process.ExitTime.ToUniversalTime()
    if (-not $taken) { return [pscustomobject]@{ At = $null; Said = "the call to end it was refused ($why): it ended by itself, exit code $code" } }
    if ($code -ne $RunnerExitCode) { return [pscustomobject]@{ At = $null; Said = "it ended with exit code $code, not the runner's ($RunnerExitCode)" } }
    if ($exit -lt $before) { return [pscustomobject]@{ At = $null; Said = "it ended at $($exit.ToString('HH:mm:ss.fff')) UTC, before the call" } }
    return [pscustomobject]@{ At = $exit; Said = "ended by the runner's call at $($exit.ToString('HH:mm:ss.fff')) UTC" }
}

$Sign = '(?:[0-9a-f]{8}|broken)'                                    # %08x of a 32-bit number, or "broken"
$Count = '(?:0|[1-9]\d{0,9})'                                       # %d: no leading zero (and read with Read-Count)
$KindName = '[A-Za-z_]+'                                            # a kind from the data file
$ProbeKind = "(?<kind>$KindName|\?): blocked (?<y>$Count) of (?<x>$Count), cut out of the navigation (?<w>$Count) of (?<z>$Count)"
$ProbeLine = "^World fill probe \(server\): (?<body>.*); navigation system: (?<nav>yes|no), a navigation mesh beside (?<beside>$Count) of (?<all>$Count) samples; share blocked (?<share>\d+\.\d{2})\s*$"
$PlacedLine = "^World fill: placed $Count \((?:$KindName $Count(?:, $KindName $Count)*)?\) in $Count parts, (?<b>$Count) of them blocking \(sign (?<s>$Sign)\); left out: (?:none|[a-z][a-z ]*[a-z](?: \(-BSWorldFillDrop, a test\))? $Count(?:, [a-z][a-z ]*[a-z](?: \(-BSWorldFillDrop, a test\))? $Count)*); \d+\.\d{2} s(?:; drawn: no)?\s*$"

function Test-Counts([string]$Payload) {
    foreach ($token in [regex]::Matches($Payload, '(?<![0-9A-Za-z.])\d+(?![0-9A-Za-z.])')) {
        if ($null -eq (Read-Count $token.Value)) { return $false }
    }
    return $true
}

function Read-Count([string]$Text) {
    $value = 0
    if ([int]::TryParse($Text, [Globalization.NumberStyles]::None, [Globalization.CultureInfo]::InvariantCulture, [ref]$value)) { return $value }
    return $null
}
$FillLine = '^\[[^\]]*\]\[\s*\d+\]LogBrokenSky: (?:(?<lvl>[A-Za-z]+): )?(World fill.*)$'
$VerdictLines = @(
    @('the same', "^World fill at join \(server\): the same: player (?<p>.+?), visit (?<v>$Count): he holds (?<tn>$Count) blocking \(sign (?<ts>$Sign)\), this server (?<on>$Count) \(sign (?<os>$Sign)\)\s*$", 'Display'),
    @('NOT the same', "^World fill at join \(server\): NOT the same: player (?<p>.+?), visit (?<v>$Count): he holds (?<tn>$Count) blocking \(sign (?<ts>$Sign)\), this server (?<on>$Count) \(sign (?<os>$Sign)\)\. His client takes this server's rows\s*$", 'Warning'))
$JoinLines = @(
    @('the same', "^World fill at join: the same as the server's \(player (?<p>.+?), visit (?<v>$Count)\): the server holds (?<tn>$Count) blocking \(sign (?<ts>$Sign)\)\s*$", 'Display'),
    @('repaired', "^World fill at join: repaired in L_Zone \(player (?<p>.+?), visit (?<v>$Count)\): (?<r>$Count) rows put right \((?<a>$Count) of the server's added, (?<d>$Count) of this machine's taken away\) in (?<k>$Count) of (?<kk>$Count) bands; the server holds (?<tn>$Count) blocking \(sign (?<ts>$Sign)\), this machine held (?<on>$Count) \(sign (?<os>$Sign)\) and holds (?<nn>$Count) \(sign (?<ns>$Sign)\) now\s*$", 'Warning'),
    @('NOT repaired', "^World fill at join: NOT repaired \(player (?<p>.+?), visit (?<v>$Count)\): (?<why>.+); the server holds (?<tn>$Count) blocking \(sign (?<ts>$Sign)\), this machine (?<on>$Count) \(sign (?<os>$Sign)\)\. The game goes on, and the server's guard of movement decides where a hero can walk\s*$", 'Error'),
    @('no answer', "^World fill at join: no answer from the server in $Count s \(player (?<p>.+?), visit (?<v>$Count)\): this machine (?<on>$Count) blocking \(sign (?<os>$Sign)\)\s*$", 'Error'))

function Read-JoinWord([string]$Payload, [object[]]$Patterns, [string]$Level) {
    if (-not (Test-Counts $Payload)) { return $null }
    foreach ($pattern in $Patterns) {
        if ($Payload -match $pattern[1]) {
            if ($Level -cne $pattern[2]) { return $null }
            $visit, $theirs, $ours, $now = (Read-Count $Matches['v']), $null, $null, $null
            if ($null -eq $visit) { return $null }
            if ($pattern[0] -eq 'repaired') {
                $tally = @('r', 'a', 'd', 'k', 'kk', 'on', 'nn', 'tn' | ForEach-Object { Read-Count $Matches[$_] })
                if (@($tally | Where-Object { $null -eq $_ }).Count) { return $null }
                $r, $a, $d, $k, $kk, $held, $holds, $server = $tally
                if ($r -ne $a + $d -or $r -lt 1 -or $kk -ne 64 -or $k -lt 1 -or $k -gt $kk) { return $null }
                if ($held + $a - $d -ne $holds -or $holds -ne $server -or $Matches['ns'] -ne $Matches['ts']) { return $null }
                if ($d -gt $held -or $a -gt $server) { return $null }
                $now = "$holds blocking, sign $($Matches['ns'])"
            }
            foreach ($side in 't', 'o') {
                if (-not $Matches["${side}n"]) { continue }
                $n = Read-Count $Matches["${side}n"]
                if ($null -eq $n) { return $null }
                if ($side -eq 't') { $theirs = "$n blocking, sign $($Matches['ts'])" } else { $ours = "$n blocking, sign $($Matches['os'])" }
            }
            return [pscustomobject]@{ Word = $pattern[0]; Player = $Matches['p']; Visit = $visit; InVisit = 0; Own = $null; Theirs = $theirs; Ours = $ours; Now = $now
                                      Why = $Matches['why'] }
        }
    }
    return $null
}

function Read-Probe([string]$Payload) {
    if (-not (Test-Counts $Payload) -or $Payload -notmatch $ProbeLine) { return $null }
    $body, $nav, $printed = $Matches['body'], $Matches['nav'], $Matches['share']
    $beside, $all = (Read-Count $Matches['beside']), (Read-Count $Matches['all'])
    if ($null -eq $beside -or $null -eq $all) { return $null }
    $sampledText, $missingText = $body, ''
    if ($body -match '^(?<s>.*?)(?<m>(?:; (?:rock|tree|hay): none probed)+)$') { $sampledText, $missingText = $Matches['s'], $Matches['m'] }
    if (-not $sampledText -and -not $missingText) { return $null }
    $kinds = [ordered]@{}
    $agree = $true
    if ($sampledText) {
        foreach ($part in $sampledText -split '; ') {
            if ($part -notmatch "^$ProbeKind$") { return $null }
            $tally = @((Read-Count $Matches['y']), (Read-Count $Matches['x']), (Read-Count $Matches['w']), (Read-Count $Matches['z']))
            if (@($tally | Where-Object { $null -eq $_ }).Count) { return $null }
            if ($kinds.Contains($Matches['kind'])) { $agree = $false }                                    # a kind twice
            if ($tally[0] -gt $tally[1] -or $tally[3] -gt $tally[1] -or $tally[2] -gt $tally[3]) { $agree = $false }
            $kinds[$Matches['kind']] = $tally
        }
    }
    $missing = @(if ($missingText) { [regex]::Matches($missingText, '; (rock|tree|hay): none probed') | ForEach-Object { $_.Groups[1].Value } })
    $wanted = @('rock', 'tree', 'hay' | Where-Object { -not $kinds.Contains($_) -or $kinds[$_][1] -eq 0 })
    if (($missing -join ',') -ne ($wanted -join ',')) { $agree = $false }        # exactly the kinds with no sample, in order
    $samples = [int64]0; $near = [int64]0
    foreach ($tally in $kinds.Values) { $samples += $tally[1]; $near += $tally[3] }
    if ($samples -ne $all -or $near -ne $beside) { $agree = $false }
    if ($nav -eq 'no' -and $beside -ne 0) { $agree = $false }                    # no navigation system: no mesh beside any
    $least, $any = [single]1.0, $false
    foreach ($kind in $kinds.Keys) {
        $tally = $kinds[$kind]
        if ($kind -ne 'stone' -and $tally[1] -gt 0) { $least = [math]::Min($least, [single]([double][single]$tally[0] / [double][single]$tally[1])); $any = $true }
    }
    if ($wanted.Count) { $least = [single]0.0 }
    $share = if ($any) { [double]$least } else { 0.0 }
    $hundredths = [int64][math]::Round($share * 100, [MidpointRounding]::ToEven)   # (a single times 100 is exact in a double)
    $token = '{0}.{1:00}' -f [math]::Floor($hundredths / 100), ($hundredths % 100)
    if ($printed -cne $token) { $agree = $false }
    return [pscustomobject]@{ Share = $share; Agree = $agree }
}

function New-FillVisit($At, [string]$Map, [bool]$Unread, [bool]$Seamless) {
    return [pscustomobject]@{ Zone = ($Map -and $Map -eq $ZonePackage); Map = $Map; Unread = $Unread; Seamless = $Seamless; Start = $At; End = $null
        Fills = @(); FillAt = $null; Problems = @(); Probes = @(); EarlyProbes = 0; BadProbes = 0; AfterEnd = 0; EarlyWords = 0; Teardown = @(); StrayTeardown = @(); Joins = @(); Verdicts = @(); UnreadWords = 0 }
}

function Read-FillVisits([string]$log) {
    $visits = New-Object System.Collections.Generic.List[object]
    $current = $null
    $previous = $null
    $last = $null
    $phase = 'play'
    $cleaned = $false      # within that load or exit, after the zone's own "UWorld::CleanupWorld for L_Zone," line
    $pending = @()         # teardown records waiting for that load's or exit's end, with the visit they are for
    if (-not (Test-Path $log)) { return , $visits }
    foreach ($m in Select-String -Path $log -Pattern '^\[(\d{4}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2}:\d{3})\]') {
        $at = [datetime]::ParseExact($m.Matches[0].Groups[1].Value, 'yyyy.MM.dd-HH.mm.ss:fff', [Globalization.CultureInfo]::InvariantCulture)
        $last = $at
        $line = $m.Line
        if (-not $current) {
            $current = New-FillVisit $at $null $false $false
            $visits.Add($current)
        }
        if ($line -match 'LogLoad: LoadMap:\s*(.*)$' -or $line -match 'SeamlessTravel to:\s*(.*)$') {
            $map = Get-MapPackage $Matches[1]                 # (before any other -match: it sets $Matches again)
            $wasEnded = $phase -eq 'ended'
            $seamless = -not $line.Contains('LogLoad: LoadMap:')
            foreach ($held in $pending) { $current.StrayTeardown += $held.Record }   # its load or exit never ended
            $pending = @()
            $current.End = $at
            $previous = $current
            $current = New-FillVisit $at $map (-not $map) $seamless
            $visits.Add($current)
            $phase, $cleaned = $(if ($wasEnded) { 'ended' } elseif ($seamless) { 'play' } else { 'loading' }), $false
        } elseif ($line -match 'LogLoad: Took \d+(?:\.\d+)? seconds to LoadMap\((.*)\)') {
            $ended = Get-MapPackage $Matches[1]
            foreach ($held in $pending) {
                if ($phase -eq 'loading' -and $ended -and $ended -eq $current.Map) { $held.Record.AfterMarker = $true; $held.Visit.Teardown += $held.Record }
                else { $current.StrayTeardown += $held.Record }
            }
            $pending = @()
            $phase, $cleaned = $(if ($phase -eq 'ended') { 'ended' } else { 'play' }), $false
        } elseif ($line -match 'Engine exit requested') {
            if ($phase -eq 'loading' -or $phase -eq 'play') {
                foreach ($held in $pending) { $current.StrayTeardown += $held.Record }
                $pending = @()
                $phase, $cleaned = 'exiting', $false
            }
        } elseif ($line -match 'LogExit: Preparing to exit\.') {
            foreach ($held in $pending) {
                if ($phase -eq 'exiting') { $held.Record.AtExit = $true; $held.Visit.Teardown += $held.Record }
                else { $current.StrayTeardown += $held.Record }
            }
            $pending = @()
            $phase, $cleaned = 'ended', $false                   # the exit's teardown is over: a record after it is stray
        } elseif ($line -match 'LogWorld: UWorld::CleanupWorld for L_Zone, ') {
            if (($phase -eq 'loading' -and $previous -and $previous.Zone) -or ($phase -eq 'exiting' -and $current.Zone)) { $cleaned = $true }
        } elseif ($line -notmatch 'LogBrokenSky: (?:[A-Za-z]+: )?World fill') {
            continue                                             # not a line of the fill's own
        } elseif ($line -notmatch $FillLine) {
            $current.UnreadWords += 1                            # "LogBrokenSky: ... World fill" further along a line: not its own
        } else {
            $payload, $level = $Matches[1], $Matches['lvl']
            $isRecord = $payload.StartsWith('World fill probe (server): not made')
            if ($phase -eq 'ended' -and -not $isRecord) {
                $current.AfterEnd += 1                           # after "Preparing to exit." (a record there is stray below)
            } elseif ($payload.StartsWith('World fill: ')) {
                $blocking = if ((Test-Counts $payload) -and $payload -match $PlacedLine) { Read-Count $Matches['b'] } else { $null }
                if ($null -ne $blocking) {
                    $current.Fills += "$blocking blocking, sign $($Matches['s'])"
                    if (-not $current.FillAt) { $current.FillAt = $at }
                } elseif ($payload -match '^World fill: ((?:off|cannot read|no mesh|could not make|a blocking part holds fewer) .*)$') {
                    $current.Problems += $Matches[1]
                } else { $current.UnreadWords += 1 }
            } elseif ($payload.StartsWith('World fill probe (server): ')) {
                $probeRead = $null
                if ($payload -match '^World fill probe \(server\): not made(, not due| although it was due): the zone ended (\d+(?:\.\d+)?) s of world time after it began play \(the probe waits \d+ s\)\s*$') {
                    $word, $seconds = $Matches[1], $Matches[2]
                    $record = [pscustomobject]@{ Due = ($word -like '*although*'); Seconds = $seconds; AfterMarker = $false; AtExit = $false }
                    if ($cleaned -and $phase -eq 'loading' -and -not $current.FillAt -and $previous.FillAt) {
                        $pending += [pscustomobject]@{ Record = $record; Visit = $previous }
                    } elseif ($cleaned -and $phase -eq 'exiting' -and $current.FillAt) {
                        $pending += [pscustomobject]@{ Record = $record; Visit = $current }   # held until the exit goes on
                    } else { $current.StrayTeardown += $record }
                } elseif ($probeRead = Read-Probe $payload) {
                    if (-not $probeRead.Agree) { $current.BadProbes += 1 }
                    if ($current.FillAt) { $current.Probes += $probeRead.Share } else { $current.EarlyProbes += 1 }
                } else { $current.UnreadWords += 1 }
            } elseif ($payload.StartsWith('World fill at join (server): ')) {
                $said = Read-JoinWord $payload $VerdictLines $level
                if ($said) { $current.Verdicts += $said; if (-not $current.FillAt) { $current.EarlyWords += 1 } } else { $current.UnreadWords += 1 }
            } elseif ($payload.StartsWith('World fill at join: ')) {
                $said = Read-JoinWord $payload $JoinLines $level
                $inTeardown = $cleaned -and $phase -eq 'loading' -and $previous
                if ($said) {
                    $endsWithZone = $said.Word -eq 'NOT repaired' -and $said.Why -like 'the zone ended before*'
                    $owner = $current
                    if ($inTeardown -and $endsWithZone) {
                        $before = @($visits | Where-Object { $_ -ne $previous -and $_ -ne $current } | ForEach-Object { $_.Joins } | Where-Object { $_ } | ForEach-Object { $_.Visit })
                        $fits = -not @($previous.Joins | Where-Object { $_.Visit -ne $said.Visit }).Count -and
                                -not @($current.Joins | Where-Object { $_.Visit -eq $said.Visit }).Count -and
                                -not @($before | Where-Object { $_ -ge $said.Visit }).Count
                        if ($fits) { $owner = $previous } else { $owner = $null; $previous.UnreadWords += 1 }
                    }
                    if ($owner) { $owner.Joins += $said; if (-not $owner.FillAt) { $owner.EarlyWords += 1 } }
                } elseif ($inTeardown) { $previous.UnreadWords += 1 } else { $current.UnreadWords += 1 }
            } else {
                $current.UnreadWords += 1                        # "World fill" with no beginning this check knows
            }
        }
    }
    if ($current) {
        foreach ($held in $pending) { $current.StrayTeardown += $held.Record }   # the log ended before the load or exit did
        if (-not $current.End) { $current.End = $last }
    }
    return , $visits
}

function Test-WorldFill([string]$Folder, [string]$JoinWanted = 'the same', [Nullable[datetime]]$ServerKilledAt = $null, [bool]$ZoneWanted = $false) {
    $ok = $true
    $lines = @()
    $verdictWanted = if ($JoinWanted -eq 'repaired') { 'NOT the same' } else { 'the same' }
    $fillVisits = [ordered]@{}
    foreach ($key in @('server', 'client_a', 'client_b')) { $fillVisits[$key] = Read-FillVisits (Join-Path $Folder "$key.log") }
    $fillSeen = @($fillVisits.Values | ForEach-Object { $_ } | Where-Object {
        $_.Zone -or $_.Unread -or $_.Seamless -or $_.Fills.Count -or $_.Probes.Count -or $_.EarlyProbes -or $_.Teardown.Count -or
        $_.StrayTeardown.Count -or $_.Joins.Count -or $_.Verdicts.Count -or $_.UnreadWords -or $_.Problems.Count -or $_.BadProbes -or $_.AfterEnd }).Count -gt 0
    if (-not $fillSeen -and -not $ZoneWanted) { return [pscustomobject]@{ Ok = $true; Lines = @() } }
    $reference = $null
    $clientJoins = @()
    $serverVerdicts = @()
    $serverAll = @($fillVisits['server'] | ForEach-Object { $_ })
    $serverLast = if ($serverAll.Count) { $serverAll[$serverAll.Count - 1] } else { $null }
    $serverZoneVisits = @($serverAll | Where-Object { $_.Zone }).Count
    foreach ($key in $fillVisits.Keys) {
        $zoneVisits = @($fillVisits[$key] | Where-Object { $_.Zone })
        $stray = @($fillVisits[$key] | Where-Object { -not $_.Zone -and $_.Fills.Count -gt 0 })
        $text = "the zone's fill, ${key}: $($zoneVisits.Count) visit(s) to the zone"
        if ($zoneVisits.Count -eq 0) { $text += ' (none: FAILED)'; $ok = $false }
        $n = 0
        foreach ($v in $zoneVisits) {
            $n += 1
            foreach ($word in @($v.Verdicts) + @($v.Joins)) { $word.InVisit = $n; $word.Own = $(if ($v.Fills.Count -eq 1) { $v.Fills[0] } else { $null }) }
            if ($key -eq 'server') { $serverVerdicts += $v.Verdicts } else { $clientJoins += $v.Joins }
            $text += "; visit $n ($([int]($v.End - $v.Start).TotalSeconds) s): "
            if ($v.Fills.Count -ne 1) { $text += "$($v.Fills.Count) World fill lines (one wanted: FAILED)"; $ok = $false; continue }
            $text += $v.Fills[0]
            if ($v.Fills[0] -match 'sign broken') { $text += ' (FAILED)'; $ok = $false }
            $holds = $v.Fills[0]
            if ($key -ne 'server' -and $v.Joins.Count -eq 1 -and $v.Joins[0].Word -eq 'repaired') { $holds = $v.Joins[0].Now; $text += ", repaired at the join to $holds" }
            if (-not $reference) { $reference = $holds }
            elseif ($holds -ne $reference) { $text += " (NOT the same as the first, $reference`: FAILED)"; $ok = $false }
            if ($key -eq 'server') {
                if ($v.EarlyProbes -gt 0) { $text += ", $($v.EarlyProbes) probe(s) before the fill (FAILED)"; $ok = $false }
                $due = @($v.Teardown | Where-Object { $_.Due })
                $notDue = @($v.Teardown | Where-Object { -not $_.Due })
                $stayed = if ($v.FillAt) { ($v.End - $v.FillAt).TotalSeconds } else { 0 }
                if ($v.Probes.Count -gt 0) {
                    $low = @($v.Probes | Where-Object { $_ -lt 0.8 })
                    $text += ', probe ' + (($v.Probes | ForEach-Object { [math]::Round($_, 2) }) -join ', ') + $(if ($low.Count) { ' (under 0.8: FAILED)' } else { '' })
                    if ($low.Count) { $ok = $false }
                }
                if ($due.Count) {
                    $text += ", the server says its probe was due and not made (the zone ended $($due[0].Seconds) s of world time after it began: FAILED)"; $ok = $false
                }
                if (@($v.Teardown | Where-Object { $_.AfterMarker }).Count) { $text += " (its teardown record inside the next map's load)" }
                if (@($v.Teardown | Where-Object { $_.AtExit }).Count) { $text += " (its teardown record at the server's orderly exit)" }
                if ($v.Probes.Count -gt 0 -and $v.Teardown.Count -gt 0) { $text += ', a probe and a teardown record both (they conflict: FAILED)'; $ok = $false }
                elseif ($v.Teardown.Count -gt 1) { $text += ", $($v.Teardown.Count) teardown records (one at most: FAILED)"; $ok = $false }
                elseif ($v.Probes.Count -eq 0 -and $notDue.Count -eq 1 -and -not $due.Count) {
                    $text += ", no probe: the zone ended $($notDue[0].Seconds) s of world time after it began (not due)"
                } elseif ($v.Probes.Count -eq 0 -and $v.Teardown.Count -eq 0) {
                    $killedAfter = if ($null -ne $ServerKilledAt -and $v.FillAt) { (([datetime]$ServerKilledAt) - $v.FillAt).TotalSeconds } else { $null }
                    $isLast = [object]::ReferenceEquals($v, $serverLast)
                    if ($isLast -and $null -ne $killedAfter -and $killedAfter -ge 0 -and $killedAfter -lt 60) {
                        $text += ", no probe and no teardown record: its last visit, the server killed by the runner $([Math]::Round($killedAfter, 1)) s after the fill"
                    } elseif (-not $isLast) {
                        $text += ", no probe and no teardown record on a visit that is not the server's last (FAILED)"; $ok = $false
                    } else {
                        $how = if ($null -ne $killedAfter) { "the server killed $([Math]::Round($killedAfter, 1)) s after the fill" } else { "$([int]$stayed) s after the fill by the log, no kill by the runner" }
                        $text += ", no probe and no teardown record ($how; FAILED)"; $ok = $false
                    }
                }
            } else {
                if ($v.Joins.Count -eq 0) { $text += ", no word from the server at the join (FAILED)"; $ok = $false }
                else {
                    $text += ', at the join: ' + (($v.Joins | ForEach-Object { "$($_.Word) (player $($_.Player), visit $($_.Visit))" }) -join ', ')
                    if ($v.Joins.Count -ne 1 -or $v.Joins[0].Word -ne $JoinWanted) { $text += " ($JoinWanted wanted, once: FAILED)"; $ok = $false }
                }
            }
        }
        if ($stray.Count) { $text += '; a World fill line outside the zone (FAILED)'; $ok = $false }
        $unread = @($fillVisits[$key] | Where-Object { $_.Unread })
        if ($unread.Count) { $text += "; $($unread.Count) map line(s) this check cannot read (FAILED)"; $ok = $false }
        if (@($fillVisits[$key] | Where-Object { $_.Seamless }).Count) {
            $text += '; a seamless travel (the game makes none, and this check has no real log of one: FAILED)'; $ok = $false
        }
        $wordsOutside = @($fillVisits[$key] | Where-Object { -not $_.Zone } | ForEach-Object { @($_.Joins) + @($_.Verdicts) } | Where-Object { $_ })
        if ($wordsOutside.Count) { $text += "; $($wordsOutside.Count) word(s) at the join outside a zone visit (FAILED)"; $ok = $false }
        $unreadWords = ($fillVisits[$key] | Measure-Object -Property UnreadWords -Sum).Sum
        if ($unreadWords) { $text += "; $unreadWords fill line(s) this check cannot read (FAILED)"; $ok = $false }
        $badProbes = ($fillVisits[$key] | Measure-Object -Property BadProbes -Sum).Sum
        if ($badProbes) { $text += "; $badProbes probe(s) whose numbers do not agree (FAILED)"; $ok = $false }
        $earlyWords = ($fillVisits[$key] | Measure-Object -Property EarlyWords -Sum).Sum
        if ($earlyWords) { $text += "; $earlyWords word(s) at the join before the visit's placement (FAILED)"; $ok = $false }
        $afterEnd = ($fillVisits[$key] | Measure-Object -Property AfterEnd -Sum).Sum
        if ($afterEnd) { $text += "; $afterEnd fill line(s) after the exit's end (FAILED)"; $ok = $false }
        $fillProblems = @($fillVisits[$key] | ForEach-Object { $_.Problems } | Where-Object { $_ })
        if ($fillProblems.Count) { $text += "; $($fillProblems.Count) problem(s) of the fill's own, the first: $($fillProblems[0]) (FAILED)"; $ok = $false }
        $wrongSide = @($fillVisits[$key] | ForEach-Object { if ($key -eq 'server') { $_.Joins } else { $_.Verdicts } } | Where-Object { $_ })
        if ($wrongSide.Count) {
            $text += $(if ($key -eq 'server') { "; $($wrongSide.Count) client's word(s) at the join in the server's log (FAILED)" } else { "; $($wrongSide.Count) server's verdict(s) in a client's log (FAILED)" }); $ok = $false
        }
        $strayTeardown = @($fillVisits[$key] | ForEach-Object { $_.StrayTeardown } | Where-Object { $_ })
        if ($strayTeardown.Count) { $text += "; $($strayTeardown.Count) teardown record(s) outside a zone visit after its fill (FAILED)"; $ok = $false }
        if ($key -ne 'server' -and $zoneVisits.Count -ne $serverZoneVisits) { $text += " (not the server's ${serverZoneVisits}: FAILED)"; $ok = $false }
        $lines += $text
    }
    $text = "the zone's fill, the server's verdicts at the join: " + $(if ($serverVerdicts.Count) { ($serverVerdicts | ForEach-Object { "$($_.Word) (player $($_.Player), visit $($_.Visit))" }) -join ', ' } else { 'none' })
    $problems = @()
    $nameless = @($clientJoins | Where-Object { $_.Player -eq '?' })
    if ($nameless.Count -eq 1) {
        $unanswered = @($serverVerdicts | Where-Object { $v = $_; $v.Visit -eq $nameless[0].Visit -and -not @($clientJoins | Where-Object { $_.Player -eq $v.Player -and $_.Visit -eq $v.Visit }).Count })
        if ($unanswered.Count -eq 1) { $nameless[0].Player = $unanswered[0].Player }
    }
    foreach ($group in @($clientJoins | Group-Object -Property { "$($_.Player)|$($_.Visit)" } | Where-Object { $_.Count -gt 1 })) {
        $player, $visit = $group.Name -split '\|', 2
        $problems += "player $player visit ${visit}: $($group.Count) clients' words"
    }
    foreach ($j in $clientJoins) {
        if ($j.Visit -ne $j.InVisit) { $problems += "player $($j.Player) visit $($j.Visit): the client's word stands in its zone visit $($j.InVisit)" }
        $match = @($serverVerdicts | Where-Object { $_.Player -eq $j.Player -and $_.Visit -eq $j.Visit })
        if ($match.Count -ne 1) { $problems += "player $($j.Player) visit $($j.Visit): $($match.Count) verdicts" }
        elseif ($match[0].Word -ne $verdictWanted) { $problems += "player $($j.Player) visit $($j.Visit): $($match[0].Word)" }
        $mine = if ($j.Word -eq 'the same') { $j.Theirs } else { $j.Ours }
        if ($j.Own -and $mine -ne $j.Own) { $problems += "player $($j.Player) visit $($j.Visit): the client's word gives it $mine, its placement $($j.Own)" }
        if ($j.Word -ne 'the same' -and $j.Ours -and $j.Theirs -eq $j.Ours) { $problems += "player $($j.Player) visit $($j.Visit): the client's $($j.Word) with the same numbers on both sides" }
        if ($match.Count -eq 1 -and $j.Theirs -and $j.Theirs -ne $match[0].Ours) { $problems += "player $($j.Player) visit $($j.Visit): the client was told the server holds $($j.Theirs), the server's verdict $($match[0].Ours)" }
        if ($match.Count -eq 1 -and $match[0].Theirs -ne $mine) { $problems += "player $($j.Player) visit $($j.Visit): the server heard $($match[0].Theirs), the client holds $mine" }
    }
    foreach ($v in $serverVerdicts) {
        if ($v.Visit -ne $v.InVisit) { $problems += "player $($v.Player) visit $($v.Visit): the server's verdict stands in its zone visit $($v.InVisit)" }
        if ($v.Own -and $v.Ours -ne $v.Own) { $problems += "player $($v.Player) visit $($v.Visit): the server's verdict gives it $($v.Ours), its placement $($v.Own)" }
        if ($v.Word -eq 'the same' -and $v.Theirs -ne $v.Ours) { $problems += "player $($v.Player) visit $($v.Visit): the same with $($v.Theirs) and $($v.Ours)" }
        if ($v.Word -eq 'NOT the same' -and $v.Theirs -eq $v.Ours) { $problems += "player $($v.Player) visit $($v.Visit): NOT the same with the same numbers on both sides" }
        if (-not @($clientJoins | Where-Object { $_.Player -eq $v.Player -and $_.Visit -eq $v.Visit }).Count) { $problems += "player $($v.Player) visit $($v.Visit): no client's word" }
    }
    if ($problems.Count) { $text += " ($verdictWanted wanted once for each client's visit; $($problems -join '; '): FAILED)"; $ok = $false }
    $lines += $text
    return [pscustomobject]@{ Ok = $ok; Lines = $lines }
}

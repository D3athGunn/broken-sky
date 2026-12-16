param(
    [Parameter(Mandatory = $true)][string]$Test,
    [string]$HeroA = 'Saelis,light_elf,m,cl_mage',
    [string]$HeroB = 'Vaenor,orc,m,cl_knight',
    [string]$Map = '/Game/BrokenSky/Maps/L_Zone',
    [int]$Port = 7777,
    [int]$Width = 960,
    [int]$Height = 540,
    [int]$Lag = 0,
    [int]$Loss = 0,
    [int]$LagMin = 0,
    [int]$LagMax = 0,
    [int]$TimeoutSeconds = 900,
    [int]$NeedFreeGB = 16,
    [int]$MemoryWaitSeconds = 1800,
    [string]$Name = '',
    [string]$ClientArgs = '',
    [string]$ServerArgs = '',
    [switch]$Sound,
    [switch]$Headless,
    [switch]$NoCrowd,
    [switch]$ServerConsole,
    [string]$Build = '',
    [string]$Engine = $env:BROKEN_SKY_ENGINE
)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$project = Join-Path $root 'BrokenSky.uproject'
$exe = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor.exe'
$serverExe = $exe
$projectArg = @("`"$project`"")
$tests = Join-Path $root 'Saved\Tests'
$buildId = ''
if ($Build) {
    $Build = (Resolve-Path $Build).Path
    $exe = Join-Path $Build 'Windows\BrokenSky\Binaries\Win64\BrokenSky.exe'
    $serverExe = Join-Path $Build 'WindowsServer\BrokenSky\Binaries\Win64\BrokenSkyServer.exe'
    foreach ($program in @($exe, $serverExe)) { if (-not (Test-Path $program)) { throw "No packaged program at $program" } }
    $projectArg = @()
    $tests = Join-Path $Build 'Windows\BrokenSky\Saved\Tests'
    $ids = @('Windows', 'WindowsServer') | ForEach-Object { (Get-Content (Join-Path $Build "$_\BrokenSky\BuildId.txt") -Raw).Trim() }
    if ($ids[0] -ne $ids[1]) { throw "The client's build id ($($ids[0])) is not the server's ($($ids[1]))" }
    $buildId = $ids[0]
}
. (Join-Path $PSScriptRoot 'RunFolder.ps1')   # Assert-RunName, Use-RunFolder, Add-RunProgram
. (Join-Path $PSScriptRoot 'RunErrors.ps1')   # Split-ErrorLines
. (Join-Path $PSScriptRoot 'fill_check.ps1')  # Get-MapPackage, Stop-OwnProgram, Test-WorldFill (the zone's fill)
$mapPackage = Get-MapPackage $Map
if (-not $mapPackage -or $Map.TrimStart() -notmatch '^/Game/') { throw "-Map '$Map' is not a map's package path such as /Game/BrokenSky/Maps/L_Zone (Git Bash rewrites a leading /: game/AGENTS.md, gotcha 159)" }
Assert-RunName $Test 'The test'
if ($LagMax -gt 0 -and $Lag -gt 0) { throw '-LagMin/-LagMax cannot be used with -Lag: the engine ignores the range when a fixed delay is set.' }
if (-not $Name) { $Name = $Test + $(if ($Lag -gt 0 -or $Loss -gt 0) { "-lag$Lag-loss$Loss" } else { '' }) + $(if ($LagMax -gt 0) { "-lag$LagMin-to-$LagMax" } else { '' }) + $(if ($Headless) { '-headless' } else { '' }) + $(if ($Build) { '-' + (Split-Path $Build -Leaf) } else { '' }) }
Assert-RunName $Name 'The run name'
$scriptA = Join-Path $root "Tools\Tests\${Test}_a.txt"
$scriptB = Join-Path $root "Tools\Tests\${Test}_b.txt"
foreach ($script in @($scriptA, $scriptB)) { if (-not (Test-Path $script)) { throw "No test script at $script" } }
$heroLine = Get-Content $scriptA | Where-Object { $_ -match '^#\s*heroes:\s*(.+?)\s*\|\s*(.+?)\s*$' } | Select-Object -First 1
if ($heroLine -and $heroLine -match '^#\s*heroes:\s*(.+?)\s*\|\s*(.+?)\s*$') {
    if (-not $PSBoundParameters.ContainsKey('HeroA')) { $HeroA = $Matches[1] }
    if (-not $PSBoundParameters.ContainsKey('HeroB')) { $HeroB = $Matches[2] }
}
$testServerArgs = @()
$testClientArgs = @()
foreach ($line in Get-Content $scriptA) {
    if ($line -match '^#\s*server:\s*(.+?)\s*$') { $testServerArgs += @($Matches[1] -split '\s+' | Where-Object { $_ }) }
    if ($line -match '^#\s*clients:\s*(.+?)\s*$') { $testClientArgs += @($Matches[1] -split '\s+' | Where-Object { $_ }) }
}
if ($ServerArgs) { $testServerArgs += @($ServerArgs -split '\s+' | Where-Object { $_ }) }
if ($NoCrowd) { $testServerArgs += '-ini:Game:[/Script/BrokenSky.BSAIPlayerSettings]:bOnServer=False' }
if ($testServerArgs) { Write-Host "the server's own words: $($testServerArgs -join ' ')" }
if ($testClientArgs -or $ClientArgs) { Write-Host "both clients' own words: $((@($testClientArgs) + @($ClientArgs)) -join ' ')" }
$out = Use-RunFolder (Join-Path $root 'Saved\Online') $Name '.run_online' @()
New-Item -ItemType Directory -Force $tests | Out-Null
$csv = Join-Path $out 'memory.csv'
'time,phase,name,pid,working_set_gb,private_gb,gpu_dedicated_gb,ram_free_gb,commit_used_gb,commit_limit_gb,card_used_gb' | Set-Content $csv

if (Get-NetTCPConnection -LocalPort $Port -ErrorAction SilentlyContinue) { throw "Port $Port is in use" }
if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) { throw "UDP port $Port is in use" }

function Get-FreeRamGB { [math]::Round((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB, 1) }

$waited = 0
while ((Get-FreeRamGB) -lt $NeedFreeGB) {
    if ($waited -ge $MemoryWaitSeconds) { throw "Only $(Get-FreeRamGB) GB of memory is free after $waited s of waiting; $NeedFreeGB GB are needed" }
    if ($waited % 60 -eq 0) { "waiting for memory: $(Get-FreeRamGB) GB free, $NeedFreeGB GB needed" }
    Start-Sleep -Seconds 15
    $waited += 15
}
$freeAtStart = Get-FreeRamGB
"free memory at the start: $freeAtStart GB"

$started = Get-Date
$ours = [ordered]@{}
$killedAt = @{}                       # the processes this runner killed at its end, with the time (UTC)
$phase = 'before'

function Get-GpuDedicated([int]$ProcessId) {
    try {
        $samples = (Get-Counter "\GPU Process Memory(pid_${ProcessId}_*)\Dedicated Usage" -ErrorAction Stop).CounterSamples
        return [math]::Round((($samples | Measure-Object CookedValue -Sum).Sum) / 1GB, 2)
    } catch { return 0 }
}

function Add-Sample {
    $os = Get-CimInstance Win32_OperatingSystem
    $card = 0
    try { $card = [math]::Round([double]((& nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits) | Select-Object -First 1) / 1024, 2) } catch {}
    $now = (Get-Date).ToUniversalTime().ToString('HH:mm:ss')
    $ramFree = [math]::Round($os.FreePhysicalMemory / 1MB, 1)
    $commitLimit = [math]::Round($os.TotalVirtualMemorySize / 1MB, 1)
    $commitUsed = [math]::Round(($os.TotalVirtualMemorySize - $os.FreeVirtualMemory) / 1MB, 1)
    "$now,$script:phase,machine,0,,,,$ramFree,$commitUsed,$commitLimit,$card" | Add-Content $csv
    foreach ($name in $ours.Keys) {
        $p = Get-Process -Id $ours[$name].Id -ErrorAction SilentlyContinue
        if ($p) { "$now,$script:phase,$name,$($p.Id),$([math]::Round($p.WorkingSet64/1GB,2)),$([math]::Round($p.PrivateMemorySize64/1GB,2)),$(Get-GpuDedicated $p.Id),,,," | Add-Content $csv }
    }
}

function Wait-ForLog([string]$Path, [string]$Pattern, [int]$Seconds, $Process) {
    $until = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $until) {
        if ((Test-Path $Path) -and (Select-String -Path $Path -Pattern $Pattern -Quiet)) { return $true }
        if ($Process.HasExited) { return $false }
        Start-Sleep -Seconds 2
    }
    return $false
}

$net = @()
if ($Lag -gt 0) { $net += "-PktLag=$Lag" }
if ($Loss -gt 0) { $net += "-PktLoss=$Loss" }
if ($LagMax -gt 0) { $net += "-PktLagMin=$LagMin"; $net += "-PktLagMax=$LagMax" }

function Start-Client([string]$Key, [string]$Script, [string]$Hero, [int]$X) {
    $log = Join-Path $out "$Key.log"
    $arguments = $projectArg + @("$([Net.IPAddress]::Loopback):$Port") + $(if ($Build) { @() } else { @('-game') }) + @('-windowed', "-ResX=$Width", "-ResY=$Height", "-WinX=$X", '-WinY=40',
        '-nosplash', '-unattended', '-NoLoadingScreen', '-Multiprocess', '-MultiprocessSaveConfig', '-BSNetTests',
        "-BSHero=$Hero", "-BSTest=`"$Script`"", "-abslog=`"$log`"") + $net
    if ($Headless) { $arguments += '-NullRHI' }
    if ($testClientArgs) { $arguments += $testClientArgs }
    if ($ClientArgs) { $arguments += @($ClientArgs -split '\s+' | Where-Object { $_ }) }
    if (-not $Sound) { $arguments += '-nosound' }
    if ($Headless) { return Add-RunProgram (Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -WindowStyle Hidden) $Key }
    return Add-RunProgram (Start-Process -FilePath $exe -ArgumentList $arguments -PassThru) $Key
}

$pictures = @()
$heroNames = @(($HeroA -split ',')[0], ($HeroB -split ',')[0]) | ForEach-Object { $_.Trim() -replace ' ', '_' }
foreach ($script in @($scriptA, $scriptB)) {
    foreach ($line in Get-Content $script) {
        if ($line -match '^\s*[0-9.]+\s+shot\s+(\S+)') { $pictures += $Matches[1] }
        if ($line -match '^\s*[0-9.]+\s+BSNetShot\s+(\S+)') { foreach ($hero in $heroNames) { $pictures += "$($Matches[1])_$hero" } }
    }
}
if (-not $Headless) {
    foreach ($picture in $pictures) { Remove-Item (Join-Path $tests "$picture.png") -ErrorAction SilentlyContinue }
}
if ($Headless) { $pictures = @() }   # nothing is drawn: no picture is asked for

$playA = $scriptA
$playB = $scriptB
if ($Build) {
    $playA = Join-Path $out 'script_a.txt'
    $playB = Join-Path $out 'script_b.txt'
    & python (Join-Path $root 'Tools\fill_defaults.py') $scriptA $playA $scriptB $playB
    if ($LASTEXITCODE -ne 0) { throw 'The scripts could not be written out for a packaged program (Tools/fill_defaults.py)' }
}

Add-Sample
$serverUp = $false
try {
    $serverLog = Join-Path $out 'server.log'
    $serverLaunchArgs = $projectArg + @($Map) + $(if ($Build) { @() } else { @('-server') }) + $(if ($ServerConsole) { @('-log') } else { @() }) + @('-NullRHI', '-unattended', '-nosound', '-Multiprocess', '-MultiprocessSaveConfig', '-BSNetTests',
        "-port=$Port", "-multihome=$([Net.IPAddress]::Loopback)", "-abslog=`"$serverLog`"") + $net + $testServerArgs
    $phase = 'server-loading'
    $ours['server'] = Add-RunProgram (Start-Process -FilePath $serverExe -ArgumentList $serverLaunchArgs -PassThru -WindowStyle Hidden) 'server'
    "server started, pid $($ours['server'].Id)"
    $serverUp = Wait-ForLog $serverLog 'IpNetDriver listening on port' 600 $ours['server']
    "server listening: $serverUp after $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
    if (-not $serverUp) { throw 'The server did not come up: read server.log' }
    Add-Sample

    $phase = 'clients-joining'
    $ours['client_a'] = Start-Client 'client_a' $playA $HeroA 10
    Start-Sleep -Seconds 6
    $ours['client_b'] = Start-Client 'client_b' $playB $HeroB ($Width + 20)
    "clients started, pids $($ours['client_a'].Id) and $($ours['client_b'].Id)"

    $phase = 'running'
    while (((Get-Date) - $started).TotalSeconds -lt $TimeoutSeconds) {
        Add-Sample
        if ($ours['client_a'].HasExited -and $ours['client_b'].HasExited) { break }
        Start-Sleep -Seconds 10
    }
    Add-Sample
}
finally {
    foreach ($key in $ours.Keys) {
        $p = $ours[$key]
        if ($p -and -not $p.HasExited) {
            "ending $key (pid $($p.Id))"
            $end = Stop-OwnProgram $p
            "${key}: $($end.Said)"
            if ($end.At) { $killedAt[$key] = $end.At }
        }
    }
    $stillRunning = @($ours.Keys | Where-Object { $ours[$_] -and -not $ours[$_].HasExited } | ForEach-Object { "$_ (pid $($ours[$_].Id))" })
}

$summary = @("online test '$Name' ($Test), $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), lag $Lag ms, loss $Loss percent, " + $(if ($LagMax -gt 0) { "each packet delayed $LagMin to $LagMax ms, " } else { '' }) + $(if ($Headless) { 'headless (no windows, no pictures: a dry run)' } else { "windows $Width x $Height" }) +
    $(if ($Build) { ", the packaged build $Build (id $buildId)" } else { ", the editor's program" }) +
    ", heroes $($heroNames[0]) and $($heroNames[1])")
$ok = $serverUp
if ($stillRunning.Count) { $summary += "still running after the end: $($stillRunning -join ', ') (FAILED)"; $ok = $false }
foreach ($key in @('server', 'client_a', 'client_b')) {
    $log = Join-Path $out "$key.log"
    $lines = if (Test-Path $log) { Get-Content $log } else { @() }
    $split = Split-ErrorLines $lines
    $errors = $split.Errors
    $line = "${key}: error lines $($errors.Count)$($split.Note)"
    if ($key -ne 'server') {
        $script = if ($key -eq 'client_a') { $scriptA } else { $scriptB }
        $reachedEnd = [bool]($lines | Where-Object { $_ -match 'BSTest [0-9.]+: quit' } | Select-Object -First 1)
        $joined = [bool]($lines | Where-Object { $_ -match 'Welcomed by server' } | Select-Object -First 1)
        $inWorld = [bool]($lines | Where-Object { $_ -match 'Online: this client asks to play ' } | Select-Object -First 1)
        $line += ", joined the server: $joined, in its world: $inWorld, script ran to its end: $reachedEnd"
        if (-not $reachedEnd -or -not $joined -or -not $inWorld) { $ok = $false }
    }
    $summary += $line
    $errors | Select-Object -First 12 | ForEach-Object { $summary += '    ' + $_.Substring(0, [Math]::Min(260, $_.Length)) }
    if ($errors.Count -gt 0) { $ok = $false }
}
$joinWanted = if ("$ClientArgs $($testClientArgs -join ' ')" -match 'BSWorldFillDrop=0*[1-9]') { 'repaired' } else { 'the same' }
$fill = Test-WorldFill -Folder $out -JoinWanted $joinWanted -ServerKilledAt $killedAt['server'] -ZoneWanted ($mapPackage -eq $ZonePackage)
$summary += $fill.Lines
if (-not $fill.Ok) { $ok = $false }
$missing = @($pictures | Where-Object { -not (Test-Path (Join-Path $tests "$_.png")) })
$summary += "pictures: $($pictures.Count - $missing.Count) of $($pictures.Count)" + $(if ($missing.Count) { ', missing: ' + ($missing -join ', ') } else { '' })
if ($missing.Count -gt 0) { $ok = $false }

$seeLag = [Math]::Max($Lag, $LagMax)
$seeArgs = @($out, '--heroes', $heroNames[0], $heroNames[1])
if ($seeLag -gt 0) { $seeArgs += @('--lag', $seeLag) }
if ($Loss -gt 0 -or $LagMax -gt 0) { $seeArgs += '--lossy' }
$see = & python (Join-Path $PSScriptRoot 'net_see.py') @seeArgs --scripts $scriptA $scriptB 2>&1
$seeOk = $LASTEXITCODE -eq 0
$see | Set-Content (Join-Path $out 'see.txt')
$summary += @($see | Where-Object { $_ -match '^BSNet(Expect|Shown|See):' })
if (-not $seeOk) { $ok = $false }

foreach ($key in @('server', 'client_a')) {
    $log = Join-Path $out "$key.log"
    if (Test-Path $log) { Select-String -Path $log -Pattern 'LogBrokenSky: (Display|Error): (BSNetPerf \S+ server seconds|BSNetGuard )' | ForEach-Object { $summary += "$key  " + ($_.Line -replace '^.*LogBrokenSky: \w+: ', '') } }
}
$rows = Import-Csv $csv
foreach ($key in @('server', 'client_a', 'client_b')) {
    $mine = @($rows | Where-Object { $_.name -eq $key })
    if ($mine.Count -eq 0) { continue }
    $summary += '{0}: peak working set {1} GB, peak private (commit) {2} GB, peak card memory {3} GB' -f $key,
        ($mine | ForEach-Object { [double]$_.working_set_gb } | Measure-Object -Maximum).Maximum,
        ($mine | ForEach-Object { [double]$_.private_gb } | Measure-Object -Maximum).Maximum,
        ($mine | ForEach-Object { [double]$_.gpu_dedicated_gb } | Measure-Object -Maximum).Maximum
}
$machine = @($rows | Where-Object { $_.name -eq 'machine' })
$summary += 'machine: free memory {0} GB at the start, {1} GB at the least during the run; commit at the most {2} GB' -f $freeAtStart,
    ($machine | ForEach-Object { [double]$_.ram_free_gb } | Measure-Object -Minimum).Minimum,
    ($machine | ForEach-Object { [double]$_.commit_used_gb } | Measure-Object -Maximum).Maximum
$summary += "seconds in all: $([math]::Round(((Get-Date) - $started).TotalSeconds))"
$summary += "PASS: $ok"
$summary | Set-Content (Join-Path $out 'summary.txt')
$summary
if (-not $ok) { exit 1 }

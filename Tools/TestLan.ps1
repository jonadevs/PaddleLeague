# Run a host and guest on loopback. Both processes must see the same goal and finish,
# vote for a rematch, and the host must return to waiting when the guest exits.
[CmdletBinding()]
param(
    [string]$Game,
    [switch]$Render,
    [ref]$RunDirectory,
    [switch]$Doubles,
    [switch]$Series,
    [ValidateSet('Solo','Coop','Trio','Uneven')][string]$Flexible,
    [ValidateRange(0,400)][int[]]$GuestRttMs,
    [ValidateRange(0,3600)][int]$SoakSeconds = 0,
    [ValidateSet('None','Remove','Mismatch')][string]$LobbyTest = 'None',
    # Host alone, friends joining on the pitch, a drop, a court change, the kickoff and a resumed match.
    [ValidateSet('Duel','Bots','Doubles')][string]$Warmup,
    [ValidatePattern('^\d+x\d+$')][string]$RenderSize = '1280x720',
    [switch]$PrivateLoopback,
    [switch]$NoReplays,
    [switch]$RaisedGoals,
    [switch]$SplitGoals,
    [switch]$Reshuffle,
    [switch]$Vehicles,
    [switch]$Reconnect,
    [ValidateSet('Resume','Expire','Release')][string]$SeatAction = 'Resume',
    [switch]$GuestExit,
    [ValidateSet('Single','Double','Flip')][string]$Jump = 'Single',
    [switch]$DropJumpBurst,
    [ValidateRange(0,400)][int]$RoundTripMs = 0,
    [ValidateRange(0,200)][int]$JitterMs = 0,
    [ValidateRange(0,20)][int]$LossPercent = 0,
    [ValidateRange(1024,65533)][int]$Port = 17991,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9')
)
$ErrorActionPreference = 'Stop'
if ($NoReplays -and ($Doubles -or $LobbyTest -ne 'None')) { throw 'NoReplays tests the 1v1 host picker.' }
if ($LobbyTest -ne 'None') {
    if ($Doubles -or $Reconnect -or $GuestExit -or $Vehicles -or $Jump -ne 'Single' -or $RaisedGoals -or $SplitGoals -or $Reshuffle) {
        throw 'Lobby checks run separately from match scenarios.'
    }
    $PrivateLoopback = $true
}
if ($SoakSeconds -and (!$Doubles -or $SoakSeconds -lt 15)) { throw 'Soak requires -Doubles and at least 15 seconds.' }
if ($GuestRttMs -and (!$Doubles -or $GuestRttMs.Count -ne 3 -or $RoundTripMs)) {
    throw 'Set three guest RTTs with -Doubles instead of -RoundTripMs.'
}
if ($Doubles) {
    if ($RaisedGoals -or $Reshuffle -or $GuestExit -or $SeatAction -ne 'Resume' -or $Jump -ne 'Single' -or $Port -gt 65531) {
        throw 'Doubles tests Standard or Split Goals, rematch and resume. Reserve the port and four following ports.'
    }
    $Reconnect = $true
}
if ($Series -and !$Flexible) { throw 'Use -Series with -Flexible Solo, Coop, Trio or Uneven.' }
$sides = @('Blue','Orange')
if ($Flexible) {
    $seriesRecovery = $Series -and $Flexible -eq 'Coop' -and $SeatAction -eq 'Resume'
    if ($Doubles -or ($Reconnect -and !$seriesRecovery) -or $NoReplays -or $LobbyTest -ne 'None' -or $Port -gt 65532) {
        throw 'Flexible teams use their own lobby, replay and rematch checks. Reserve four ports.'
    }
    if ($Flexible -eq 'Solo') { $sides = @('Blue') }
    if ($Flexible -in 'Trio','Uneven') { $sides += 'Blue2' }
}
if ($Warmup) {
    if ($Doubles -or $Flexible -or $Series -or $Reconnect -or $GuestExit -or $Vehicles -or $NoReplays -or $LobbyTest -ne 'None' -or
        $Jump -ne 'Single' -or $RaisedGoals -or $SplitGoals -or $Reshuffle -or $Port -gt 65531) {
        throw 'The warm-up scenario brings its own court, teams and reconnects. Reserve the port and four following ports.'
    }
}
if ($Doubles -or $Warmup -eq 'Doubles') { $sides += @('Blue2','Orange2') }
if (($RaisedGoals -and $Reshuffle) -or ($SplitGoals -and ($RaisedGoals -or $Reshuffle))) { throw 'Choose one map.' }
if ($Reconnect -and $GuestExit) { throw 'Choose either an interrupted connection or a deliberate departure.' }
if (!$Reconnect -and $SeatAction -ne 'Resume') { throw 'Use -Reconnect to test the reserved seat.' }
if ($DropJumpBurst -and $Jump -eq 'Single') { throw 'DropJumpBurst requires -Jump Double or -Jump Flip.' }
$lowest = if ($GuestRttMs) { ($GuestRttMs | Measure-Object -Minimum).Minimum } else { $RoundTripMs }
if (2 * $JitterMs -gt $lowest) { throw 'Per-peer jitter cannot exceed half the lowest round-trip delay.' }
# Unreal delays outgoing packets. The host has one shared delay. Add the
# remaining part of each round trip on the corresponding guest process.
$delays = @{Blue = [int][math]::Ceiling($lowest / 2)}
for ($i = 1; $i -lt $sides.Count; ++$i) {
    $target = if ($GuestRttMs) { $GuestRttMs[$i-1] } else { $RoundTripMs }
    $delays[$sides[$i]] = $target - $delays.Blue
}
$root = Split-Path -Parent $PSScriptRoot
# Parallel test runs can start in the same second. Keep each pair's profiles and logs separate.
$run = Join-Path $root ('Saved\LanTest\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$Port-$PID")
$temp = Join-Path $run 'Temp'
New-Item -ItemType Directory -Force -Path $run, $temp | Out-Null
if ($RunDirectory) { $RunDirectory.Value = $run }
Write-Host "LAN test logs in $run"
$project = ''
if (!$Game) {
    $Game = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $project = '"' + (Join-Path $root 'PaddleLeague.uproject') + '" '
}
function Start-LanPlayer([string]$Side, [string]$Url) {
    if ($PrivateLoopback) { $Url = '' }
    $options = $project + $Url + " -game -NoGamepad -DisablePlugins=XInputDevice -nosplash -Unattended -NoSound -NoSaveConfig -NullRHI -LanSmoke -multihome=127.0.0.1 -port=$Port -NoSteam -NoCrashDialog"
    if ($Doubles) { $options += ' -TestDoubles' }
    if ($Flexible) {
        if ($Series) { $options += ' -TestSeries' }
        $options += " -FlexHumans=$($sides.Count)"
        if ($Flexible -eq 'Uneven') { $options += ' -TestUneven' }
    }
    if ($Warmup) {
        $options += " -WarmupHumans=$($sides.Count)"
        if ($Warmup -eq 'Bots') { $options += ' -WarmupBots' }
    }
    if ($NoReplays) { $options += ' -TestNoReplays' }
    if ($Vehicles) { $options += ' -TestVehicles' }
    if ($SoakSeconds) { $options += " -LanSoakSeconds=$SoakSeconds" }
    if ($LobbyTest -eq 'Remove') { $options += ' -TestRemove' }
    if ($LobbyTest -eq 'Mismatch' -and $Side -ne 'Blue') { $options += ' -TestOldBuild' }
    if ($Reconnect) { $options += ' -TestReconnect' }
    if ($SeatAction -eq 'Expire') { $options += ' -TestSeatExpiry' }
    if ($SeatAction -eq 'Release') { $options += ' -TestSeatRelease' }
    if ($GuestExit) { $options += ' -TestGuestExit' }
    if ($Jump -eq 'Double') { $options += ' -TestDoubleJump' }
    if ($Jump -eq 'Flip') { $options += ' -TestRapidFlip' }
    if ($DropJumpBurst) { $options += ' -TestJumpBurst' }
    if ($SplitGoals) { $options += ' -TestSplitGoals' }
    if ($RaisedGoals) { $options += ' -TestRaisedGoals' }
    if ($Reshuffle) { $options += ' -TestReshuffle' }
    if ($PrivateLoopback) {
        $options += ' -PrivateLoopback'
        if ($Side -eq 'Blue') { $options += ' -PrivateHost' }
    }
    $lag = $delays[$Side]
    if ($lag) { $options += " -PktLag=$lag -LanTestRtt=$RoundTripMs" }
    if ($JitterMs) { $options += " -PktLagVariance=$JitterMs" }
    if ($LossPercent) { $options += " -PktLoss=$LossPercent" }
    if ($project) {
        $toolsPort = $Port + 1 + [array]::IndexOf($sides, $Side)
        $options += " -ModelContextProtocolPort=$toolsPort"
    }
    if ($Render -and (!($Doubles -or $Warmup) -or $Side -eq 'Blue')) {
        $width, $height = $RenderSize -split 'x'
        $options = $options.Replace('-NullRHI', "-RenderOffscreen -ResX=$width -ResY=$height -ForceRes -LanScreens")
    }
    $options += ' -abslog="' + "$run\$Side.log" + '" -UserDir="' + "$run\$Side" + '"'
    # Already-built editor games do not need to queue a new SDK discovery
    # behind another worktree's compiler for each player.
    $priorSetup = $env:UE_SKIP_UBT_SDK_SETUP
    $priorTemp = $env:TEMP, $env:TMP
    try {
        # A build in another worktree holds locks in the shared temporary folder.
        $env:TEMP = $env:TMP = $temp
        if ($project) { $env:UE_SKIP_UBT_SDK_SETUP = '1' }
        Start-Process -FilePath $Game -ArgumentList $options -PassThru -WindowStyle Hidden
    } finally {
        $env:UE_SKIP_UBT_SDK_SETUP = $priorSetup
        $env:TEMP, $env:TMP = $priorTemp
    }
}
function Wait-LanEvent($Process, [string]$Side, [string]$Event, [int]$Seconds = 90) {
    $log = "$run\$Side.log"
    $until = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $until) {
        if ((Test-Path $log) -and (Select-String -Quiet -SimpleMatch $Event $log)) { return }
        if ($Process.HasExited) { break }
        Start-Sleep -Milliseconds 300
    }
    throw "Missing $Event in $log"
}
$players = @{}
try {
    $hostMap = if ($Flexible -eq 'Solo') { '/Engine/Maps/Entry?TeamPractice' } else { '/Engine/Maps/Entry?listen' }
    $players.Blue = Start-LanPlayer Blue $hostMap
    if ($PrivateLoopback) { Wait-LanEvent $players.Blue Blue 'Private match host connected' }
    Wait-LanEvent $players.Blue Blue 'LAN waiting for opponent'
    if ($Doubles) { Wait-LanEvent $players.Blue Blue 'LAN TEST doubles open' }
    if ($Flexible) { Wait-LanEvent $players.Blue Blue 'LAN TEST flexible open' }
    if ($Warmup) { Wait-LanEvent $players.Blue Blue 'LAN TEST warm-up open' }
    foreach ($side in ($sides | Select-Object -Skip 1)) {
        $players[$side] = Start-LanPlayer $side "127.0.0.1:$Port"
        if ($LobbyTest -eq 'Mismatch') { break }
        if ($PrivateLoopback) { Wait-LanEvent $players[$side] $side 'Private match guest connected' }
        Wait-LanEvent $players[$side] $side 'LAN guest ready'
    }
    if ($LobbyTest -ne 'None') {
        $event = if ($LobbyTest -eq 'Remove') { 'removal' } else { 'mismatch' }
        Wait-LanEvent $players.Orange Orange "LAN TEST $event returned to menu"
        if ($LobbyTest -eq 'Remove') { Wait-LanEvent $players.Blue Blue 'LAN TEST removal released seat' }
        if (!$players.Orange.WaitForExit(30000) -or $players.Orange.ExitCode) { throw 'Guest failed to exit cleanly' }
        if (Select-String -Quiet -Pattern 'Fatal error:|Error: LAN TEST|Ensure condition failed|Guest reconnect scheduled' -Path "$run\*.log") {
            throw "Unexpected error or retry during $event"
        }
        if ($LobbyTest -eq 'Mismatch' -and (Select-String -Quiet -SimpleMatch 'LAN guest ready' "$run\Orange.log")) {
            throw 'Mismatched guest entered the lobby'
        }
        Write-Host "Lobby check passed ($event)"
        return
    }
    foreach ($side in $sides) {
        $role = if ($side -eq 'Blue') { 'host' } else { 'guest' }
        Wait-LanEvent $players[$side] $side "LAN TEST $role passed" (120 + $SoakSeconds)
        if (!$players[$side].WaitForExit(30000) -or $players[$side].ExitCode -ne 0) { throw "$side failed to exit cleanly" }
    }
    foreach ($side in $sides) {
        $log = "$run\$side.log"
        $errors = @(Select-String -Pattern 'Fatal error:|Error:|Ensure condition failed' -Path $log)
        if ($Warmup) {
            $events = @('warm-up clean kickoff', 'warm-up match runs', 'warm-up match resumed 2-1', 'warm-up open again after the match')
            if ($side -eq 'Blue') { $events += 'warm-up switched off', 'warm-up goal did not count', 'warm-up friends joined', 'warm-up went on after a drop' }
            else { $events += 'joined on the pitch', 'warm-up ready and back', 'warm-up court and teams changed' }
            foreach ($event in $events) {
                if (!(Select-String -Quiet -SimpleMatch $event $log)) { throw "Missing $event in $log" }
            }
            if ($side -eq 'Orange') {
                # This guest drops out twice: from the warm-up and from the match. Nothing else may go wrong.
                foreach ($event in 'LAN TEST closing guest transport', 'Guest reconnect scheduled', 'Guest reconnected to lobby') {
                    $count = @(Select-String -SimpleMatch $event -Path $log).Count
                    if ($count -ne 2) { throw "Expected two of '$event' in $log, found $count" }
                }
                $errors = @($errors | Where-Object { $_.Line -notmatch 'LogNet: .*ConnectionLost,' })
            }
            if ($errors.Count) { throw "Errors in $log" }
            if ($delays[$side] -and !(Select-String -Quiet -Pattern ("PktLag set to " + $delays[$side] + '\b') -Path $log)) { throw "Delay unavailable in $log" }
            if ($LossPercent -and !(Select-String -Quiet -SimpleMatch "PktLoss set to $LossPercent" -Path $log)) { throw "Loss unavailable in $log" }
            (Select-String -SimpleMatch 'LAN TEST' -Path $log).Line | Where-Object { $_ -notmatch 'warm-up stage' }
            continue
        }
        if ($Reconnect) {
            $expected = if ($SeatAction -eq 'Resume') { 'resumed 2-1 with 87.25 seconds' } else { 'fresh kickoff' }
            if (!$Series -and !(Select-String -Quiet -SimpleMatch "LAN TEST $expected after rejoin" -Path $log)) { throw "Missing $side rejoin" }
            if ($side -eq 'Orange') {
                # Allow only the loss injected by this test, between the drop and the retry.
                $drop = @(Select-String -SimpleMatch 'LAN TEST closing guest transport' -Path $log)
                $retry = @(Select-String -SimpleMatch 'Guest reconnect scheduled' -Path $log)
                $joined = @(Select-String -SimpleMatch 'Guest reconnected to lobby' -Path $log)
                if ($drop.Count -ne 1 -or $retry.Count -ne 1 -or $joined.Count -ne 1 -or $joined[0].LineNumber -le $retry[0].LineNumber) {
                    throw "Unexpected rejoin sequence in $log"
                }
                $loss = @($errors | Where-Object { $_.Line -match 'LogNet: Error: UEngine::BroadcastNetworkFailure: FailureType = ConnectionLost,' })
                if ($loss.Count -ne 1 -or $loss[0].LineNumber -le $drop[0].LineNumber -or $loss[0].LineNumber -ge $retry[0].LineNumber) {
                    throw "Missing intentional connection loss in $log"
                }
                $errors = @($errors | Where-Object {
                    $_.LineNumber -ne $loss[0].LineNumber -and
                    !($_.LineNumber -gt $drop[0].LineNumber -and $_.LineNumber -lt $joined[0].LineNumber -and
                        $_.Line -match 'LogNet: (Log: )?NetworkFailure: ConnectionLost, Error:')
                })
            }
        }
        if ($errors.Count) { throw "Errors in $log" }
        if ($Flexible) {
            if ($Reconnect -and !(Select-String -Quiet -SimpleMatch 'LAN TEST series resumed' $log)) {
                throw "Missing series reconnect in $log"
            }
            if ($Series -and !(Select-String -Quiet -SimpleMatch 'LAN TEST series clinch' $log)) {
                throw "Missing series completion in $log"
            }
            foreach ($event in 'flex kickoff','replay vote seat','flex career seat','flex rematch seat') {
                if (!(Select-String -Quiet -SimpleMatch "LAN TEST $event" $log)) { throw "Missing $event in $log" }
            }
            (Select-String -SimpleMatch 'LAN TEST' -Path $log).Line
            continue
        }
        $chat = if ($Doubles) { 'teams and global' } else { 'global and mute' }
        $voted = Select-String -Quiet -SimpleMatch "LAN TEST replay vote seat" $log
        if ($voted -eq [bool]$NoReplays) { throw "Unexpected replay vote state in $log" }
        if (!(Select-String -Quiet -SimpleMatch "LAN TEST career saved seat" $log)) {
            throw "Missing saved career result in $log"
        }
        if (!(Select-String -Quiet -SimpleMatch "LAN TEST quick chat $chat" $log)) {
            throw "Missing Quick Chat check in $log"
        }
        if ($Doubles) {
            $seat = [array]::IndexOf($sides, $side)
            foreach ($event in "doubles ready seat $seat", 'four cars drove', 'stats guest goal', 'doubles rematch vote', 'guest pair demolition and respawn') {
                if (!(Select-String -Quiet -SimpleMatch "LAN TEST $event" $log)) { throw "Missing $event in $log" }
            }
        }
        if ($GuestExit -and $side -eq 'Blue' -and !(Select-String -Quiet -SimpleMatch 'LAN TEST voluntary exit released seat' $log)) {
            throw 'Missing deliberate guest departure check'
        }
        if ($side -eq 'Blue' -and $DropJumpBurst) {
            foreach ($press in 1,2) {
                if (!(Select-String -Quiet -SimpleMatch "LAN TEST dropped jump packet $press" -Path $log)) {
                    throw "Missing packet drop for press $press"
                }
            }
        }
        if ($side -eq 'Orange' -and $Jump -ne 'Single') {
            $move = if ($Jump -eq 'Flip') { 'flip' } else { 'double jump' }
            if (!(Select-String -Quiet -SimpleMatch "LAN TEST rapid $move local 1 host 1" -Path $log)) {
                throw "Missing guest $Jump check"
            }
        }
        $vehicleEvent = if ($Doubles) { 'LAN TEST simultaneous host and guest SHIFT-01' } else { 'LAN TEST SHIFT-01 sprint' }
        if ($Vehicles -and !(Select-String -Quiet -SimpleMatch $vehicleEvent -Path $log)) {
            throw "Missing $side vehicle check"
        }
        if ($Vehicles -and !$Doubles -and !(Select-String -Quiet -SimpleMatch 'LAN TEST SHIFT-01 skate wall jump' -Path $log)) {
            throw "Missing $side SHIFT-01 wall jump"
        }
        if ($SplitGoals -and !(Select-String -Quiet -SimpleMatch 'LAN TEST map Split Goals' -Path $log)) {
            throw "Missing $side Split Goals check"
        }
        if ($RaisedGoals -and !(Select-String -Quiet -SimpleMatch 'LAN TEST map Raised Goals' -Path $log)) {
            throw "Missing $side Raised Goals check"
        }
        if ($Reshuffle) {
            $seeds = @(Select-String -Pattern 'LAN TEST park seed (\d+)' -Path $log | ForEach-Object { $_.Matches[0].Groups[1].Value })
            if ($seeds.Count -lt 3 -or [long]$seeds[1] -ne (1 + [long]$seeds[0]) -or
                [long]$seeds[2] -ne (2 + [long]$seeds[0]) -or
                @($seeds | Select-Object -Skip 3 | Where-Object { $_ -ne $seeds[2] }).Count) {
                throw "Unexpected Reshuffle layout sequence in $log"
            }
            if ($side -eq 'Blue') { $hostSeeds = $seeds -join ',' }
            elseif ($hostSeeds -ne ($seeds -join ',')) { throw "Host and guest parks differ in $run" }
        }
        if ($delays[$side] -and !(Select-String -Quiet -Pattern ("PktLag set to " + $delays[$side] + '\b') -Path $log)) { throw "Delay unavailable in $log" }
        if ($JitterMs -and !(Select-String -Quiet -SimpleMatch "PktLagVariance set to $JitterMs" -Path $log)) { throw "Jitter unavailable in $log" }
        if ($LossPercent -and !(Select-String -Quiet -SimpleMatch "PktLoss set to $LossPercent" -Path $log)) { throw "Loss unavailable in $log" }
        if ($Render -and (!$Doubles -or $side -eq 'Blue') -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter LanLobby.png -File)) {
            throw "Missing $side lobby"
        }
        if ($Render -and (!$Doubles -or $side -eq 'Blue') -and $PrivateLoopback -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter PrivateMenu.png -File)) {
            throw "Missing $side online menu"
        }
        if ($Render -and (!$Doubles -or $side -eq 'Blue') -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter LanKickoff.png -File)) {
            throw "Missing $side kickoff view"
        }
        $role = if ($side -eq 'Blue') { 'host' } else { 'guest' }
        $traces = @(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter "Match-*-$role-*.csv" -File)
        if (!$traces.Count) { throw "Missing $side network trace" }
        $samples = @($traces | ForEach-Object { Import-Csv -LiteralPath $_.FullName })
        if (!$samples.Count -or ($samples | Where-Object { $_.role -ne $role -or [double]$_.ping_ms -lt 0 -or
            [double]$_.loss_pct -lt 0 -or [double]$_.loss_pct -gt 100 -or
            [int]$_.local_count -gt [int]$_.updates -or [int]$_.remote_count -gt [int]$_.updates -or
            [int]$_.ball_count -gt [int]$_.updates })) { throw "Invalid network trace for $side" }
        if ($role -eq 'guest' -and !($samples | Where-Object { [int]$_.updates -gt 0 })) {
            throw "Missing host updates for $side"
        }
        if ($role -eq 'host' -and $Doubles -and @($samples.guest_seat | Sort-Object -Unique).Count -ne 3) {
            throw 'Doubles trace missing a guest link'
        }
        if ($SoakSeconds) {
            $done = Select-String -Path $log -Pattern 'LAN TEST soak complete ([\d.]+) s, pings'
            if (!$done -or [double]$done.Matches[0].Groups[1].Value -lt ($SoakSeconds - 1)) { throw "Incomplete soak for $side" }
            if (($samples | Measure-Object elapsed_s -Maximum).Maximum -lt $SoakSeconds) { throw "Short trace for $side" }
        }
        (Select-String -SimpleMatch 'LAN TEST' -Path $log).Line
    }
} finally {
    foreach ($p in $players.Values) {
        if ($p -and !$p.HasExited) {
            if ($PSVersionTable.PSVersion.Major -ge 7) { $p.Kill($true) } else { $p.Kill() }
            $p.WaitForExit()
        }
    }
}

# Run a host and guest on loopback. Both processes must see the same goal and finish,
# vote for a rematch, and the host must return to waiting when the guest exits.
[CmdletBinding()]
param(
    [string]$Game,
    [switch]$Render,
    [switch]$PrivateLoopback,
    [ValidateRange(0,400)][int]$RoundTripMs = 0,
    [ValidateRange(0,200)][int]$JitterMs = 0,
    [ValidateRange(0,20)][int]$LossPercent = 0,
    [ValidateRange(1024,65533)][int]$Port = 17991,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9')
)
$ErrorActionPreference = 'Stop'
if (2 * $JitterMs -gt $RoundTripMs) { throw 'Per-peer jitter cannot exceed half the round-trip delay.' }
$root = Split-Path -Parent $PSScriptRoot
# Parallel test runs can start in the same second. Keep each pair's profiles and logs separate.
$run = Join-Path $root ('Saved\LanTest\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$Port-$PID")
New-Item -ItemType Directory -Force -Path $run | Out-Null
Write-Host "LAN test logs in $run"
$project = ''
if (!$Game) {
    $Game = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $project = '"' + (Join-Path $root 'PaddleLeague.uproject') + '" '
}
function Start-LanPlayer([string]$Side, [string]$Url) {
    if ($PrivateLoopback) { $Url = '' }
    $options = $project + $Url + " -game -NoGamepad -nosplash -Unattended -NoSound -NoSaveConfig -NullRHI -LanSmoke -multihome=127.0.0.1 -port=$Port -NoSteam -NoCrashDialog"
    if ($PrivateLoopback) {
        $options += ' -PrivateLoopback'
        if ($Side -eq 'Blue') { $options += ' -PrivateHost' }
    }
    # Unreal delays outgoing packets. Split the target delay across the two peers.
    $lag = [math]::Floor($RoundTripMs / 2)
    if ($Side -eq 'Blue') { $lag = $RoundTripMs - $lag }
    if ($lag) { $options += " -PktLag=$lag -LanTestRtt=$RoundTripMs" }
    if ($JitterMs) { $options += " -PktLagVariance=$JitterMs" }
    if ($LossPercent) { $options += " -PktLoss=$LossPercent" }
    if ($project) {
        # Two editor processes cannot share the same local tools listener.
        $toolsPort = if ($Side -eq 'Blue') { $Port + 1 } else { $Port + 2 }
        $options += " -ModelContextProtocolPort=$toolsPort"
    }
    if ($Render) { $options = $options.Replace('-NullRHI', '-RenderOffscreen -ResX=1280 -ResY=720 -ForceRes -LanScreens') }
    $options += ' -abslog="' + "$run\$Side.log" + '" -UserDir="' + "$run\$Side" + '"'
    Start-Process -FilePath $Game -ArgumentList $options -PassThru -WindowStyle Hidden
}
function Wait-LanEvent($Process, [string]$Side, [string]$Event) {
    $log = "$run\$Side.log"
    $until = (Get-Date).AddSeconds(90)
    while ((Get-Date) -lt $until) {
        if ((Test-Path $log) -and (Select-String -Quiet -SimpleMatch $Event $log)) { return }
        if ($Process.HasExited) { break }
        Start-Sleep -Milliseconds 300
    }
    throw "Missing $Event in $log"
}
$blue = $orange = $null
try {
    $blue = Start-LanPlayer Blue '/Engine/Maps/Entry?listen'
    if ($PrivateLoopback) { Wait-LanEvent $blue Blue 'Private match host connected' }
    Wait-LanEvent $blue Blue 'LAN waiting for opponent'
    $orange = Start-LanPlayer Orange "127.0.0.1:$Port"
    if ($PrivateLoopback) { Wait-LanEvent $orange Orange 'Private match guest connected' }
    Wait-LanEvent $orange Orange 'LAN TEST guest passed'
    Wait-LanEvent $blue Blue 'LAN TEST host passed'
    foreach ($process in @($orange, $blue)) {
        if (!$process.WaitForExit(30000) -or $process.ExitCode -ne 0) { throw 'LAN process failed to exit cleanly' }
    }
    foreach ($side in 'Blue','Orange') {
        $log = "$run\$side.log"
        if (Select-String -Quiet -Pattern 'Fatal error:|Error:|Ensure condition failed' -Path $log) { throw "Errors in $log" }
        if ($RoundTripMs -ge 2 -and !(Select-String -Quiet -SimpleMatch 'PktLag set to' -Path $log)) { throw "Delay unavailable in $log" }
        if ($JitterMs -and !(Select-String -Quiet -SimpleMatch "PktLagVariance set to $JitterMs" -Path $log)) { throw "Jitter unavailable in $log" }
        if ($LossPercent -and !(Select-String -Quiet -SimpleMatch "PktLoss set to $LossPercent" -Path $log)) { throw "Loss unavailable in $log" }
        if ($Render -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter LanLobby.png -File)) {
            throw "Missing $side lobby"
        }
        if ($Render -and $PrivateLoopback -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter PrivateMenu.png -File)) {
            throw "Missing $side online menu"
        }
        if ($Render -and !(Get-ChildItem -LiteralPath "$run\$side" -Recurse -Filter LanKickoff.png -File)) {
            throw "Missing $side kickoff view"
        }
        (Select-String -SimpleMatch 'LAN TEST' -Path $log).Line
    }
} finally {
    foreach ($p in @($orange, $blue)) {
        if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    }
}

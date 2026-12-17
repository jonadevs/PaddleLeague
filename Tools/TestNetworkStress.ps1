# Run the real client and host through four repeatable network settings.
# Individual packet loss and delay draws vary between runs.
[CmdletBinding()]
param(
    [ValidateRange(1024,65533)][int]$Port = 17991,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'),
    [switch]$Render
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$summary = Join-Path $root ('Saved\LanTest\Stress-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID.csv")
$cases = @(
    @{ RoundTripMs = 30;  JitterMs = 3;  LossPercent = 1; Jump = 'Double' },
    @{ RoundTripMs = 50;  JitterMs = 6;  LossPercent = 2; Jump = 'Flip'; DropJumpBurst = $true },
    @{ RoundTripMs = 100; JitterMs = 10; LossPercent = 2; Jump = 'Double'; DropJumpBurst = $true },
    @{ RoundTripMs = 150; JitterMs = 15; LossPercent = 2; Jump = 'Flip' }
)
$failures = 0
foreach ($case in $cases) {
    $ports = $Port..($Port + 2)
    if ($ports -contains 8000 -or (Get-NetTCPConnection -State Listen | Where-Object LocalPort -In $ports) -or
        (Get-NetUDPEndpoint | Where-Object LocalPort -In $ports)) { throw "Unavailable port in $ports" }
    $result = [ordered]@{
        TargetRttMs = $case.RoundTripMs
        JitterMs = $case.JitterMs
        LossPct = $case.LossPercent
        Jump = $case.Jump
        DropBurst = [bool]$case.DropJumpBurst
        Passed = $false
        LocalJumpMs = $null
        ReplyMs = $null
        DoubleAt2sCm = $null
        SettledCm = $null
        Updates = $null
        LocalCorrections = $null
        RemoteCorrections = $null
        BallCorrections = $null
        Run = ''
    }
    $run = $null
    $passed = $true
    try {
        & "$PSScriptRoot\TestLan.ps1" -Port $Port -Engine $Engine -PrivateLoopback -Render:$Render -RunDirectory ([ref]$run) @case | Out-Null
    } catch {
        $passed = $false
        Write-Warning $_.Exception.Message
    }
    # Keep measurements from a failed assertion so the outlier can be investigated.
    try {
        if (!$run) { throw 'No test directory created' }
        $result.Run = Split-Path $run -Leaf
        $landing = Select-String -Path "$run\Orange.log" -Pattern 'double at 2s error ([\d.]+) cm'
        if ($landing) { $result.DoubleAt2sCm = $landing.Matches[0].Groups[1].Value }
        $jump = Select-String -Path "$run\Orange.log" -Pattern 'LAN TEST jump local ([\d.]+) ms host reply ([\d.]+) ms settled error ([\d.]+) cm'
        if (!$jump) { throw 'Missing jump measurements' }
        $result.LocalJumpMs = $jump.Matches[0].Groups[1].Value
        $result.ReplyMs = $jump.Matches[0].Groups[2].Value
        $result.SettledCm = $jump.Matches[0].Groups[3].Value
        $files = Get-ChildItem -LiteralPath "$run\Orange" -Recurse -Filter 'Match-*-guest-*.csv'
        $rows = @($files | ForEach-Object { Import-Csv -LiteralPath $_.FullName })
        $result.Updates = ($rows | Measure-Object updates -Sum).Sum
        $result.LocalCorrections = ($rows | Measure-Object local_count -Sum).Sum
        $result.RemoteCorrections = ($rows | Measure-Object remote_count -Sum).Sum
        $result.BallCorrections = ($rows | Measure-Object ball_count -Sum).Sum
        if (!$result.Updates) { throw 'Missing prediction samples' }
        $result.Passed = $passed
    } catch {
        Write-Warning $_.Exception.Message
    }
    if (!$result.Passed) { ++$failures }
    [pscustomobject]$result | Export-Csv -Path $summary -Append -NoTypeInformation
    [pscustomobject]$result
}
Write-Host "Stress summary in $summary"
if ($failures) { throw "$failures network stress case(s) failed" }

# Four separate game processes. Exercise all three links at once, then put
# the slowest link on the guest that disconnects and rejoins in Split Goals.
[CmdletBinding()]
param(
    [ValidateRange(1024,65531)][int]$Port = 17996,
    [ValidateRange(15,3600)][int]$SoakSeconds = 300,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'),
    [switch]$Render
)
$ErrorActionPreference = 'Stop'
$summary = Join-Path (Split-Path -Parent $PSScriptRoot) ('Saved\LanTest\Doubles-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID.csv")
$guests = @('Orange','Blue2','Orange2')
$cases = @(
    @{ GuestRttMs = @(30,75,150); JitterMs = 6; LossPercent = 1; SoakSeconds = $SoakSeconds },
    @{ GuestRttMs = @(150,100,50); JitterMs = 10; LossPercent = 2; SoakSeconds = 15; SplitGoals = $true }
)
$failed = 0
foreach ($case in $cases) {
    $ports = $Port..($Port+4)
    if ($ports -contains 8000 -or (Get-NetTCPConnection -State Listen | Where-Object LocalPort -In $ports) -or
        (Get-NetUDPEndpoint | Where-Object LocalPort -In $ports)) { throw "Unavailable port in $ports" }
    $run = $null
    $passed = $true
    try {
        & "$PSScriptRoot\TestLan.ps1" -Port $Port -Engine $Engine -Doubles -PrivateLoopback -Render:$Render -RunDirectory ([ref]$run) @case | Out-Null
    } catch {
        $passed = $false
        Write-Warning $_.Exception.Message
    }
    if (!$run) { throw 'No test directory created' }
    for ($i = 0; $i -lt $guests.Count; ++$i) {
        $guest = $guests[$i]
        $folder = Join-Path $run $guest
        $rows = @()
        if (Test-Path -LiteralPath $folder) {
            # Use the first match only, excluding connection setup and the deliberate outage.
            $file = Get-ChildItem -LiteralPath $folder -Recurse -Filter 'Match-*-guest-*.csv' |
                Sort-Object Name | Select-Object -First 1
            if ($file) {
                $rows = @(Import-Csv -LiteralPath $file.FullName | Where-Object {
                    [double]$_.elapsed_s -ge 6 -and [int]$_.guest_seat -eq ($i+1) -and [int]$_.updates -gt 0
                })
            }
        }
        $ok = $passed -and $rows.Count -ge ($case.SoakSeconds - 5)
        if (!$ok) { ++$failed }
        $result = [pscustomobject]@{
            Map = if ($case.SplitGoals) { 'Split Goals' } else { 'Standard' }
            Guest = $guest
            TargetRttMs = $case.GuestRttMs[$i]
            JitterMs = $case.JitterMs
            LossPct = $case.LossPercent
            SoakSeconds = $case.SoakSeconds
            Samples = $rows.Count
            MeanPingMs = [math]::Round(($rows | Measure-Object ping_ms -Average).Average, 1)
            MaxGapMs = ($rows | Measure-Object max_gap_ms -Maximum).Maximum
            Updates = ($rows | Measure-Object updates -Sum).Sum
            LocalCorrections = ($rows | Measure-Object local_count -Sum).Sum
            RemoteCorrections = ($rows | Measure-Object remote_count -Sum).Sum
            BallCorrections = ($rows | Measure-Object ball_count -Sum).Sum
            Passed = $ok
            Run = Split-Path $run -Leaf
        }
        $result | Export-Csv -Path $summary -Append -NoTypeInformation
        $result
    }
}
Write-Host "Doubles summary in $summary"
if ($failed) { throw "$failed guest checks failed" }

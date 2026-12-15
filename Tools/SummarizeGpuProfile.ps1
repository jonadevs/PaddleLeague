<#
.SYNOPSIS
    Summarizes the ProfileGPU pass trees of a CaptureStyle.ps1 -Mode Profile run.

.DESCRIPTION
    Reads the log (default Saved/Logs/StyleProfile.log), finds the graphics-pipeline pass tree logged after each view
    and prints, per view, the GPU frame time, the main passes under Scene with their inclusive times, and the most
    expensive single passes (exclusive time). -Csv writes every pass of every view to a CSV file for spreadsheets.

    One profiled frame per view is a sample, not an average: use the timing CSV for the average and this for the
    split. Compare the split between views and between experiments run the same way.

.EXAMPLE
    .\Tools\SummarizeGpuProfile.ps1
.EXAMPLE
    .\Tools\SummarizeGpuProfile.ps1 -Log Saved\PerformanceReports\Classic\Profile-Baseline.log -Top 15 -Csv out.csv
#>
[CmdletBinding()]
param(
    [string]$Log,
    [int]$Top = 12,
    [int]$Depth = 1,
    [string]$Csv
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Log) { $Log = Join-Path $root 'Saved\Logs\StyleProfile.log' }
$inv = [Globalization.CultureInfo]::InvariantCulture
$lines = [IO.File]::ReadAllLines((Resolve-Path -LiteralPath $Log), [Text.Encoding]::UTF8)

$views = New-Object System.Collections.Generic.List[object]
$view = $null; $inGraphics = $false
foreach ($line in $lines) {
    if ($line -match 'StyleProfile: GPU profile of view (\w+)') {
        $view = [pscustomobject]@{ Name = $Matches[1]; FrameMs = $null; Passes = New-Object System.Collections.Generic.List[object] }
        $views.Add($view); $inGraphics = $false; continue
    }
    if (-not $view) { continue }
    if ($line -match 'GPU Profile for Frame \d+ - Graphics pipeline') { $inGraphics = $view.Passes.Count -eq 0; continue }
    if ($line -match '(Compute|Copy) pipeline \d+') { $inGraphics = $false; continue }
    if (-not $inGraphics) { continue }
    if ($line -match '- Frame Time\s*:\s*([\d.]+)ms') { $view.FrameMs = [double]::Parse($Matches[1], $inv); continue }
    $cells = $line -split [char]0x2503   # heavy vertical bar between the column groups
    if ($cells.Count -lt 4) { continue }
    $exclusive = $cells[1] -split [char]0x2502; $inclusive = $cells[2] -split [char]0x2502
    if ($exclusive.Count -lt 6 -or $exclusive[5] -notmatch '([\d.]+) ms') { continue }
    $exclusiveMs = [double]::Parse($Matches[1], $inv)
    if ($inclusive[5] -notmatch '([\d.]+) ms') { continue }
    $inclusiveMs = [double]::Parse($Matches[1], $inv)
    $name = $cells[3].TrimEnd()
    if (-not $name.Trim()) { continue }   # unnamed draw events
    $indent = $name.Length - $name.TrimStart().Length
    $view.Passes.Add([pscustomobject]@{
        View = $view.Name; Level = [math]::Floor(($indent - 1) / 3); Name = $name.Trim()
        Draws = [int]$inclusive[0].Trim(); ExclusiveMs = $exclusiveMs; InclusiveMs = $inclusiveMs
    })
}
if ($views.Count -eq 0) { Write-Host "No StyleProfile views in $Log. Run .\Tools\CaptureStyle.ps1 -Mode Profile." -ForegroundColor Red; exit 1 }

foreach ($v in $views) {
    Write-Host ''
    Write-Host ("{0}: GPU frame {1} ms (one profiled frame)" -f $v.Name, $(if ($v.FrameMs) { $v.FrameMs.ToString('0.00', $inv) } else { '?' })) -ForegroundColor Cyan
    $scene = $v.Passes | Where-Object Name -eq 'Scene' | Select-Object -First 1
    if ($scene) {
        $start = $v.Passes.IndexOf($scene)
        Write-Host '  Main passes (inclusive):'
        for ($i = $start + 1; $i -lt $v.Passes.Count -and $v.Passes[$i].Level -gt $scene.Level; $i++) {
            $p = $v.Passes[$i]
            if ($p.Level -gt $scene.Level + $Depth -or $p.InclusiveMs -lt 0.05) { continue }
            Write-Host ('  {0,8} ms {1,5}%  {2}{3}' -f $p.InclusiveMs.ToString('0.000', $inv), (100 * $p.InclusiveMs / $v.FrameMs).ToString('0.0', $inv),
                ('  ' * ($p.Level - $scene.Level - 1)), $p.Name)
        }
    }
    Write-Host "  Most expensive single passes (exclusive):"
    foreach ($p in ($v.Passes | Sort-Object ExclusiveMs -Descending | Select-Object -First $Top)) {
        Write-Host ('  {0,8} ms  {1}' -f $p.ExclusiveMs.ToString('0.000', $inv), $p.Name)
    }
}
if ($Csv) {
    $views | ForEach-Object Passes | Select-Object View, Level, Name, Draws, ExclusiveMs, InclusiveMs | Export-Csv -LiteralPath $Csv -NoTypeInformation -Encoding UTF8
    Write-Host "Passes: $Csv"
}

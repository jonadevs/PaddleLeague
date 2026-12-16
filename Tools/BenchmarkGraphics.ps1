# Run the nine venue/preset pairs and one custom preset in separate native 4K sessions.
[CmdletBinding()]
param(
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine'),
    [string]$DevelopmentDir
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$folder = Join-Path $root 'Saved'
if ($DevelopmentDir) { $folder = Join-Path $folder 'StyleRuns\Development\Saved' }
$csv = Join-Path $folder ('StyleRuns\Graphics4K-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.csv')
$results = foreach ($preset in 'Performance','Balanced','Quality','Custom') {
    foreach ($style in 'Classic','AlpineDusk','Stadium') {
        if ($preset -eq 'Custom' -and $style -ne 'Stadium') { continue }
        Write-Host "Measuring $style $preset"
        & (Join-Path $PSScriptRoot 'CaptureStyle.ps1') -Mode Fullscreen -Style $style -Preset $preset -Engine $Engine -DevelopmentDir $DevelopmentDir | Out-Host
        $log = Get-Content -Raw -LiteralPath (Join-Path $folder "Logs\StyleFullscreen-$style-$preset.log")
        if ($log -notmatch 'Style capture .*?StyleRuns[/\\]([0-9TZ_]+[0-9A-F]+)') { throw 'Missing run ID' }
        $id = $Matches[1]
        $rows = @(Import-Csv -LiteralPath (Join-Path $folder "StyleRuns\$id\PresetFrames.csv"))
        if (($rows.View -join ',') -ne 'Kickoff,Grass,Wall') { throw "Invalid views in $id" }
        foreach ($row in $rows) {
            if ($row.RunUTC -ne $id -or $row.Preset -ne $preset -or $row.Style -ne $style -or
                $row.Mode -ne 'Fullscreen' -or $row.Width -ne '3840' -or $row.Height -ne '2160' -or
                $row.ScalePct -ne '100' -or [double]$row.Seconds -lt 10 -or [int]$row.Frames -lt 1 -or
                [double]$row.GpuMedianMs -le 0 -or [double]$row.FrameP95Ms -le 0) { throw "Invalid timing data in $id" }
            $fps = [math]::Round([int]$row.Frames / [double]$row.Seconds, 1)
            Write-Host "  $($row.View)  $fps FPS average  $($row.FrameP95Ms) ms p95"
            $row
        }
    }
}
$results | Export-Csv -NoTypeInformation -Encoding UTF8 -LiteralPath $csv
Write-Host "Saved $($results.Count) views to $csv"

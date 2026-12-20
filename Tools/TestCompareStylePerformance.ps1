<#
.SYNOPSIS
    Self-test for Tools/CompareStylePerformance.ps1 with synthetic timing CSVs.

.DESCRIPTION
    Writes small CSV files under Saved/PerformanceReports/SelfTest, runs the comparison on each case and checks its
    exit code and output. Needs no Unreal build. Exit code 0 when every case behaves, 1 otherwise.
#>
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$tool = Join-Path $PSScriptRoot 'CompareStylePerformance.ps1'
$dir = Join-Path $root 'Saved\PerformanceReports\SelfTest'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$header = 'RunUTC,Style,Mode,Width,Height,ScalePct,View,Frames,Seconds,FrameMedianMs,FrameP95Ms,GameMedianMs,GameP95Ms,RenderMedianMs,RenderP95Ms,GpuMedianMs,GpuP95Ms'

# One row per view. $Frame is the median frame time; the others follow from it.
function Row($Run, $View, $Frame, $Mode = 'Fullscreen', $Width = 3840, $Height = 2160, $Scale = 100, $Gpu = $null, $Style = 'Classic') {
    if ($null -eq $Gpu) { $Gpu = $Frame - 1.2 }
    $frames = [math]::Round(10000 / $Frame)
    $inv = [Globalization.CultureInfo]::InvariantCulture
    $values = @($frames, '10.0000', $Frame, ($Frame + 0.6), '0.7000', '0.9000', $Frame, ($Frame + 0.5), $Gpu, ($Gpu + 0.3)) | ForEach-Object { ([double]$_).ToString('0.0000', $inv) }
    "$Run,$Style,$Mode,$Width,$Height,$Scale,$View," + ($values -join ',')
}
function Write-Csv($Name, [string[]]$Lines) {
    $path = Join-Path $dir $Name
    [IO.File]::WriteAllText($path, (($header) + "`r`n" + ($Lines -join "`r`n") + "`r`n"), (New-Object Text.UTF8Encoding $false))
    $path
}
$old = 'Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T001_OLD' $_ 13.0 }
$base = Write-Csv 'base.csv' $old

$failures = 0
function Check($Name, [string[]]$CsvFiles, [object[]]$Arguments, [int]$ExpectedExit, [string[]]$MustContain) {
    # Named arguments: "-Name value", or "-Switch" alone.
    $named = @{}
    for ($i = 0; $i -lt $Arguments.Count; $i++) {
        $key = $Arguments[$i].TrimStart('-')
        if ($i + 1 -lt $Arguments.Count -and -not $Arguments[$i + 1].StartsWith('-')) { $named[$key] = $Arguments[++$i] } else { $named[$key] = $true }
    }
    $named['Csv'] = $CsvFiles
    # A separate PowerShell, because the tool ends with exit.
    $quote = { param($Value) "'" + ([string]$Value).Replace("'", "''") + "'" }
    $command = "& $(& $quote $tool)"
    foreach ($key in $named.Keys) {
        $value = $named[$key]
        $command += if ($value -is [bool]) { " -$key" } else { " -$key " + ((@($value) | ForEach-Object { & $quote $_ }) -join ',') }
    }
    $output = & powershell -NoProfile -ExecutionPolicy Bypass -Command "$command; exit `$LASTEXITCODE" 2>&1 | Out-String
    $exit = $LASTEXITCODE
    $missing = @($MustContain | Where-Object { $output -notlike "*$_*" })
    if ($exit -eq $ExpectedExit -and -not $missing.Count) {
        Write-Host "PASS  $Name" -ForegroundColor Green
    } else {
        $script:failures++
        Write-Host "FAIL  ${Name}: exit $exit (expected $ExpectedExit); missing text: $($missing -join ' | ')" -ForegroundColor Red
        Write-Host $output
    }
}

# Same numbers: compared, nothing meaningful.
$same = Write-Csv 'same.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T002_NEW' $_ 13.0 })
Check 'Identical runs compare as unchanged' $base, $same '-Run', 'T002_NEW', '-Against', 'T001_OLD', '-FailOnRegression' 0 '0 meaningful regression(s), 0 improvement(s)'

# A 20% slower Wall view is a regression; -FailOnRegression turns it into exit 3.
$slow = Write-Csv 'slow.csv' ((Row 'T003_NEW' 'Kickoff' 13.0), (Row 'T003_NEW' 'Grass' 13.0), (Row 'T003_NEW' 'Wall' 15.6))
Check 'Slower view is a regression' $base, $slow '-Run', 'T003_NEW', '-Against', 'T001_OLD', '-FailOnRegression' 3 'REGRESSION', 'Wall'
Check 'Regression without -FailOnRegression exits 0' $base, $slow '-Run', 'T003_NEW', '-Against', 'T001_OLD' 0 'REGRESSION'

# Faster run: improvements and the 200 FPS budget met.
$fast = Write-Csv 'fast.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T004_NEW' $_ 4.8 -Gpu 4.0 })
Check 'Faster run is an improvement within the 200 FPS budget' $base, $fast '-Run', 'T004_NEW', '-Against', 'T001_OLD' 0 'improvement', '200 FPS budget (5.00 ms), median', 'within'

# Small noise below the threshold stays "same".
$noise = Write-Csv 'noise.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T005_NEW' $_ 13.1 })
Check 'Noise below 3% is not a regression' $base, $noise '-Run', 'T005_NEW', '-Against', 'T001_OLD', '-FailOnRegression' 0 '0 meaningful regression(s)'

# Settings mismatches are refused unless -AllowMismatch, and then labelled.
$offscreen = Write-Csv 'offscreen.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T006_NEW' $_ 13.0 -Mode 'Offscreen' })
Check 'Offscreen against fullscreen is refused' $base, $offscreen '-Run', 'T006_NEW', '-Against', 'T001_OLD' 1 'Refusing to compare', 'capture mode Offscreen vs Fullscreen'
Check 'Mismatch shown only when allowed, labelled' $base, $offscreen '-Run', 'T006_NEW', '-Against', 'T001_OLD', '-AllowMismatch' 0 'NOT COMPARABLE'
$qhd = Write-Csv 'qhd.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T007_NEW' $_ 8.0 -Width 2560 -Height 1440 })
Check 'Different resolution is refused' $base, $qhd '-Run', 'T007_NEW', '-Against', 'T001_OLD' 1 'resolution 2560x1440 vs 3840x2160'
$scaled = Write-Csv 'scaled.csv' ('Kickoff', 'Grass', 'Wall' | ForEach-Object { Row 'T008_NEW' $_ 9.0 -Scale 67 })
Check 'Different render scale is refused' $base, $scaled '-Run', 'T008_NEW', '-Against', 'T001_OLD' 1 'render scale 67% vs 100%'

# Missing and invalid data is reported, never skipped silently.
$missingView = Write-Csv 'missing.csv' ((Row 'T009_NEW' 'Kickoff' 13.0), (Row 'T009_NEW' 'Grass' 13.0))
Check 'Missing view is reported' $base, $missingView '-Run', 'T009_NEW', '-Against', 'T001_OLD' 2 'View Wall is missing from run T009_NEW'
$noGpu = (Row 'T010_NEW' 'Wall' 13.0) -replace ',[^,]+,[^,]+$', ',0.0000,0.0000'
$invalid = Write-Csv 'invalid.csv' ((Row 'T010_NEW' 'Kickoff' 13.0), ((Row 'T010_NEW' 'Grass' 13.0) -replace ',10\.0000,', ',abc,'), $noGpu)
Check 'Invalid numbers and missing GPU time are reported' $base, $invalid '-Run', 'T010_NEW', '-Against', 'T001_OLD' 2 "Seconds 'abc' is not a number", 'GpuMedianMs is 0.0000'
$mixed = Write-Csv 'mixed.csv' ((Row 'T011_NEW' 'Kickoff' 13.0), (Row 'T011_NEW' 'Grass' 13.0 -Scale 67), (Row 'T011_NEW' 'Wall' 13.0))
Check 'A run with mixed settings is reported' $base, $mixed '-Run', 'T011_NEW', '-Against', 'T001_OLD' 2 'mixes settings across views'
$broken = Join-Path $dir 'broken.csv'
[IO.File]::WriteAllText($broken, "RunUTC,Style,View`r`nT012,Classic,Wall`r`n")
Check 'A file without the timing columns is reported' $base, $broken, $same '-Run', 'T002_NEW', '-Against', 'T001_OLD' 2 'lacks columns'

# Previous: the newest earlier run with the same settings, skipping other modes.
Check 'Previous picks the newest earlier matching run' $base, $offscreen, $slow '-Run', 'T003_NEW', '-Against', 'Previous' 0 'vs Classic T001_OLD'
Check 'Unknown run is an error' $base '-Run', 'NOPE' 1 'Run NOPE not found'

# -Mode: the newest run of one capture mode, even when a newer run of another mode exists.
Check 'Mode picks the newest fullscreen run over a newer offscreen one' $base, $slow, $offscreen '-Mode', 'Fullscreen', '-Against', 'Previous', '-FailOnRegression' 3 'run T003_NEW vs Classic T001_OLD'
Check 'Mode with only offscreen runs finds no fullscreen run' $offscreen '-Mode', 'Fullscreen' 1 'No Fullscreen run found'

# Reports.
$reports = Join-Path $dir 'Reports'
Check 'Markdown and HTML reports are written' $base, $slow '-Run', 'T003_NEW', '-Against', 'T001_OLD', '-Markdown', '-Html', '-ReportDir', $reports 0 'Markdown report:', 'HTML report:'
$html = Get-ChildItem -LiteralPath $reports -Filter *.html | Sort-Object LastWriteTime | Select-Object -Last 1
if ($html -and (Get-Content -LiteralPath $html.FullName -Raw) -match '<svg' -and (Get-Content -LiteralPath $html.FullName -Raw) -notmatch '(src|href)=.http') {
    Write-Host 'PASS  HTML report has inline charts and no external references' -ForegroundColor Green
} else { $failures++; Write-Host 'FAIL  HTML report' -ForegroundColor Red }

Write-Host ''
if ($failures) { Write-Host "$failures case(s) failed." -ForegroundColor Red; exit 1 }
Write-Host 'All cases passed.' -ForegroundColor Green
exit 0

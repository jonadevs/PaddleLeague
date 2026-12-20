<#
.SYNOPSIS
    Compares style frame-time runs: a run against the Classic baseline, the previous run, or any other run.

.DESCRIPTION
    Reads the timing CSVs that Tools/CaptureStyle.ps1 -Mode Fullscreen|Offscreen writes (Saved/StyleFrames.csv and
    Saved/StyleRuns/<run>/StyleFrames.csv) and the committed baseline in Planung/ClassicBaseline. For each view
    (Kickoff, Grass, Wall) it shows average FPS, median and p95 frame time, and game-thread, render-thread and GPU
    medians, with absolute and percentage changes and the 5.00 ms (200 FPS) and 16.67 ms (60 FPS) budgets.

    It refuses to compare runs with different capture modes (Fullscreen against Offscreen), resolutions or render
    scales unless -AllowMismatch is given, and then labels every row NOT COMPARABLE. Invalid or incomplete data is
    reported, never silently skipped.

    Exit codes: 0 compared; 1 nothing to compare (no data, unknown run, settings mismatch); 2 compared, but some
    views are missing or invalid; 3 a meaningful regression in FPS, frame or GPU time (only with -FailOnRegression).

.EXAMPLE
    .\Tools\CompareStylePerformance.ps1                       # latest run against the Classic baseline
.EXAMPLE
    .\Tools\CompareStylePerformance.ps1 -Against Previous     # latest run against the run before it
.EXAMPLE
    .\Tools\CompareStylePerformance.ps1 -Run 20261215T010723Z_653F2316 -Against 20261215T005841Z_A1901922 -AllowMismatch
.EXAMPLE
    .\Tools\CompareStylePerformance.ps1 -Mode Fullscreen -Against Previous   # newest fullscreen run, ignoring offscreen ones
.EXAMPLE
    .\Tools\CompareStylePerformance.ps1 -List
.EXAMPLE
    .\Tools\CompareStylePerformance.ps1 -Markdown -Html       # also write reports under Saved/PerformanceReports
#>
[CmdletBinding()]
param(
    # The run to judge. Default: the newest run in the CSV files.
    [string]$Run,
    # Only judge runs of this capture mode when picking the newest run, so offscreen results never stand in for fullscreen.
    [ValidateSet('Fullscreen', 'Offscreen', 'Profile')]
    [string]$Mode,
    # What to compare against: Baseline (the committed Classic run of the same mode), Previous (the newest earlier
    # run with the same style, mode, resolution and scale), or a run ID.
    [string]$Against = 'Baseline',
    # Timing CSVs to read. Default: Saved/StyleFrames.csv, every Saved/StyleRuns/*/StyleFrames.csv and the baseline.
    [string[]]$Csv,
    [switch]$List,
    [switch]$Markdown,
    [switch]$Html,
    # Smallest change that counts as meaningful: both this percentage and MinMs must be exceeded.
    [double]$ThresholdPercent = 3.0,
    [double]$MinMs = 0.15,
    [switch]$AllowMismatch,
    [switch]$FailOnRegression,
    # Where reports go. Default: Saved/PerformanceReports.
    [string]$ReportDir
)

$ErrorActionPreference = 'Stop'
$inv = [Globalization.CultureInfo]::InvariantCulture
$root = Split-Path -Parent $PSScriptRoot
if (-not $ReportDir) { $ReportDir = Join-Path $root 'Saved\PerformanceReports' }
$baselineFiles = @{
    Fullscreen = Join-Path $root 'Planung\ClassicBaseline\Fullscreen.csv'
    Offscreen  = Join-Path $root 'Planung\ClassicBaseline\Offscreen.csv'
}
$columns = 'RunUTC','Style','Mode','Width','Height','ScalePct','View','Frames','Seconds','FrameMedianMs','FrameP95Ms',
    'GameMedianMs','GameP95Ms','RenderMedianMs','RenderP95Ms','GpuMedianMs','GpuP95Ms'
$timeColumns = 'FrameMedianMs','FrameP95Ms','GameMedianMs','GameP95Ms','RenderMedianMs','RenderP95Ms','GpuMedianMs','GpuP95Ms'
$views = 'Kickoff','Grass','Wall'
$budgets = @(@{ Name = '200 FPS'; Ms = 5.00 }, @{ Name = '60 FPS'; Ms = 16.67 })
$problems = New-Object System.Collections.Generic.List[string]

function Format-Number([double]$Value, [string]$Format = '0.00') { $Value.ToString($Format, $inv) }
function Format-Signed([double]$Value, [string]$Format = '0.00') { ($(if ($Value -ge 0) { '+' } else { '' })) + $Value.ToString($Format, $inv) }

# ---- Read ---------------------------------------------------------------------------------------------------
if (-not $Csv) {
    $Csv = @(Join-Path $root 'Saved\StyleFrames.csv')
    $runsDir = Join-Path $root 'Saved\StyleRuns'
    if (Test-Path -LiteralPath $runsDir) {
        $Csv += Get-ChildItem -LiteralPath $runsDir -Directory | ForEach-Object { Join-Path $_.FullName 'StyleFrames.csv' }
    }
    $Csv += $baselineFiles.Values
}
$rows = New-Object System.Collections.Generic.List[object]
$seen = @{}
# Run IDs in each committed baseline file, whichever file a row was first read from.
$baselineRuns = @{}
foreach ($kind in $baselineFiles.Keys) {
    $baselineRuns[$kind] = @(if (Test-Path -LiteralPath $baselineFiles[$kind]) { Import-Csv -LiteralPath $baselineFiles[$kind] | ForEach-Object RunUTC | Sort-Object -Unique })
}
foreach ($file in $Csv) {
    if (-not (Test-Path -LiteralPath $file)) { continue }
    $lines = @(Get-Content -LiteralPath $file)
    if ($lines.Count -eq 0) { $problems.Add("$file is empty."); continue }
    $header = $lines[0].Split(',')
    $missing = @($columns | Where-Object { $header -notcontains $_ })
    if ($missing.Count) { $problems.Add("$file lacks columns: $($missing -join ', ')."); continue }
    foreach ($row in ($lines | ConvertFrom-Csv)) {
        $key = "$($row.RunUTC)|$($row.View)"
        if ($seen.ContainsKey($key)) {
            # The same run appears in the summary CSV and its own folder; identical rows are fine.
            if ($seen[$key] -ne (($row.PSObject.Properties | ForEach-Object Value) -join ',')) {
                $problems.Add("Run $($row.RunUTC) has two different $($row.View) rows ($file).")
            }
            continue
        }
        $seen[$key] = ($row.PSObject.Properties | ForEach-Object Value) -join ','
        $parsed = [ordered]@{ RunUTC = $row.RunUTC; Style = $row.Style; Mode = $row.Mode; View = $row.View; Source = $file; Invalid = @() }
        foreach ($name in @('Width','Height','ScalePct','Frames') + @('Seconds') + $timeColumns) {
            $value = 0.0
            if (-not [double]::TryParse($row.$name, [Globalization.NumberStyles]::Float, $inv, [ref]$value) -or [double]::IsNaN($value) -or [double]::IsInfinity($value)) {
                $parsed.Invalid += "$name '$($row.$name)' is not a number"
                $value = [double]::NaN
            }
            $parsed[$name] = $value
        }
        $o = [pscustomobject]$parsed
        if ($o.Frames -le 0) { $o.Invalid += 'no frames' }
        if ($o.Seconds -le 0) { $o.Invalid += 'no recording time' }
        foreach ($name in $timeColumns) { if (-not ($o.$name -gt 0)) { $o.Invalid += "$name is $($row.$name) (unavailable or invalid)" } }
        foreach ($pair in @('Frame','Game','Render','Gpu')) {
            if ($o."$($pair)MedianMs" -gt $o."$($pair)P95Ms") { $o.Invalid += "$pair median above its p95" }
        }
        if ($o.Frames -gt 0 -and $o.Seconds -gt 0 -and $o.FrameMedianMs -gt 0) {
            # Average and median frame times of a steady capture agree within a wide margin.
            $average = 1000.0 * $o.Seconds / $o.Frames
            if ($average / $o.FrameMedianMs -gt 1.6 -or $average / $o.FrameMedianMs -lt 0.6) {
                $o.Invalid += "average frame $(Format-Number $average) ms disagrees with median $(Format-Number $o.FrameMedianMs) ms"
            }
        }
        $o | Add-Member AvgFps ($(if ($o.Seconds -gt 0) { $o.Frames / $o.Seconds } else { [double]::NaN }))
        $rows.Add($o)
    }
}
if ($rows.Count -eq 0) {
    Write-Host 'No timing data found. Capture with .\Tools\CaptureStyle.ps1 -Mode Fullscreen first.' -ForegroundColor Red
    $problems | ForEach-Object { Write-Host "  $_" -ForegroundColor Yellow }
    exit 1
}

$runs = $rows | Group-Object RunUTC | ForEach-Object {
    $first = $_.Group[0]
    $settings = @($_.Group | ForEach-Object { "$($_.Style)|$($_.Mode)|$($_.Width)x$($_.Height)|$($_.ScalePct)" } | Sort-Object -Unique)
    [pscustomobject]@{
        Id = $_.Name; Style = $first.Style; Mode = $first.Mode; Width = $first.Width; Height = $first.Height; Scale = $first.ScalePct
        Views = $_.Group; Consistent = $settings.Count -eq 1; Settings = $settings
        IsBaseline = [bool]($baselineRuns.Values | Where-Object { $_ -contains $first.RunUTC })
    }
} | Sort-Object Id

if ($List) {
    Write-Host ('{0,-28} {1,-10} {2,-11} {3,-10} {4,6} {5,-20} {6}' -f 'Run','Style','Mode','Resolution','Scale','Views','Notes')
    foreach ($r in $runs) {
        $notes = @()
        if ($r.IsBaseline) { $notes += 'committed baseline' }
        if (-not $r.Consistent) { $notes += 'MIXED SETTINGS' }
        $bad = @($r.Views | Where-Object { $_.Invalid.Count })
        if ($bad.Count) { $notes += "$($bad.Count) invalid view(s)" }
        Write-Host ('{0,-28} {1,-10} {2,-11} {3,-10} {4,5}% {5,-20} {6}' -f $r.Id, $r.Style, $r.Mode, "$($r.Width)x$($r.Height)", $r.Scale,
            (($r.Views | ForEach-Object View) -join ','), ($notes -join '; '))
    }
    exit 0
}

# ---- Choose ---------------------------------------------------------------------------------------------------
$pool = @($runs | Where-Object { -not $Mode -or $_.Mode -eq $Mode })
$candidate = if ($Run) { $runs | Where-Object Id -eq $Run } else { $pool | Where-Object { -not $_.IsBaseline } | Select-Object -Last 1 }
if (-not $candidate -and -not $Run -and -not $Mode) { $candidate = $pool | Select-Object -Last 1 }
if (-not $candidate -and $Mode) { Write-Host "No $Mode run found. Capture one with .\Tools\CaptureStyle.ps1 -Mode $Mode." -ForegroundColor Red; exit 1 }
if (-not $candidate) { Write-Host "Run $Run not found. Use -List." -ForegroundColor Red; exit 1 }
switch ($Against) {
    'Baseline' {
        $ids = $baselineRuns[$candidate.Mode]
        $reference = $runs | Where-Object { $ids -contains $_.Id } | Select-Object -Last 1
        if (-not $reference) { Write-Host "No committed baseline for mode $($candidate.Mode) (Planung/ClassicBaseline)." -ForegroundColor Red; exit 1 }
    }
    'Previous' {
        $reference = $runs | Where-Object { $_.Id -lt $candidate.Id -and $_.Style -eq $candidate.Style -and $_.Mode -eq $candidate.Mode -and
            $_.Width -eq $candidate.Width -and $_.Height -eq $candidate.Height -and $_.Scale -eq $candidate.Scale } | Select-Object -Last 1
        if (-not $reference) { Write-Host "No earlier $($candidate.Style) $($candidate.Mode) run at the same resolution and scale." -ForegroundColor Red; exit 1 }
    }
    default {
        $reference = $runs | Where-Object Id -eq $Against
        if (-not $reference) { Write-Host "Run $Against not found. Use -List." -ForegroundColor Red; exit 1 }
    }
}
if ($reference.Id -eq $candidate.Id) { Write-Host 'The run and its reference are the same run.' -ForegroundColor Red; exit 1 }

# ---- Check that the runs can be compared ----------------------------------------------------------------------
$mismatch = @()
foreach ($r in $candidate, $reference) {
    if (-not $r.Consistent) { $problems.Add("Run $($r.Id) mixes settings across views: $($r.Settings -join '; ').") }
}
if ($candidate.Mode -ne $reference.Mode) { $mismatch += "capture mode $($candidate.Mode) vs $($reference.Mode)" }
if ($candidate.Width -ne $reference.Width -or $candidate.Height -ne $reference.Height) {
    $mismatch += "resolution $($candidate.Width)x$($candidate.Height) vs $($reference.Width)x$($reference.Height)"
}
if ($candidate.Scale -ne $reference.Scale) { $mismatch += "render scale $($candidate.Scale)% vs $($reference.Scale)%" }
$comparable = $mismatch.Count -eq 0
if (-not $comparable -and -not $AllowMismatch) {
    Write-Host "Refusing to compare $($candidate.Id) with $($reference.Id): $($mismatch -join ', ')." -ForegroundColor Red
    Write-Host 'Capture both runs with the same mode, resolution and render scale, or pass -AllowMismatch to see the numbers labelled NOT COMPARABLE.'
    exit 1
}

# ---- Compare ----------------------------------------------------------------------------------------------------
# For each metric: lower is better, except FPS.
$metrics = @(
    @{ Name = 'Average FPS'; Key = 'AvgFps'; HigherBetter = $true; Unit = '' },
    @{ Name = 'Frame median'; Key = 'FrameMedianMs'; Unit = ' ms' },
    @{ Name = 'Frame p95'; Key = 'FrameP95Ms'; Unit = ' ms' },
    @{ Name = 'Game thread median'; Key = 'GameMedianMs'; Unit = ' ms' },
    @{ Name = 'Render thread median'; Key = 'RenderMedianMs'; Unit = ' ms' },
    @{ Name = 'GPU median'; Key = 'GpuMedianMs'; Unit = ' ms' },
    @{ Name = 'GPU p95'; Key = 'GpuP95Ms'; Unit = ' ms' }
)
$results = New-Object System.Collections.Generic.List[object]
$regressions = 0; $improvements = 0
$allViews = @($views + @($candidate.Views.View) + @($reference.Views.View) | Select-Object -Unique)
foreach ($view in $allViews) {
    $new = $candidate.Views | Where-Object View -eq $view
    $old = $reference.Views | Where-Object View -eq $view
    if (-not $new -or -not $old) {
        $problems.Add("View $view is missing from $(if (-not $new) { "run $($candidate.Id)" } else { "reference $($reference.Id)" }).")
        continue
    }
    $invalid = @($new.Invalid | ForEach-Object { "run: $_" }) + @($old.Invalid | ForEach-Object { "reference: $_" })
    if ($invalid.Count) { $problems.Add("View $view has invalid data: $($invalid -join '; ').") ; continue }
    foreach ($m in $metrics) {
        $a = [double]$old.($m.Key); $b = [double]$new.($m.Key)
        $delta = $b - $a
        $percent = if ($a -ne 0) { 100.0 * $delta / $a } else { [double]::NaN }
        # Meaningful when both the share and the size of the change are large enough. For FPS the size test uses
        # the frame time the FPS change corresponds to.
        $ms = if ($m.HigherBetter) { [math]::Abs(1000.0 / $b - 1000.0 / $a) } else { [math]::Abs($delta) }
        $meaningful = [math]::Abs($percent) -ge $ThresholdPercent -and $ms -ge $MinMs
        $better = if ($m.HigherBetter) { $delta -gt 0 } else { $delta -lt 0 }
        $verdict = if (-not $comparable) { 'NOT COMPARABLE' } elseif (-not $meaningful) { 'same' } elseif ($better) { 'improvement' } else { 'REGRESSION' }
        if ($comparable -and $meaningful -and -not $better -and $m.Key -in 'AvgFps','FrameMedianMs','FrameP95Ms','GpuMedianMs') { $regressions++ }
        if ($comparable -and $meaningful -and $better -and $m.Key -in 'AvgFps','FrameMedianMs','FrameP95Ms','GpuMedianMs') { $improvements++ }
        $results.Add([pscustomobject]@{ View = $view; Metric = $m.Name; Key = $m.Key; Before = $a; After = $b; Delta = $delta; Percent = $percent; Verdict = $verdict; Unit = $m.Unit })
    }
    foreach ($budget in $budgets) {
        foreach ($stat in 'FrameMedianMs','FrameP95Ms') {
            $label = if ($stat -eq 'FrameMedianMs') { 'median' } else { 'p95' }
            $results.Add([pscustomobject]@{ View = $view; Metric = "$($budget.Name) budget ($(Format-Number $budget.Ms) ms), $label"; Key = 'Budget'
                Before = $old.$stat; After = $new.$stat; Delta = $new.$stat - $budget.Ms; Percent = [double]::NaN
                Verdict = $(if ($new.$stat -le $budget.Ms) { 'within' } else { 'over by ' + (Format-Number ($new.$stat - $budget.Ms)) + ' ms' }); Unit = ' ms' })
        }
    }
}

# ---- Report -------------------------------------------------------------------------------------------------
$title = "$($candidate.Style) $($candidate.Mode) $($candidate.Width)x$($candidate.Height) $($candidate.Scale)% - run $($candidate.Id) vs $($reference.Style) $($reference.Id)" +
    $(if ($reference.IsBaseline) { ' (committed baseline)' } else { '' })
Write-Host ''
Write-Host $title -ForegroundColor Cyan
if (-not $comparable) { Write-Host "NOT COMPARABLE: $($mismatch -join ', '). Numbers shown because of -AllowMismatch." -ForegroundColor Red }
Write-Host ("Meaningful change: at least {0}% and {1} ms." -f (Format-Number $ThresholdPercent '0.#'), (Format-Number $MinMs))
foreach ($view in ($results | Select-Object -ExpandProperty View -Unique)) {
    Write-Host ''
    Write-Host $view -ForegroundColor White
    Write-Host ('  {0,-34} {1,10} {2,10} {3,10} {4,8}  {5}' -f 'Metric', 'Before', 'After', 'Change', '%', 'Verdict')
    foreach ($r in ($results | Where-Object View -eq $view)) {
        $color = switch -Wildcard ($r.Verdict) { 'REGRESSION' { 'Red' } 'improvement' { 'Green' } 'over*' { 'Yellow' } 'NOT COMPARABLE' { 'Red' } default { 'Gray' } }
        $percent = if ([double]::IsNaN($r.Percent)) { '' } else { (Format-Signed $r.Percent '0.0') + '%' }
        $change = if ($r.Key -eq 'Budget') { '' } else { Format-Signed $r.Delta }
        Write-Host ('  {0,-34} {1,10} {2,10} {3,10} {4,8}  {5}' -f $r.Metric, (Format-Number $r.Before), (Format-Number $r.After), $change, $percent, $r.Verdict) -ForegroundColor $color
    }
}
Write-Host ''
if ($problems.Count) {
    Write-Host 'Data problems:' -ForegroundColor Yellow
    $problems | ForEach-Object { Write-Host "  $_" -ForegroundColor Yellow }
}
$summary = if (-not $comparable) { 'Not comparable.' } else { "$regressions meaningful regression(s), $improvements improvement(s) in FPS, frame and GPU times." }
Write-Host $summary -ForegroundColor $(if ($regressions -or -not $comparable) { 'Red' } else { 'Green' })

if ($Markdown -or $Html) {
    New-Item -ItemType Directory -Force -Path $ReportDir | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $base = Join-Path $ReportDir "Compare-$($candidate.Id)-vs-$($reference.Id)-$stamp"
}
if ($Markdown) {
    $md = New-Object System.Text.StringBuilder
    [void]$md.AppendLine("# Performance comparison").AppendLine().AppendLine($title).AppendLine()
    if (-not $comparable) { [void]$md.AppendLine("**NOT COMPARABLE:** $($mismatch -join ', ').").AppendLine() }
    [void]$md.AppendLine("Meaningful change: at least $(Format-Number $ThresholdPercent '0.#')% and $(Format-Number $MinMs) ms. $summary").AppendLine()
    foreach ($view in ($results | Select-Object -ExpandProperty View -Unique)) {
        [void]$md.AppendLine("## $view").AppendLine().AppendLine('| Metric | Before | After | Change | % | Verdict |').AppendLine('|---|---:|---:|---:|---:|---|')
        foreach ($r in ($results | Where-Object View -eq $view)) {
            $percent = if ([double]::IsNaN($r.Percent)) { '' } else { (Format-Signed $r.Percent '0.0') + '%' }
            $change = if ($r.Key -eq 'Budget') { '' } else { Format-Signed $r.Delta }
            $verdict = if ($r.Verdict -eq 'REGRESSION') { '**REGRESSION**' } else { $r.Verdict }
            [void]$md.AppendLine("| $($r.Metric) | $(Format-Number $r.Before) | $(Format-Number $r.After) | $change | $percent | $verdict |")
        }
        [void]$md.AppendLine()
    }
    if ($problems.Count) { [void]$md.AppendLine('## Data problems').AppendLine(); $problems | ForEach-Object { [void]$md.AppendLine("- $_") } }
    [IO.File]::WriteAllText("$base.md", $md.ToString(), (New-Object Text.UTF8Encoding $false))
    Write-Host "Markdown report: $base.md"
}
if ($Html) {
    # One bar chart per view: median and p95 frame time before and after, with the two budget lines.
    $esc = { param($s) [Net.WebUtility]::HtmlEncode([string]$s) }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append("<!DOCTYPE html><html><head><meta charset='utf-8'><title>Performance comparison</title><style>body{font:14px system-ui,sans-serif;margin:24px;color:#1b1f24;max-width:980px}h1{font-size:20px}h2{font-size:16px;margin-top:28px}table{border-collapse:collapse;margin:8px 0}td,th{padding:3px 10px;border-bottom:1px solid #ddd;text-align:right}td:first-child,th:first-child{text-align:left}.bad{color:#b3261e;font-weight:600}.good{color:#1a7f37}.warn{color:#9a6700}</style></head><body>")
    [void]$sb.Append("<h1>Performance comparison</h1><p>$(& $esc $title)</p>")
    if (-not $comparable) { [void]$sb.Append("<p class='bad'>NOT COMPARABLE: $(& $esc ($mismatch -join ', '))</p>") }
    [void]$sb.Append("<p>$(& $esc $summary)</p>")
    foreach ($view in ($results | Select-Object -ExpandProperty View -Unique)) {
        $rs = $results | Where-Object View -eq $view
        $get = { param($k) $rs | Where-Object Key -eq $k | Select-Object -First 1 }
        $bars = @(
            @{ L = 'Median before'; V = (& $get 'FrameMedianMs').Before; C = '#8c959f' }, @{ L = 'Median after'; V = (& $get 'FrameMedianMs').After; C = '#0969da' },
            @{ L = 'p95 before'; V = (& $get 'FrameP95Ms').Before; C = '#afb8c1' }, @{ L = 'p95 after'; V = (& $get 'FrameP95Ms').After; C = '#54aeff' })
        $max = [math]::Max(17.5, ($bars | ForEach-Object { $_.V } | Measure-Object -Maximum).Maximum * 1.1)
        $w = 640; $scale = ($w - 140) / $max
        [void]$sb.Append("<h2>$(& $esc $view)</h2><svg width='$w' height='170' role='img' aria-label='Frame times for $(& $esc $view)'>")
        for ($i = 0; $i -lt $bars.Count; $i++) {
            $y = 10 + $i * 32; $len = [math]::Max(1, $bars[$i].V * $scale)
            [void]$sb.Append("<text x='0' y='$($y + 16)' font-size='12'>$($bars[$i].L)</text><rect x='110' y='$y' width='$(Format-Number $len '0.0')' height='22' fill='$($bars[$i].C)'/><text x='$(Format-Number (116 + $len) '0.0')' y='$($y + 16)' font-size='12'>$(Format-Number $bars[$i].V) ms</text>")
        }
        foreach ($budget in $budgets) {
            $x = Format-Number (110 + $budget.Ms * $scale) '0.0'
            [void]$sb.Append("<line x1='$x' y1='4' x2='$x' y2='140' stroke='#cf222e' stroke-dasharray='4 3'/><text x='$x' y='158' font-size='11' text-anchor='middle' fill='#cf222e'>$($budget.Name) $(Format-Number $budget.Ms) ms</text>")
        }
        [void]$sb.Append('</svg><table><tr><th>Metric</th><th>Before</th><th>After</th><th>Change</th><th>%</th><th>Verdict</th></tr>')
        foreach ($r in $rs) {
            $cls = switch -Wildcard ($r.Verdict) { 'REGRESSION' { 'bad' } 'NOT COMPARABLE' { 'bad' } 'improvement' { 'good' } 'over*' { 'warn' } default { '' } }
            $percent = if ([double]::IsNaN($r.Percent)) { '' } else { (Format-Signed $r.Percent '0.0') + '%' }
            $change = if ($r.Key -eq 'Budget') { '' } else { Format-Signed $r.Delta }
            [void]$sb.Append("<tr><td>$(& $esc $r.Metric)</td><td>$(Format-Number $r.Before)</td><td>$(Format-Number $r.After)</td><td>$change</td><td>$percent</td><td class='$cls'>$(& $esc $r.Verdict)</td></tr>")
        }
        [void]$sb.Append('</table>')
    }
    if ($problems.Count) { [void]$sb.Append("<h2>Data problems</h2><ul>"); $problems | ForEach-Object { [void]$sb.Append("<li class='warn'>$(& $esc $_)</li>") }; [void]$sb.Append('</ul>') }
    [void]$sb.Append('</body></html>')
    [IO.File]::WriteAllText("$base.html", $sb.ToString(), (New-Object Text.UTF8Encoding $false))
    Write-Host "HTML report: $base.html"
}

if (($results | Measure-Object).Count -eq 0) { exit 1 }
if ($FailOnRegression -and $regressions) { exit 3 }
if ($problems.Count) { exit 2 }
exit 0

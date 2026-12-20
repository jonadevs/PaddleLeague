<#
.SYNOPSIS
    Checks the project at one of three levels: Quick, Full or Release.

.DESCRIPTION
    Each level includes the one before it.

      Quick    Prerequisites, Git LFS content, the editor build, a focused set of automation tests, strict fit
               checks for both cars and the newest fullscreen capture against the run before it. Fullscreen
               captures need the desktop, so this compares existing ones only. About 5 minutes once the editor is built.
      Full     The whole automation suite at 120 FPS, again at fixed 60, 200 (the default frame cap) and 240 FPS, the three-restart graphics
               check and the Blender asset probe (rendered offscreen). About 20 minutes.
      Release  Packages Development and Shipping builds into their own folder (never your Build\Windows builds),
               runs the suite in the packaged Development game, checks the Shipping file layout and that no
               DevProbe asset shipped, then lists the interactive checks to do by hand. Takes much longer the
               first time.

    Every step ends as Passed, Failed, Skipped (not part of this run, or blocked by an earlier failure) or
    Unavailable (a tool it needs is missing). The run stops building on a failed prerequisite or build, but
    still reports every step.

    Logs and a summary go to Saved\Validate\<time>\. Your settings and saves in Saved\Config and Saved\SaveGames
    are copied there first and put back afterwards if a test changed them. The packaged game runs with its own
    user folder. Builds use Unreal's build lock, so two Unreal builds never run at once, and Unreal only rebuilds
    what changed.

    Exit code: 0 all run steps passed, 1 a step failed, 2 nothing failed but a step was unavailable.
    Nothing here needs the desktop: it is safe to run with the screen locked.

.EXAMPLE
    .\Tools\ValidateProject.ps1
.EXAMPLE
    .\Tools\ValidateProject.ps1 -Level Full
.EXAMPLE
    .\Tools\ValidateProject.ps1 -Level Release -PackageDir 'D:\Paddle Builds\Validate'
#>
[CmdletBinding()]
param(
    [ValidateSet('Quick', 'Full', 'Release')]
    [string]$Level = 'Quick',
    # The Unreal Engine 5.9 installation: its root folder or its Engine folder.
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'),
    # Where Release packages go. Reused between runs, so only changed content is cooked again.
    [string]$PackageDir,
    # Use the editor binaries as they are instead of building them.
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'PaddleLeague.uproject'
if (Test-Path -LiteralPath (Join-Path $Engine 'Engine')) { $Engine = Join-Path $Engine 'Engine' }
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$buildBat = Join-Path $Engine 'Build\BatchFiles\Build.bat'
if (-not $PackageDir) { $PackageDir = Join-Path $root 'Saved\ValidateBuild' }
$runDir = Join-Path $root ('Saved\Validate\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
$levels = @{ Quick = 1; Full = 2; Release = 3 }
$depth = $levels[$Level]
$results = New-Object System.Collections.Generic.List[object]
$blocked = $null   # Set when a later step can't run because of an earlier failure.

function Add-Result([string]$Name, [string]$Status, [string]$Detail, [double]$Seconds = 0, [string]$Log = '') {
    $results.Add([pscustomobject]@{ Step = $Name; Status = $Status; Detail = $Detail; Seconds = [math]::Round($Seconds); Log = $Log })
    $color = @{ Passed = 'Green'; Failed = 'Red'; Skipped = 'DarkGray'; Unavailable = 'Yellow' }[$Status]
    Write-Host ('{0,-12} {1}  {2}' -f $Status.ToUpper(), $Name, $Detail) -ForegroundColor $color
}

# Runs a step unless an earlier failure blocks it. The body returns @(status, detail[, log]).
function Invoke-Step([string]$Name, [int]$MinDepth, [scriptblock]$Body, [switch]$Blocking) {
    if ($depth -lt $MinDepth) { Add-Result $Name 'Skipped' "not part of $Level"; return }
    if ($script:blocked) { Add-Result $Name 'Skipped' "blocked: $script:blocked"; return }
    Write-Host "... $Name" -ForegroundColor Cyan
    $watch = [Diagnostics.Stopwatch]::StartNew()
    try { $outcome = @(& $Body) } catch { $outcome = @('Failed', $_.Exception.Message) }
    $log = if ($outcome.Count -gt 2) { $outcome[2] } else { '' }
    Add-Result $Name $outcome[0] $outcome[1] $watch.Elapsed.TotalSeconds $log
    if ($Blocking -and $outcome[0] -in 'Failed', 'Unavailable') { $script:blocked = $Name }
}

. (Join-Path $PSScriptRoot 'ValidateProject.Checks.ps1')   # Read-TestLog, Test-LfsListing, Get-DebugFiles

function Invoke-EditorTests([string]$Filter, [int]$Fps, [string]$Tag, [string[]]$Extra = @()) {
    $log = Join-Path $runDir "Tests-$Tag.log"
    $arguments = @($project, '-game', '-Training', '-NullRHI', '-NoGamepad', '-Unattended', '-NoSound', '-nosplash', '-UseFixedTimeStep', "-FPS=$Fps") + $Extra + @(
        "-ExecCmds=Automation RunTests $Filter", '-TestExit=Automation Test Queue Empty', "-abslog=$log")
    & $editor @arguments *> (Join-Path $runDir "Tests-$Tag.out.txt")
    $outcome = Read-TestLog $log $LASTEXITCODE
    @($outcome[0], $outcome[1], $log)
}

# ---- Settings snapshot --------------------------------------------------------------------------------------
$guarded = @('Saved\Config', 'Saved\SaveGames') | ForEach-Object { Join-Path $root $_ } | Where-Object { Test-Path -LiteralPath $_ }
$backup = Join-Path $runDir 'SettingsBackup'
$before = @{}
foreach ($folder in $guarded) {
    $target = Join-Path $backup (Split-Path -Leaf $folder)
    Copy-Item -LiteralPath $folder -Destination $target -Recurse -Force
    Get-ChildItem -LiteralPath $folder -Recurse -File | ForEach-Object { $before[$_.FullName] = (Get-FileHash -LiteralPath $_.FullName).Hash }
}

Write-Host "Paddle League validation: $Level. Logs in $runDir" -ForegroundColor White
try {
    # ---- Quick ----------------------------------------------------------------------------------------------
    Invoke-Step 'Prerequisites' 1 -Blocking {
        $missing = @()
        if (-not (Test-Path -LiteralPath $editor)) { $missing += "Unreal Editor ($editor)" }
        if (-not (Test-Path -LiteralPath $buildBat)) { $missing += 'Build.bat' }
        if (-not (Get-Command git -ErrorAction SilentlyContinue)) { $missing += 'git' }
        if ($missing.Count) { return @('Unavailable', "missing: $($missing -join ', ')") }
        $version = Get-Content -LiteralPath (Join-Path $Engine 'Build\Build.version') -Raw | ConvertFrom-Json
        if ("$($version.MajorVersion).$($version.MinorVersion)" -ne '5.9') { return @('Failed', "Unreal $($version.MajorVersion).$($version.MinorVersion) found; the project needs 5.9") }
        $drive = (Get-Item -LiteralPath $root).PSDrive
        $freeGb = [math]::Round($drive.Free / 1GB, 1)
        if ($freeGb -lt 15) { return @('Failed', "$freeGb GB free on $($drive.Name):, need 15 GB") }
        # Two Unreal processes on one project fight over files and builds.
        $busy = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" | Where-Object { $_.CommandLine -like '*PaddleLeague.uproject*' })
        if ($busy.Count) { return @('Failed', "Unreal is already running on this project (process $($busy[0].ProcessId)). Close it first.") }
        @('Passed', "Unreal 5.9, $freeGb GB free, no other Unreal on this project")
    }
    Invoke-Step 'Git LFS content' 1 -Blocking {
        $ErrorActionPreference = 'Continue'   # git writes warnings to stderr; the exit codes decide.
        $null = & git lfs version 2>&1
        if ($LASTEXITCODE -ne 0) { return @('Unavailable', 'Git LFS is not installed: install it, then run git lfs install and git lfs pull') }
        $listing = @(& git -C $root lfs ls-files 2>&1)
        $code = $LASTEXITCODE
        $attributes = Join-Path $root '.gitattributes'
        $patterns = if (Test-Path -LiteralPath $attributes) { @(Select-String -LiteralPath $attributes -Pattern 'filter=lfs').Count } else { 0 }
        Test-LfsListing $root @($listing | ForEach-Object { "$_" }) $code $patterns
    }
    Invoke-Step 'Editor build' 1 -Blocking {
        if ($SkipBuild) { return @('Skipped', 'skipped with -SkipBuild') }
        $log = Join-Path $runDir 'Build-Editor.log'
        # -WaitMutex: wait for any other Unreal build instead of running two at once. Unreal builds only what changed.
        & $buildBat PaddleLeagueEditor Win64 Development "-Project=$project" -WaitMutex *> $log
        if ($LASTEXITCODE -ne 0) {
            $errors = @(Select-String -LiteralPath $log -Pattern 'error' | Select-Object -First 2 | ForEach-Object { $_.Line.Trim() })
            return @('Failed', "exit $LASTEXITCODE. $($errors -join ' | ')", $log)
        }
        $upToDate = Select-String -LiteralPath $log -Pattern 'Target is up to date' -Quiet
        @('Passed', $(if ($upToDate) { 'already up to date' } else { 'built' }), $log)
    }
    Invoke-Step 'Focused tests' 1 {
        Invoke-EditorTests 'PaddleLeague.Settings+PaddleLeague.Style.Swap+PaddleLeague.Practice.Chassis+PaddleLeague.MatchDuration' 120 'Focused'
    }
    Invoke-Step 'Strict fit checks' 1 {
        # Both playable bodies, every wheel level of detail, against the car and ball dimensions.
        foreach ($body in 'Kestrel', 'ModernRally') {
            $outcome = Invoke-EditorTests 'PaddleLeague.Fit' 120 "Fit$body" @('-FitStrict', "-CarBody=$body")
            if ($outcome[0] -ne 'Passed') { return @($outcome[0], "${body}: $($outcome[1])", $outcome[2]) }
        }
        @('Passed', 'Kestrel and Modern Rally, strict', $outcome[2])
    }
    Invoke-Step 'Fullscreen performance' 1 {
        # Reads existing captures only: a fullscreen capture needs the desktop. Offscreen runs are never used here.
        $log = Join-Path $runDir 'Performance.log'
        $compare = Join-Path $PSScriptRoot 'CompareStylePerformance.ps1'
        & powershell -NoProfile -ExecutionPolicy Bypass -File $compare -Mode Fullscreen -Against Previous -FailOnRegression -Markdown *> $log
        $code = $LASTEXITCODE
        if ($code -eq 1 -and (Select-String -LiteralPath $log -SimpleMatch 'No Fullscreen run found' -Quiet)) {
            return @('Skipped', 'no fullscreen capture yet: run .\Tools\CaptureStyle.ps1 -Mode Fullscreen at the desktop', $log)
        }
        if ($code -eq 1) {
            # The first capture of a style or setting: show it against the committed Classic baseline instead.
            & powershell -NoProfile -ExecutionPolicy Bypass -File $compare -Mode Fullscreen -Markdown *> $log
            $code = $LASTEXITCODE
        }
        # The header names both runs, e.g. "... - run <id> vs Classic <id> (committed baseline)".
        $header = Select-String -LiteralPath $log -Pattern ' - run (\S+) vs \S+ (\S+)( \(committed baseline\))?' | Select-Object -First 1
        $run = if ($header) { $header.Matches[0].Groups[1].Value } else { '?' }
        $against = if (-not $header) { 'its reference' } elseif ($header.Matches[0].Groups[3].Success) { 'the committed Classic baseline' } else { "run $($header.Matches[0].Groups[2].Value)" }
        switch ($code) {
            0 { @('Passed', "newest fullscreen run $run compared with $against", $log) }
            2 { @('Failed', "fullscreen run $run has missing or invalid views", $log) }
            3 { @('Failed', "fullscreen run $run is slower than $against", $log) }
            default { @('Failed', "comparison failed (exit $code)", $log) }
        }
    }

    # ---- Full -----------------------------------------------------------------------------------------------
    Invoke-Step 'Full suite at 120 FPS' 2 { Invoke-EditorTests 'PaddleLeague' 120 'All120' }
    Invoke-Step 'Full suite at 60 FPS' 2 { Invoke-EditorTests 'PaddleLeague' 60 'All60' }
    Invoke-Step 'Full suite at 200 FPS' 2 { Invoke-EditorTests 'PaddleLeague' 200 'All200' }
    Invoke-Step 'Full suite at 240 FPS' 2 { Invoke-EditorTests 'PaddleLeague' 240 'All240' }
    Invoke-Step 'Graphics settings across restarts' 2 {
        $log = Join-Path $runDir 'GraphicsRestarts.log'
        & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'TestGraphicsRestarts.ps1') -Engine $Engine *> $log
        if ($LASTEXITCODE -ne 0) { return @('Failed', 'see the log', $log) }
        @('Passed', 'three processes, two restarts', $log)
    }
    Invoke-Step 'Asset probe (offscreen render)' 2 {
        $log = Join-Path $runDir 'AssetProbe.log'
        & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'CaptureStyle.ps1') -Mode Probe -Engine $Engine *> $log
        if ($LASTEXITCODE -ne 0) { return @('Failed', 'probe failed; see the log', $log) }
        @('Passed', 'probe asset imported, scaled and shaded as expected', $log)
    }

    # ---- Release --------------------------------------------------------------------------------------------
    foreach ($configuration in 'Development', 'Shipping') {
        Invoke-Step "Package $configuration" 3 -Blocking {
            $log = Join-Path $runDir "Package-$configuration.log"
            & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'PackageWindows.ps1') -Configuration $configuration `
                -Engine $Engine -OutputDir $PackageDir *> $log
            if ($LASTEXITCODE -ne 0) { return @('Failed', "packaging failed; see the log", $log) }
            @('Passed', "$PackageDir\$configuration (includes the DevProbe staging check)", $log)
        }
        if ($configuration -eq 'Development') {
            Invoke-Step 'Packaged Development suite' 3 {
                $exe = Join-Path $PackageDir 'Development\PaddleLeague\Binaries\Win64\PaddleLeague.exe'
                if (-not (Test-Path -LiteralPath $exe)) { return @('Failed', "missing $exe") }
                $log = Join-Path $runDir 'Tests-Packaged.log'
                # Its own user folder, so the packaged game never reads or writes your settings.
                $arguments = @('-Training', '-nullrhi', '-unattended', '-nosound', '-NoGamepad', '-UseFixedTimeStep', '-FPS=120',
                    '"-ExecCmds=Automation RunTests PaddleLeague"', '"-TestExit=Automation Test Queue Empty"',
                    "`"-UserDir=$(Join-Path $runDir 'PackagedUser')`"", "`"-abslog=$log`"")
                # The packaged game is a window program: PowerShell would not wait for it without -Wait.
                $game = Start-Process -FilePath $exe -ArgumentList $arguments -Wait -PassThru -WindowStyle Hidden
                $outcome = Read-TestLog $log $game.ExitCode
                @($outcome[0], $outcome[1], $log)
            }
        }
    }
    Invoke-Step 'Shipping layout' 3 {
        $ship = Join-Path $PackageDir 'Shipping'
        $needed = @('PaddleLeague.exe', 'PaddleLeague\Binaries\Win64\PaddleLeague-Win64-Shipping.exe')
        $missing = @($needed | Where-Object { -not (Test-Path -LiteralPath (Join-Path $ship $_)) })
        $paks = Join-Path $ship 'PaddleLeague\Content\Paks'
        foreach ($kind in '*.pak', '*.utoc', '*.ucas') { if (-not (Get-ChildItem -LiteralPath $paks -Filter $kind -ErrorAction SilentlyContinue)) { $missing += "Content\Paks\$kind" } }
        if ($missing.Count) { return @('Failed', "missing: $($missing -join ', ')") }
        $probe = @(Get-ChildItem -LiteralPath $ship -Recurse -File | Where-Object { $_.FullName -match 'DevProbe' })
        if ($probe.Count) { return @('Failed', "DevProbe files in the Shipping build: $($probe[0].FullName)") }
        $debug = Get-DebugFiles $ship
        $size = [math]::Round(((Get-ChildItem -LiteralPath $ship -Recurse -File | Measure-Object Length -Sum).Sum) / 1GB, 2)
        @('Passed', "launcher, Shipping executable and IoStore containers present, no DevProbe files, $($debug.Count) debug files, $size GB")
    }
    if ($depth -ge 3) {
        Add-Result 'Interactive checks' 'Skipped' 'need a person at the desktop; see the list below'
    }
}
finally {
    # ---- Put settings back ---------------------------------------------------------------------------------
    $restored = @(); $added = @()
    foreach ($folder in $guarded) {
        foreach ($file in Get-ChildItem -LiteralPath $folder -Recurse -File) {
            if (-not $before.ContainsKey($file.FullName)) { if ($file.FullName -notmatch 'CrashReportClient') { $added += $file.FullName }; continue }
            if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne $before[$file.FullName]) {
                $copy = Join-Path $backup ((Split-Path -Leaf $folder) + $file.FullName.Substring($folder.Length))
                Copy-Item -LiteralPath $copy -Destination $file.FullName -Force
                $restored += $file.FullName.Substring($root.Length + 1)
            }
        }
    }
    foreach ($path in $before.Keys) {
        if (-not (Test-Path -LiteralPath $path)) {
            $folder = $guarded | Where-Object { $path.StartsWith($_) } | Select-Object -First 1
            $copy = Join-Path $backup ((Split-Path -Leaf $folder) + $path.Substring($folder.Length))
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path) | Out-Null
            Copy-Item -LiteralPath $copy -Destination $path -Force
            $restored += $path.Substring($root.Length + 1)
        }
    }
    $settingsNote = "Settings: $($restored.Count) file(s) restored from the backup" + $(if ($restored.Count) { " ($($restored -join ', '))" } else { '' }) +
        "; $($added.Count) new file(s) left in place" +
        $(if ($added.Count) { " ($($added -join ', '))" } else { '' })
}

# ---- Summary ------------------------------------------------------------------------------------------------
$counts = foreach ($status in 'Passed', 'Failed', 'Skipped', 'Unavailable') { '{0} {1}' -f @($results | Where-Object Status -eq $status).Count, $status.ToLower() }
$summary = New-Object System.Text.StringBuilder
[void]$summary.AppendLine("# Paddle League validation: $Level").AppendLine().AppendLine("$(Get-Date -Format 'yyyy-MM-dd HH:mm') - $($counts -join ', ')").AppendLine()
[void]$summary.AppendLine('| Step | Result | Details | Seconds | Log |').AppendLine('|---|---|---|---:|---|')
foreach ($r in $results) { [void]$summary.AppendLine("| $($r.Step) | $($r.Status) | $($r.Detail -replace '\|', '/') | $($r.Seconds) | $(if ($r.Log) { Split-Path -Leaf $r.Log }) |") }
[void]$summary.AppendLine().AppendLine($settingsNote)
if ($depth -ge 3) {
    [void]$summary.AppendLine().AppendLine('## Interactive checks (by hand, at the desktop)').AppendLine()
    [void]$summary.AppendLine("1. Run ``.\Tools\SmokeTestPackage.ps1 -OutputDir '$PackageDir'`` and don't touch keyboard or mouse while it plays. Check the screenshots it saves.")
    [void]$summary.AppendLine('2. Start the Shipping build, play a 1v1 kickoff with a controller and with the keyboard, and check that the HUD, boost and goal replay look right.')
    [void]$summary.AppendLine('3. Change a video setting and the display mode, restart the game and check that both are kept.')
    [void]$summary.AppendLine('4. Alt+Tab out and back in fullscreen, and check sound, pause and input afterwards.')
}
$summaryPath = Join-Path $runDir 'Summary.md'
[IO.File]::WriteAllText($summaryPath, $summary.ToString(), (New-Object Text.UTF8Encoding $false))
Write-Host ''
Write-Host ($counts -join ', ') -ForegroundColor White
Write-Host $settingsNote
Write-Host "Summary: $summaryPath"
if (@($results | Where-Object Status -eq 'Failed').Count) { exit 1 }
if (@($results | Where-Object Status -eq 'Unavailable').Count) { exit 2 }
exit 0
